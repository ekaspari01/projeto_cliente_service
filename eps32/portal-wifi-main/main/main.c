#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_check.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "lwip/inet.h"

#include "nvs_flash.h"
#include "esp_log.h"
#include "driver/i2c_master.h"

#include "wifi.h"
#include "bmp180.h"

#define SERVER_PORT     5000
#define I2C_SDA_PIN     21
#define I2C_SCL_PIN     22
#define I2C_FREQ_HZ     400000
#define SENSOR_INTERVAL_MS  1000

static const char *TAG = "BMP180_SERVER";

/* ── Dados compartilhados entre tasks ───────────────────────────────────── */
typedef struct {
    float temperatura;
    float pressao;
    float altitude;
} sensor_data_t;

static sensor_data_t  sensor_data  = {0};
static SemaphoreHandle_t sensor_mutex = NULL;

/* ── Task: leitura periódica do BMP180 ──────────────────────────────────── */
static void task_sensor(void *pv)
{
    while (1)
    {
        float temp  = bmp180_get_temperature();
        float press = bmp180_get_pressure(0);
        float alt   = bmp180_get_altitude(0);

        ESP_LOGI(TAG, "Temp: %.2f C | Pressao: %.2f hPa | Altitude: %.2f m",
                 temp, press, alt);

        xSemaphoreTake(sensor_mutex, portMAX_DELAY);
        sensor_data.temperatura = temp;
        sensor_data.pressao     = press;
        sensor_data.altitude    = alt;
        xSemaphoreGive(sensor_mutex);

        vTaskDelay(pdMS_TO_TICKS(SENSOR_INTERVAL_MS));
    }
}

/* ── Task: servidor TCP ─────────────────────────────────────────────────── */
static void task_tcp_server(void *pv)
{
    struct sockaddr_in server_addr = {
        .sin_family      = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port        = htons(SERVER_PORT),
    };

    int server_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (server_socket < 0) {
        ESP_LOGE(TAG, "Erro criando socket");
        vTaskDelete(NULL);
    }

    /* Reutiliza porta imediatamente após reinício */
    int opt = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    if (bind(server_socket, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        ESP_LOGE(TAG, "Erro bind");
        close(server_socket);
        vTaskDelete(NULL);
    }

    listen(server_socket, 5);
    ESP_LOGI(TAG, "Servidor TCP escutando na porta %d", SERVER_PORT);

    while (1)
    {
        struct sockaddr_in client_addr;
        socklen_t len = sizeof(client_addr);

        int client = accept(server_socket,
                            (struct sockaddr *)&client_addr, &len);
        if (client < 0) continue;

        ESP_LOGI(TAG, "Cliente conectado: %s",
                 inet_ntoa(client_addr.sin_addr));

        while (1)
        {
            float temp, press, alt;

            xSemaphoreTake(sensor_mutex, portMAX_DELAY);
            temp  = sensor_data.temperatura;
            press = sensor_data.pressao;
            alt   = sensor_data.altitude;
            xSemaphoreGive(sensor_mutex);

            char tx_buffer[128];
            snprintf(tx_buffer, sizeof(tx_buffer),
                     "TEMP=%.2f;PRESS=%.2f;ALT=%.2f\n",
                     temp, press, alt);

            if (send(client, tx_buffer, strlen(tx_buffer), 0) < 0) {
                ESP_LOGW(TAG, "Cliente desconectado");
                break;
            }

            vTaskDelay(pdMS_TO_TICKS(1000));
        }

        close(client);
    }
}

/* ── Inicialização I2C + BMP180 ─────────────────────────────────────────── */
static esp_err_t bmp180_setup(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port          = I2C_NUM_0,
        .sda_io_num        = I2C_SDA_PIN,
        .scl_io_num        = I2C_SCL_PIN,
        .clk_source        = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &bus), TAG, "bus");

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = 0x77,
        .scl_speed_hz    = I2C_FREQ_HZ,
    };

    i2c_master_dev_handle_t dev;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev_cfg, &dev),
                        TAG, "add device");

    return bmp180_init(dev);
}

/* ── app_main ───────────────────────────────────────────────────────────── */
void app_main(void)
{
    /* NVS */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    /* Mutex */
    sensor_mutex = xSemaphoreCreateMutex();
    if (sensor_mutex == NULL) {
        ESP_LOGE(TAG, "Erro ao criar mutex");
        return;
    }

    /* Wi-Fi */
    wifi_init_apsta();

    /* BMP180 */
    if (bmp180_setup() != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao inicializar BMP180");
        return;
    }
    ESP_LOGI(TAG, "BMP180 inicializado");

    /* Tasks */
    xTaskCreate(task_sensor,     "sensor",     2048, NULL, 6, NULL);
    xTaskCreate(task_tcp_server, "tcp_server", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG, "Sistema iniciado");
}