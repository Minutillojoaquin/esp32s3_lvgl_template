#include "esp_lvgl_port.h"
#include "esp_log.h"

#include "bsp_i2c.h"
#include "bsp_display.h"
#include "bsp_touch.h"
#include "bsp_lvgl.h"

#include "actitud.h"
#include "lvgl_ui.h"

static const char *TAG = "main";

/* El horizonte no usa el tactil. En 0 el bus I2C queda solo para el IMU
 * (lecturas a 200 Hz sin esperar al CST816). Poner 1 para habilitarlo. */
#define USAR_TACTIL 0

/** @brief App entry point */
void app_main(void) {
    // Perifericos: un solo bus I2C para el tactil (0x15) y el IMU (0x6B)
    i2c_master_bus_handle_t i2c_bus = bsp_i2c_init();
    bsp_display_init();
#if USAR_TACTIL
    bsp_touch_init(i2c_bus);
#endif
    ESP_ERROR_CHECK(bsp_lvgl_init());
    bsp_display_brightness_init();
    bsp_display_set_brightness(100);

    // IMU + filtro complementario (tarea de 200 Hz en el nucleo 0).
    // Si el sensor no responde se avisa y la interfaz arranca igual.
    if (actitud_iniciar(i2c_bus) != ESP_OK) {
        ESP_LOGE(TAG, "No se encontro el QMI8658: el horizonte queda quieto");
    }

    // Always take LVGL mutex before doing anything with LVGL
    if (lvgl_port_lock(0)) {
        lvgl_ui_start();
        lvgl_port_unlock();
    }
}
