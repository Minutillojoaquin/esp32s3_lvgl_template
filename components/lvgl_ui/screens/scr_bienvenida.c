#include "scr_bienvenida.h"
#include "screens.h"
#include "ui.h"
#include "esp_log.h"

#define BIENVENIDA_MS  3000

static const char *TAG = "scr_bienvenida";
static lv_timer_t *s_timer = NULL;

static void on_timeout(lv_timer_t *t)
{
    (void)t;
    s_timer = NULL;              /* repeat_count = 1: LVGL lo borra solo */
    ui_screens_navigate(SCREEN_HORIZONTE);
}

void scr_bienvenida_prepare(void)
{
    ESP_LOGD(TAG, "prepare");
}

void scr_bienvenida_init(void)
{
    /* El cambio de pantalla se hace aca (no con un evento de SquareLine)
     * para que funcione igual despues de cada exportacion. */
    if (s_timer == NULL) {
        s_timer = lv_timer_create(on_timeout, BIENVENIDA_MS, NULL);
        lv_timer_set_repeat_count(s_timer, 1);
    }
}

void scr_bienvenida_uninit(void)
{
    if (s_timer) {
        lv_timer_del(s_timer);
        s_timer = NULL;
    }
}

void scr_bienvenida_step(void)
{
}
