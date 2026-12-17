#include "bsp_qmi8658.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "qmi8658";

/* Registros (hoja de datos QMI8658) */
#define REG_WHO_AM_I   0x00
#define REG_CTRL1      0x02   /* interfaz: auto-incremento de direccion */
#define REG_CTRL2      0x03   /* acelerometro: escala + ODR */
#define REG_CTRL3      0x04   /* giroscopo: escala + ODR */
#define REG_CTRL5      0x06   /* filtros pasa-bajos */
#define REG_CTRL7      0x08   /* habilitar sensores */
#define REG_AX_L       0x35   /* AX_L .. GZ_H = 12 bytes consecutivos */
#define REG_RESET      0x60

#define CTRL1_ADDR_AI          0x40             /* auto-incremento, little endian */
#define CTRL2_ACC_4G_448HZ     ((0x1 << 4) | 0x4)
#define CTRL3_GYR_512DPS_448HZ ((0x5 << 4) | 0x4)
#define CTRL5_LPF              ((0x3 << 5) | (1 << 4) | (0x3 << 1) | 1) /* gLPF y aLPF, modo 3 */
#define CTRL7_ACC_GYR_EN       0x03

#define ACC_LSB_POR_G      8192.0f
#define GYR_LSB_POR_DPS    64.0f

#define I2C_TIMEOUT_MS     10

static i2c_master_dev_handle_t s_dev = NULL;

static esp_err_t escribir(uint8_t reg, uint8_t valor)
{
    uint8_t buf[2] = { reg, valor };
    return i2c_master_transmit(s_dev, buf, sizeof(buf), I2C_TIMEOUT_MS);
}

static esp_err_t leer(uint8_t reg, uint8_t *datos, size_t n)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, datos, n, I2C_TIMEOUT_MS);
}

esp_err_t bsp_qmi8658_init(i2c_master_bus_handle_t bus)
{
    if (s_dev == NULL) {
        i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = BSP_QMI8658_ADDR,
            .scl_speed_hz = 400000,
        };
        ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &cfg, &s_dev), TAG, "add device");
    }

    uint8_t id = 0;
    ESP_RETURN_ON_ERROR(leer(REG_WHO_AM_I, &id, 1), TAG, "sin respuesta en 0x%02X", BSP_QMI8658_ADDR);
    if (id != BSP_QMI8658_WHO_AM_I) {
        ESP_LOGE(TAG, "WHO_AM_I = 0x%02X (se esperaba 0x05)", id);
        return ESP_ERR_NOT_FOUND;
    }

    ESP_RETURN_ON_ERROR(escribir(REG_RESET, 0xB0), TAG, "reset");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(escribir(REG_CTRL1, CTRL1_ADDR_AI), TAG, "ctrl1");
    ESP_RETURN_ON_ERROR(escribir(REG_CTRL2, CTRL2_ACC_4G_448HZ), TAG, "ctrl2");
    ESP_RETURN_ON_ERROR(escribir(REG_CTRL3, CTRL3_GYR_512DPS_448HZ), TAG, "ctrl3");
    ESP_RETURN_ON_ERROR(escribir(REG_CTRL5, CTRL5_LPF), TAG, "ctrl5");
    ESP_RETURN_ON_ERROR(escribir(REG_CTRL7, CTRL7_ACC_GYR_EN), TAG, "ctrl7");
    vTaskDelay(pdMS_TO_TICKS(80));   /* arranque del giroscopo */

    ESP_LOGI(TAG, "QMI8658 listo: +-4 g, +-512 dps, ODR 448 Hz, LPF on");
    return ESP_OK;
}

esp_err_t bsp_qmi8658_leer(bsp_qmi8658_muestra_t *m)
{
    uint8_t raw[12];
    ESP_RETURN_ON_FALSE(s_dev, ESP_ERR_INVALID_STATE, TAG, "no inicializado");
    esp_err_t err = leer(REG_AX_L, raw, sizeof(raw));
    if (err != ESP_OK) {
        return err;
    }
    for (int i = 0; i < 3; i++) {
        int16_t a = (int16_t)(raw[2 * i] | (raw[2 * i + 1] << 8));
        int16_t g = (int16_t)(raw[6 + 2 * i] | (raw[6 + 2 * i + 1] << 8));
        m->acc_g[i] = (float)a / ACC_LSB_POR_G;
        m->gyr_dps[i] = (float)g / GYR_LSB_POR_DPS;
    }
    return ESP_OK;
}
