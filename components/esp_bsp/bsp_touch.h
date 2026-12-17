#ifndef __BSP_TOUCH_H__
#define __BSP_TOUCH_H__

#include "driver/i2c_master.h"
#include "esp_lcd_touch.h"

/* CST816D: en esta placa INT y RST no estan cableados a GPIO */
#define BSP_PIN_TP_INT    GPIO_NUM_NC
#define BSP_PIN_TP_RST    GPIO_NUM_NC

#ifdef __cplusplus
extern "C" {
#endif

/* Inicializa el tactil. Si el chip no responde, solo avisa por log y sigue
 * (el horizonte no necesita el tactil; asi nunca entra en bucle de reinicios). */
void bsp_touch_init(i2c_master_bus_handle_t bus_handle);

/* NULL si el tactil no se pudo inicializar */
esp_lcd_touch_handle_t bsp_touch_get_handle(void);

#ifdef __cplusplus
}
#endif

#endif
