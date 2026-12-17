#include "scr_horizonte.h"
#include "screens.h"
#include "ui.h"             /* ui_ImgHorizonte, ui_ImgBola (SquareLine) */
#include "horizonte.h"
#include "actitud.h"
#include "esp_log.h"

static const char *TAG = "scr_horizonte";
static uint32_t s_ult_muestra = 0;

void scr_horizonte_prepare(void)
{
    /* Una sola vez al arrancar: engancha el buffer propio a ImgHorizonte */
    horizonte_iniciar(ui_ImgHorizonte, ui_ImgBola);
    ESP_LOGD(TAG, "prepare");
}

void scr_horizonte_init(void)
{
    horizonte_forzar_redibujo();
    s_ult_muestra = 0;
}

void scr_horizonte_uninit(void)
{
}

void scr_horizonte_step(void)
{
    /* Cada 20 ms (timer de lvgl_ui.c, ya dentro del lock de LVGL) */
    actitud_t a;
    actitud_obtener(&a);
    if (!a.valido || a.muestras == s_ult_muestra) {
        return;
    }
    s_ult_muestra = a.muestras;
    horizonte_actualizar(a.alabeo, a.cabeceo, a.bola);
}
