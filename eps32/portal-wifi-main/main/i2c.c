#include "i2c.h"
#include "esp_log.h"

static const char *TAG = "I2C";

i2c_master_bus_handle_t i2c_bus_handle = NULL;

esp_err_t i2c_master_init(void)
{
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_MASTER_NUM,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    esp_err_t ret = i2c_new_master_bus(&bus_config, &i2c_bus_handle);

    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "I2C inicializado");
    } else {
        ESP_LOGE(TAG, "Erro ao inicializar I2C");
    }

    return ret;
}