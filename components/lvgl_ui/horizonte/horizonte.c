/*
 * horizonte.c - Render del horizonte artificial.
 *
 * Por que no se rota un PNG con LVGL: lv_img con angulo hace una
 * transformacion generica (coordenadas inversas + filtrado) por cada pixel de
 * una imagen grande, y en LVGL 8 eso es lento. Aca cada pixel del disco cuesta
 * unas pocas sumas enteras:
 *
 *   Para cada pixel (dx, dy) respecto del centro, en el marco del horizonte:
 *       u =  dx*cos(alabeo) - dy*sin(alabeo)     (a lo largo del horizonte)
 *       v =  dx*sin(alabeo) + dy*cos(alabeo)     (perpendicular, + hacia abajo)
 *       d =  v - cabeceo * px_por_grado          (distancia a la linea de horizonte)
 *   d < 0 -> cielo, d > 0 -> tierra. u y v se calculan una vez por fila; al
 *   avanzar un pixel a la derecha solo se suma cos() a u y sin() a v (punto
 *   fijo Q16). La escala de cabeceo y el indice de alabeo son mascaras alfa
 *   (horizonte_texturas.c) que se leen en (u, d) y (u, v) con interpolacion
 *   bilineal y se mezclan en blanco con tablas precalculadas.
 */
#include "horizonte.h"
#include "horizonte_texturas.h"

#include <math.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "horizonte";

#define N        HZ_IMG
#define Q        16
#define UNO      (1 << Q)
#define MEDIO    (1 << (Q - 1))
#define PPD      (HZ_PX_POR_GRADO_X1000 / 1000.0f)

#define LOG_FPS_MS   2000

static lv_obj_t *s_img;
static lv_obj_t *s_bola;
static lv_color_t *s_buf;
static lv_img_dsc_t s_dsc;
static int16_t s_semi[N];                 /* semiancho del disco por fila */
static lv_color_t s_lut_cielo[17], s_lut_tierra[17];
static lv_color_t s_cielo, s_tierra;

static float s_ult_alabeo = 1e9f, s_ult_cabeceo = 1e9f;
static int s_bola_x = 9999, s_bola_y = 9999;

/* estadisticas */
static uint32_t s_cuadros, s_refrescos, s_us_render, s_ms_refresco;
static int64_t s_t_log;

static void monitor_cb(lv_disp_drv_t *drv, uint32_t time_ms, uint32_t px)
{
    (void)drv;
    (void)px;
    s_refrescos++;
    s_ms_refresco += time_ms;
}

static inline uint32_t bilineal(const uint8_t *t, int w, int32_t tx, int32_t ty)
{
    const uint8_t *r0 = t + (ty >> Q) * w + (tx >> Q);
    const uint8_t *r1 = r0 + w;
    const uint32_t fx = (uint32_t)(tx >> (Q - 8)) & 0xFF;
    const uint32_t fy = (uint32_t)(ty >> (Q - 8)) & 0xFF;
    const uint32_t arr = r0[0] * (256 - fx) + r0[1] * fx;
    const uint32_t aba = r1[0] * (256 - fx) + r1[1] * fx;
    return (arr * (256 - fy) + aba * fy) >> 16;
}

static void render(float alabeo, float cabeceo)
{
    const float rad = alabeo * 0.0174532925f;
    const float s = sinf(rad), c = cosf(rad);
    const int32_t S = (int32_t)lrintf(s * UNO);
    const int32_t C = (int32_t)lrintf(c * UNO);
    const int32_t P = (int32_t)lrintf(cabeceo * PPD * UNO);

    const int32_t LINEA = (int32_t)(1.25f * UNO);         /* linea de horizonte ~2.5 px */
    const int32_t OFF_LAD_X = (HZ_LAD_U0 << Q) - MEDIO;
    const int32_t OFF_LAD_Y = (HZ_LAD_T0 << Q) - MEDIO;
    const int32_t OFF_PUN_X = (HZ_PUN_U0_X2 << (Q - 1)) - MEDIO;
    const int32_t OFF_PUN_Y = -(HZ_PUN_V_TOP * UNO) - MEDIO;

    for (int y = 0; y < N; y++) {
        const int hw = s_semi[y];
        if (hw == 0) continue;
        const int x0 = N / 2 - hw;
        const float fdy = (float)y + 0.5f - N / 2;
        const float fdx = (float)x0 + 0.5f - N / 2;
        int32_t u = (int32_t)lrintf((fdx * c - fdy * s) * UNO);
        int32_t v = (int32_t)lrintf((fdx * s + fdy * c) * UNO);
        lv_color_t *p = s_buf + y * N + x0;

        for (int i = 0; i < 2 * hw; i++) {
            const int32_t d = v - P;
            uint32_t a = 0;

            /* linea de horizonte (antialias) */
            const int32_t ad = d < 0 ? -d : d;
            if (ad < LINEA) {
                a = (uint32_t)(LINEA - ad) >> (Q - 8);
                if (a > 255) a = 255;
            }

            /* escala de cabeceo: gira y se desplaza con el cabeceo */
            const int32_t tx = u + OFF_LAD_X;
            const int32_t ty = d + OFF_LAD_Y;
            if ((uint32_t)(tx >> Q) < HZ_LAD_W - 1 && (uint32_t)(ty >> Q) < HZ_LAD_H - 1) {
                const uint32_t b = bilineal(hz_tex_escala, HZ_LAD_W, tx, ty);
                if (b > a) a = b;
            }

            /* indice de alabeo: solo gira */
            const int32_t py = v + OFF_PUN_Y;
            if ((uint32_t)(py >> Q) < HZ_PUN_H - 1) {
                const int32_t px = u + OFF_PUN_X;
                if ((uint32_t)(px >> Q) < HZ_PUN_W - 1) {
                    const uint32_t b = bilineal(hz_tex_puntero, HZ_PUN_W, px, py);
                    if (b > a) a = b;
                }
            }

            if (d < 0) {
                *p++ = a ? s_lut_cielo[(a + 8) >> 4] : s_cielo;
            } else {
                *p++ = a ? s_lut_tierra[(a + 8) >> 4] : s_tierra;
            }
            u += C;
            v += S;
        }
    }
}

static void mover_bola(float bola)
{
    if (!s_bola) return;
    if (bola > HZ_BOLA_MAX_GRADOS) bola = HZ_BOLA_MAX_GRADOS;
    if (bola < -HZ_BOLA_MAX_GRADOS) bola = -HZ_BOLA_MAX_GRADOS;
    const float r = bola * 0.0174532925f;
    /* ImgBola esta alineada al CENTRO del panel: x/y son desplazamientos */
    const int x = (int)lrintf(HZ_TUBO_RADIO * sinf(r));
    const int y = (int)lrintf(HZ_TUBO_RADIO * cosf(r));
    if (x != s_bola_x || y != s_bola_y) {
        s_bola_x = x;
        s_bola_y = y;
        lv_obj_set_pos(s_bola, x, y);
    }
}

void horizonte_iniciar(lv_obj_t *img_horizonte, lv_obj_t *img_bola)
{
    s_img = img_horizonte;
    s_bola = img_bola;

    if (!s_buf) {
        const size_t bytes = (size_t)N * N * sizeof(lv_color_t);
        s_buf = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!s_buf) {
            s_buf = heap_caps_malloc(bytes, MALLOC_CAP_DEFAULT);
        }
        if (!s_buf) {
            ESP_LOGE(TAG, "sin memoria para el buffer (%u B)", (unsigned)bytes);
            return;
        }
        for (int i = 0; i < N * N; i++) s_buf[i] = lv_color_black();
    }

    /* semiancho del disco en cada fila */
    for (int y = 0; y < N; y++) {
        const float dy = (float)y + 0.5f - N / 2;
        const float r2 = (float)HZ_RADIO * HZ_RADIO - dy * dy;
        s_semi[y] = r2 > 0 ? (int16_t)lrintf(sqrtf(r2)) : 0;
    }

    /* colores y tablas de mezcla con blanco (17 niveles de alfa) */
    s_cielo = lv_color_hex(HZ_COLOR_CIELO);
    s_tierra = lv_color_hex(HZ_COLOR_TIERRA);
    for (int i = 0; i <= 16; i++) {
        const lv_opa_t mix = (lv_opa_t)(i >= 16 ? 255 : i * 16);
        s_lut_cielo[i] = lv_color_mix(lv_color_white(), s_cielo, mix);
        s_lut_tierra[i] = lv_color_mix(lv_color_white(), s_tierra, mix);
    }

    memset(&s_dsc, 0, sizeof(s_dsc));
    s_dsc.header.always_zero = 0;
    s_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    s_dsc.header.w = N;
    s_dsc.header.h = N;
    s_dsc.data_size = (uint32_t)N * N * sizeof(lv_color_t);
    s_dsc.data = (const uint8_t *)s_buf;

    if (s_img) {
        lv_img_set_src(s_img, &s_dsc);
        lv_obj_clear_flag(s_img, LV_OBJ_FLAG_CLICKABLE);
        lv_disp_t *disp = lv_obj_get_disp(s_img);
        if (disp && disp->driver && disp->driver->monitor_cb == NULL) {
            disp->driver->monitor_cb = monitor_cb;
        }
    }
    s_t_log = esp_timer_get_time();
    horizonte_forzar_redibujo();
    ESP_LOGI(TAG, "listo: %dx%d px, radio %d, %.1f px/grado", N, N, HZ_RADIO, (double)PPD);
}

void horizonte_forzar_redibujo(void)
{
    s_ult_alabeo = 1e9f;
    s_ult_cabeceo = 1e9f;
    s_bola_x = s_bola_y = 9999;
}

void horizonte_actualizar(float alabeo, float cabeceo, float bola)
{
    if (!s_buf || !s_img) return;

    mover_bola(bola);

    float da = alabeo - s_ult_alabeo;
    if (da > 180.0f) da -= 360.0f;
    if (da < -180.0f) da += 360.0f;
    if (fabsf(da) >= 0.05f || fabsf(cabeceo - s_ult_cabeceo) >= 0.03f) {
        s_ult_alabeo = alabeo;
        s_ult_cabeceo = cabeceo;
        const int64_t t0 = esp_timer_get_time();
        render(alabeo, cabeceo);
        s_us_render += (uint32_t)(esp_timer_get_time() - t0);
        s_cuadros++;
        lv_img_cache_invalidate_src(&s_dsc);
        lv_obj_invalidate(s_img);
    }

#if LOG_FPS_MS > 0
    const int64_t t = esp_timer_get_time();
    if (t - s_t_log >= (int64_t)LOG_FPS_MS * 1000) {
        const float seg = (float)(t - s_t_log) * 1e-6f;
        ESP_LOGI(TAG, "pantalla %.1f fps (refresco medio %lu ms) | horizonte %.1f cuadros/s, render %lu us",
                 (double)(s_refrescos / seg),
                 (unsigned long)(s_refrescos ? s_ms_refresco / s_refrescos : 0),
                 (double)(s_cuadros / seg),
                 (unsigned long)(s_cuadros ? s_us_render / s_cuadros : 0));
        s_t_log = t;
        s_cuadros = s_refrescos = s_us_render = s_ms_refresco = 0;
    }
#endif
}
