/**
 * @file  bmp180.c
 * @brief Driver BMP180 para ESP-IDF v5+ (API i2c_master).
 *
 * Usa estado interno estático — adequado para um único sensor por projeto.
 * Fórmulas de compensação: datasheet Bosch BST-BMP180-DS000-09, seção 3.5.
 */

#include "bmp180.h"
#include "esp_log.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <math.h>
#include "esp_check.h"
static const char *TAG = "BMP180";

/* ── Registradores ───────────────────────────────────────────────────────── */
#define REG_CAL_AC1   0xAA
#define REG_CAL_AC2   0xAC
#define REG_CAL_AC3   0xAE
#define REG_CAL_AC4   0xB0
#define REG_CAL_AC5   0xB2
#define REG_CAL_AC6   0xB4
#define REG_CAL_B1    0xB6
#define REG_CAL_B2    0xB8
#define REG_CAL_MB    0xBA
#define REG_CAL_MC    0xBC
#define REG_CAL_MD    0xBE
#define REG_ID        0xD0
#define REG_CTRL      0xF4
#define REG_DATA_MSB  0xF6

#define CHIP_ID           0x55
#define CMD_READ_TEMP     0x2E
#define CMD_READ_PRES     0x34
#define I2C_TIMEOUT_MS    100

/* ── Estado interno ──────────────────────────────────────────────────────── */
static i2c_master_dev_handle_t s_dev = NULL;

static struct {
    int16_t  AC1, AC2, AC3;
    uint16_t AC4, AC5, AC6;
    int16_t  B1, B2, MB, MC, MD;
} s_cal;

static int32_t s_B5 = 0;   /* partilhado entre temperatura e pressão */

/* ── Helpers I2C (nova API ESP-IDF v5) ───────────────────────────────────── */

static esp_err_t reg_write(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(s_dev, buf, sizeof(buf),
                               pdMS_TO_TICKS(I2C_TIMEOUT_MS));
}

static esp_err_t reg_read(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(s_dev,
                                       &reg, 1,
                                       data, len,
                                       pdMS_TO_TICKS(I2C_TIMEOUT_MS));
}

static esp_err_t read_s16(uint8_t reg, int16_t *out)
{
    uint8_t buf[2];
    esp_err_t err = reg_read(reg, buf, 2);
    if (err != ESP_OK) return err;
    *out = (int16_t)((buf[0] << 8) | buf[1]);
    return ESP_OK;
}

static esp_err_t read_u16(uint8_t reg, uint16_t *out)
{
    uint8_t buf[2];
    esp_err_t err = reg_read(reg, buf, 2);
    if (err != ESP_OK) return err;
    *out = (uint16_t)((buf[0] << 8) | buf[1]);
    return ESP_OK;
}

/* ── Calibração ──────────────────────────────────────────────────────────── */

static esp_err_t load_calibration(void)
{
    ESP_RETURN_ON_ERROR(read_s16(REG_CAL_AC1, &s_cal.AC1), TAG, "AC1");
    ESP_RETURN_ON_ERROR(read_s16(REG_CAL_AC2, &s_cal.AC2), TAG, "AC2");
    ESP_RETURN_ON_ERROR(read_s16(REG_CAL_AC3, &s_cal.AC3), TAG, "AC3");
    ESP_RETURN_ON_ERROR(read_u16(REG_CAL_AC4, &s_cal.AC4), TAG, "AC4");
    ESP_RETURN_ON_ERROR(read_u16(REG_CAL_AC5, &s_cal.AC5), TAG, "AC5");
    ESP_RETURN_ON_ERROR(read_u16(REG_CAL_AC6, &s_cal.AC6), TAG, "AC6");
    ESP_RETURN_ON_ERROR(read_s16(REG_CAL_B1,  &s_cal.B1 ), TAG, "B1");
    ESP_RETURN_ON_ERROR(read_s16(REG_CAL_B2,  &s_cal.B2 ), TAG, "B2");
    ESP_RETURN_ON_ERROR(read_s16(REG_CAL_MB,  &s_cal.MB ), TAG, "MB");
    ESP_RETURN_ON_ERROR(read_s16(REG_CAL_MC,  &s_cal.MC ), TAG, "MC");
    ESP_RETURN_ON_ERROR(read_s16(REG_CAL_MD,  &s_cal.MD ), TAG, "MD");

    ESP_LOGI(TAG, "Calibração: AC1=%d AC2=%d AC3=%d AC4=%u AC5=%u AC6=%u "
                  "B1=%d B2=%d MB=%d MC=%d MD=%d",
             s_cal.AC1, s_cal.AC2, s_cal.AC3,
             s_cal.AC4, s_cal.AC5, s_cal.AC6,
             s_cal.B1, s_cal.B2, s_cal.MB, s_cal.MC, s_cal.MD);
    return ESP_OK;
}

/* ── Leitura ADC bruto ───────────────────────────────────────────────────── */

static esp_err_t read_raw_temp(int32_t *ut)
{
    ESP_RETURN_ON_ERROR(reg_write(REG_CTRL, CMD_READ_TEMP), TAG, "cmd temp");
    vTaskDelay(pdMS_TO_TICKS(10));
    uint8_t buf[2];
    ESP_RETURN_ON_ERROR(reg_read(REG_DATA_MSB, buf, 2), TAG, "read UT");
    *ut = (int32_t)((buf[0] << 8) | buf[1]);
    return ESP_OK;
    ESP_LOGI("BMP180", "UT bruto = %ld", (long)*ut); // <--- ESTA LINHA NUNCA É EXECUTADA
}

static esp_err_t read_raw_pres(uint8_t oss, int32_t *up)
{
    static const uint8_t delay_ms[4] = {5, 8, 14, 26};
    if (oss > 3) oss = 3;

    uint8_t cmd = (uint8_t)(CMD_READ_PRES | (oss << 6));
    ESP_RETURN_ON_ERROR(reg_write(REG_CTRL, cmd), TAG, "cmd pres");
    vTaskDelay(pdMS_TO_TICKS(delay_ms[oss]));

    uint8_t buf[3];
    ESP_RETURN_ON_ERROR(reg_read(REG_DATA_MSB, buf, 3), TAG, "read UP");
    *up = (int32_t)(((uint32_t)buf[0] << 16) |
                    ((uint32_t)buf[1] <<  8) |
                     (uint32_t)buf[2]) >> (8 - oss);
    return ESP_OK;
}

/* ── Compensação (datasheet seção 3.5) ──────────────────────────────────── */

static int32_t compensate_temp(int32_t ut)
{
    // Casting rigoroso para evitar que a multiplicação ultrapasse 31 bits antes do shift
    int32_t X1 = (((int32_t)ut - (int32_t)s_cal.AC6) * (int32_t)s_cal.AC5) >> 15;
    
    // Proteção contra divisão por zero
    int32_t divisor = (X1 + (int32_t)s_cal.MD);
    if (divisor == 0) return 0;

    int32_t X2 = ((int32_t)s_cal.MC << 11) / divisor;
    
    s_B5 = X1 + X2;
    
    // O resultado (s_B5 + 8) >> 4 é em 0.1 C
    return (s_B5 + 8) >> 4;
}

static int32_t compensate_pres(int32_t up, uint8_t oss)
{
    int32_t B6 = s_B5 - 4000;
    int32_t X1 = ((int32_t)s_cal.B2 * ((B6 * B6) >> 12)) >> 11;
    int32_t X2 = ((int32_t)s_cal.AC2 * B6) >> 11;
    int32_t X3 = X1 + X2;
    int32_t B3 = ((((int32_t)s_cal.AC1 * 4 + X3) << oss) + 2) / 4;

    X1 = ((int32_t)s_cal.AC3 * B6) >> 13;
    X2 = ((int32_t)s_cal.B1 * ((B6 * B6) >> 12)) >> 16;
    X3 = ((X1 + X2) + 2) >> 2;
    uint32_t B4 = ((uint32_t)s_cal.AC4 * (uint32_t)(X3 + 32768)) >> 15;
    uint32_t B7 = ((uint32_t)up - (uint32_t)B3) * (uint32_t)(50000UL >> oss);

    int32_t p;
    if (B7 < 0x80000000UL)
        p = (int32_t)((B7 * 2) / B4);
    else
        p = (int32_t)((B7 / B4) * 2);

    X1 = (p >> 8) * (p >> 8);
    X1 = (X1 * 3038) >> 16;
    X2 = (-7357 * p) >> 16;
    p += (X1 + X2 + 3791) >> 4;

    return p;   /* Pascal */
}

/* ── API pública ─────────────────────────────────────────────────────────── */

esp_err_t bmp180_init(i2c_master_dev_handle_t dev)
{
    if (!dev) return ESP_ERR_INVALID_ARG;
    s_dev = dev;

    uint8_t chip_id = 0;
    ESP_RETURN_ON_ERROR(reg_read(REG_ID, &chip_id, 1), TAG, "chip ID");

    if (chip_id != CHIP_ID) {
        ESP_LOGE(TAG, "Chip ID inválido: esperado 0x%02X, recebido 0x%02X",
                 CHIP_ID, chip_id);
        return ESP_ERR_NOT_FOUND;
    }
    ESP_LOGI(TAG, "BMP180 encontrado (ID=0x%02X)", chip_id);

    return load_calibration();
}

float bmp180_get_temperature(void)
{
    int32_t ut = 0;
    if (read_raw_temp(&ut) != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao ler temperatura");
        return -999.0f;
    }
    int32_t t = compensate_temp(ut);
    return (float)t * 0.1f;
}

float bmp180_get_pressure(uint8_t oss)
{
    /* Temperatura deve ser lida primeiro para atualizar s_B5 */
    int32_t ut = 0;
    if (read_raw_temp(&ut) != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao ler temperatura (para pressão)");
        return -999.0f;
    }
    compensate_temp(ut);

    int32_t up = 0;
    if (read_raw_pres(oss, &up) != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao ler pressão");
        return -999.0f;
    }

    int32_t p_pa = compensate_pres(up, oss);
    return (float)p_pa / 100.0f;   /* Pa → hPa */
}

float bmp180_get_altitude(uint8_t oss)
{
    float p_hpa = bmp180_get_pressure(oss);
    if (p_hpa < 0.0f) return -999.0f;
    /* Fórmula ISA: ref = 1013.25 hPa */
    return 44330.0f * (1.0f - powf(p_hpa / 1013.25f, 1.0f / 5.255f));
}