#include "ssd1306.h"
#include "i2c.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <string.h>
#include "esp_log.h"

static const char *TAG = "SSD1306";

uint8_t SSD1306_Buffer[SSD1306_WIDTH * SSD1306_HEIGHT / 8];

static uint8_t CurrentX = 0;
static uint8_t CurrentY = 0;

static i2c_master_dev_handle_t ssd1306_dev = NULL;

/* Funções internas */
static esp_err_t ssd1306_write_command(uint8_t cmd);
static esp_err_t ssd1306_write_data(uint8_t *data, size_t len);

/************************************************************/

static esp_err_t ssd1306_write_command(uint8_t cmd)
{
    uint8_t buffer[2];

    buffer[0] = 0x00; /* Command */
    buffer[1] = cmd;

    return i2c_master_transmit(ssd1306_dev,
                               buffer,
                               sizeof(buffer),
                               -1);
}

/************************************************************/

static esp_err_t ssd1306_write_data(uint8_t *data, size_t len)
{
    uint8_t tx[len + 1];

    tx[0] = 0x40; /* Data */

    memcpy(&tx[1], data, len);

    return i2c_master_transmit(ssd1306_dev,
                               tx,
                               len + 1,
                               -1);
}

/************************************************************/

bool ssd1306_init(void)
{
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = SSD1306_I2C_ADDR,
        .scl_speed_hz = I2C_MASTER_FREQ_HZ,
    };

    if (i2c_master_bus_add_device(i2c_bus_handle,
                                  &dev_cfg,
                                  &ssd1306_dev) != ESP_OK)
    {
        ESP_LOGE(TAG, "Erro adicionando SSD1306");
        return false;
    }

    vTaskDelay(pdMS_TO_TICKS(100));

    ssd1306_write_command(0xAE);

    ssd1306_write_command(0x20);
    ssd1306_write_command(0x00);

    ssd1306_write_command(0xB0);

    ssd1306_write_command(0xC8);

    ssd1306_write_command(0x00);
    ssd1306_write_command(0x10);

    ssd1306_write_command(0x40);

    ssd1306_write_command(0x81);
    ssd1306_write_command(0xFF);

    ssd1306_write_command(0xA1);

    ssd1306_write_command(0xA6);

    ssd1306_write_command(0xA8);
    ssd1306_write_command(0x3F);

    ssd1306_write_command(0xA4);

    ssd1306_write_command(0xD3);
    ssd1306_write_command(0x00);

    ssd1306_write_command(0xD5);
    ssd1306_write_command(0xF0);

    ssd1306_write_command(0xD9);
    ssd1306_write_command(0x22);

    ssd1306_write_command(0xDA);
    ssd1306_write_command(0x12);

    ssd1306_write_command(0xDB);
    ssd1306_write_command(0x20);

    ssd1306_write_command(0x8D);
    ssd1306_write_command(0x14);

    ssd1306_write_command(0xAF);

    ssd1306_fill(Black);
    ssd1306_update_screen();

    ESP_LOGI(TAG, "SSD1306 inicializado");

    return true;
}

/************************************************************/

void ssd1306_fill(SSD1306_COLOR color)
{
    memset(SSD1306_Buffer,
           (color == White) ? 0xFF : 0x00,
           sizeof(SSD1306_Buffer));
}

/************************************************************/

void ssd1306_update_screen(void)
{
    for (uint8_t page = 0; page < 8; page++)
    {
        ssd1306_write_command(0xB0 + page);
        ssd1306_write_command(0x00);
        ssd1306_write_command(0x10);

        ssd1306_write_data(
            &SSD1306_Buffer[SSD1306_WIDTH * page],
            SSD1306_WIDTH);
    }
}

/************************************************************/

void ssd1306_draw_pixel(uint8_t x,
                        uint8_t y,
                        SSD1306_COLOR color)
{
    if (x >= SSD1306_WIDTH)
        return;

    if (y >= SSD1306_HEIGHT)
        return;

    if (color == White)
    {
        SSD1306_Buffer[x + (y / 8) * SSD1306_WIDTH] |=
            (1 << (y % 8));
    }
    else
    {
        SSD1306_Buffer[x + (y / 8) * SSD1306_WIDTH] &=
            ~(1 << (y % 8));
    }
}

/************************************************************/

void ssd1306_set_cursor(uint8_t x,
                        uint8_t y)
{
    CurrentX = x;
    CurrentY = y;
}

/************************************************************/

char ssd1306_write_char(char ch,
                        FontDef Font,
                        SSD1306_COLOR color)
{
    uint32_t i, b, j;

    if (ch < 32 || ch > 126)
        return 0;

    for (i = 0; i < Font.Height; i++)
    {
        b = Font.data[(ch - 32) * Font.Height + i];

        for (j = 0; j < Font.Width; j++)
        {
            if ((b << j) & 0x8000)
            {
                ssd1306_draw_pixel(
                    CurrentX + j,
                    CurrentY + i,
                    color);
            }
            else
            {
                ssd1306_draw_pixel(
                    CurrentX + j,
                    CurrentY + i,
                    (SSD1306_COLOR)!color);
            }
        }
    }

    CurrentX += Font.Width;

    return ch;
}

/************************************************************/

char ssd1306_write_string(const char *str,
                          FontDef Font,
                          SSD1306_COLOR color)
{
    while (*str)
    {
        if (!ssd1306_write_char(*str,
                                Font,
                                color))
        {
            return *str;
        }

        str++;
    }

    return *str;
}