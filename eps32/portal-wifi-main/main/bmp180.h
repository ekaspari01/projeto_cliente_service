#ifndef BMP180_H
#define BMP180_H

#include <stdint.h>
#include "driver/i2c_master.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  Inicializa o sensor BMP180 e carrega os coeficientes de calibração.
 *
 * @param  dev  Handle do dispositivo I2C criado com i2c_master_bus_add_device().
 * @return ESP_OK em sucesso, código de erro caso contrário.
 */
esp_err_t bmp180_init(i2c_master_dev_handle_t dev);

/**
 * @brief  Lê a temperatura compensada.
 * @return Temperatura em graus Celsius.
 */
float bmp180_get_temperature(void);

/**
 * @brief  Lê a pressão compensada.
 *
 * @param  oss  Oversampling: 0=ultra low power  (~4.5 ms)
 *                            1=standard          (~7.5 ms)
 *                            2=high res          (~13.5 ms)
 *                            3=ultra high res    (~25.5 ms)
 * @return Pressão em hPa (hectopascal).
 */
float bmp180_get_pressure(uint8_t oss);

/**
 * @brief  Calcula altitude pela pressão atual (fórmula ISA, ref = 1013.25 hPa).
 *
 * @param  oss  Oversampling (igual ao de bmp180_get_pressure).
 * @return Altitude em metros.
 */
float bmp180_get_altitude(uint8_t oss);

#ifdef __cplusplus
}
#endif

#endif /* BMP180_H */