#include "bsp_touch.h"
#include "bsp_display.h"

#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch_cst816s.h"
#include "esp_log.h"

static const char *TAG = "bsp_touch";
static esp_lcd_touch_handle_t s_touch_handle = NULL;

void bsp_touch_init(i2c_master_bus_handle_t bus_handle)
{
    esp_lcd_panel_io_handle_t tp_io = NULL;
    esp_lcd_panel_io_i2c_config_t io_cfg = ESP_LCD_TOUCH_IO_I2C_CST816S_CONFIG();
    io_cfg.scl_speed_hz = 400000;
    if (esp_lcd_new_panel_io_i2c(bus_handle, &io_cfg, &tp_io) != ESP_OK) {
        ESP_LOGW(TAG, "No se pudo crear el IO I2C del tactil");
        return;
    }

    esp_lcd_touch_config_t tp_cfg = {};
    tp_cfg.x_max = BSP_LCD_NATIVE_H_RES;
    tp_cfg.y_max = BSP_LCD_NATIVE_V_RES;
    tp_cfg.rst_gpio_num = BSP_PIN_TP_RST;
    tp_cfg.int_gpio_num = BSP_PIN_TP_INT;

#if BSP_DISPLAY_ROTATION == 90
    tp_cfg.flags.swap_xy = 1;
    tp_cfg.flags.mirror_x = 1;
    tp_cfg.flags.mirror_y = 0;
#elif BSP_DISPLAY_ROTATION == 180
    tp_cfg.flags.swap_xy = 0;
    tp_cfg.flags.mirror_x = 1;
    tp_cfg.flags.mirror_y = 1;
#elif BSP_DISPLAY_ROTATION == 270
    tp_cfg.flags.swap_xy = 1;
    tp_cfg.flags.mirror_x = 0;
    tp_cfg.flags.mirror_y = 1;
#else
    tp_cfg.flags.swap_xy = 0;
    tp_cfg.flags.mirror_x = 0;
    tp_cfg.flags.mirror_y = 0;
#endif

    ESP_LOGI(TAG, "Init touch controller CST816");
    esp_err_t err = esp_lcd_touch_new_i2c_cst816s(tp_io, &tp_cfg, &s_touch_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "CST816 no respondio (%s): se sigue sin tactil", esp_err_to_name(err));
        s_touch_handle = NULL;
    }
}

esp_lcd_touch_handle_t bsp_touch_get_handle(void)
{
    return s_touch_handle;
}
