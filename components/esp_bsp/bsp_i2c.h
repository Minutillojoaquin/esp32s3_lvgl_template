#ifndef __BSP_I2C_H__
#define __BSP_I2C_H__

#include "driver/i2c_master.h"
#include "driver/gpio.h"

/* Waveshare ESP32-S3-Touch-LCD-2: bus I2C compartido por el tactil CST816D
 * (0x15) y el IMU QMI8658 (0x6B). */
#define BSP_PIN_I2C_SDA   GPIO_NUM_48
#define BSP_PIN_I2C_SCL   GPIO_NUM_47
#define BSP_I2C_PORT_NUM  0

#ifdef __cplusplus
extern "C" {
#endif

i2c_master_bus_handle_t bsp_i2c_init(void);

#ifdef __cplusplus
}
#endif

#endif //__BSP_I2C_H__
