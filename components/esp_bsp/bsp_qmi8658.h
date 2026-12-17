#ifndef __BSP_QMI8658_H__
#define __BSP_QMI8658_H__

/*
 * Driver minimo del IMU QMI8658 (acelerometro + giroscopo de 3 ejes) por I2C,
 * usando el driver nuevo i2c_master de ESP-IDF 5.x (el mismo bus que el tactil).
 *
 * Configuracion elegida:
 *   - Acelerometro +-4 g   (8192 LSB/g)
 *   - Giroscopo   +-512 dps (64 LSB/dps)
 *   - ODR 448.4 Hz en ambos, con el filtro pasa-bajos interno activado
 *     (corte ~13 % del ODR = ~60 Hz) como antialias, porque se lee a 200 Hz.
 *
 * Los valores se devuelven en los EJES DEL CHIP. La conversion a los ejes del
 * avion se hace en sensor_actitud (actitud.c).
 */

#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

#define BSP_QMI8658_ADDR        0x6B
#define BSP_QMI8658_WHO_AM_I    0x05

typedef struct {
    float acc_g[3];     /* aceleracion especifica [g] (en reposo y plano, Z = +1 g) */
    float gyr_dps[3];   /* velocidad angular [grados/s] */
} bsp_qmi8658_muestra_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Detecta (WHO_AM_I), resetea y configura el sensor. */
esp_err_t bsp_qmi8658_init(i2c_master_bus_handle_t bus);

/* Lee los 12 bytes de datos (ax, ay, az, gx, gy, gz) en una sola transaccion. */
esp_err_t bsp_qmi8658_leer(bsp_qmi8658_muestra_t *m);

#ifdef __cplusplus
}
#endif

#endif
