/*
 * actitud.c - Filtro complementario para el horizonte artificial.
 *
 * IDEA DEL FILTRO (para explicar en una linea):
 *   Se guarda la direccion de "abajo" (vector gravedad g) vista desde el avion.
 *   1) El GIROSCOPO gira ese vector cada 5 ms segun la velocidad angular medida:
 *      responde al instante, pero sus errores (bias) se acumulan -> deriva.
 *   2) El ACELEROMETRO mide la gravedad directamente: no deriva, pero se ensucia
 *      con aceleraciones y virajes. Por eso solo "tira" un poquito del vector
 *      en cada paso (constante de tiempo TAU) y nada si |a| se aleja de 1 g.
 *   El resultado = giroscopo en lo rapido + acelerometro en lo lento.
 *   Alabeo y cabeceo salen de g con atan2 (360 grados de alabeo, sin saltos).
 */
#include "actitud.h"

#include <math.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_check.h"
#include "sdkconfig.h"

#include "bsp_qmi8658.h"
#include "bsp_display.h"   /* BSP_DISPLAY_ROTATION */

static const char *TAG = "actitud";

/* ------------------------------------------------------------------------
 * Parametros
 * ------------------------------------------------------------------------ */
#define PERIODO_MS        5        /* 200 Hz */
#define TAU_S             2.0f     /* constante de tiempo del filtro complementario */
#define GATE_G            0.10f    /* si | |a| - g_ref | >= 0.1 g el acelerometro no corrige */
#define GREF_K            0.002f   /* aprendizaje lento de |g| en reposo (corrige error de escala) */
#define BOLA_TAU_S        0.25f    /* amortiguacion de la bola (liquido del tubo) */

/* Suavizado de salida anti-temblor (filtro "1 euro", Casiez 2012):
 * corte bajo cuando el movimiento es lento (temblor), alto cuando es rapido. */
#define SUAV_FC_MIN_HZ    2.0f
#define SUAV_BETA         0.25f    /* Hz por cada grado/s de velocidad */
#define SUAV_FC_D_HZ      2.0f

/* Aprendizaje del bias del giroscopo cuando esta quieto (no es calibracion al
 * arranque: no se pide nada al usuario ni se fija el horizonte en cero). */
#define BIAS_QUIETO_DPS   3.0f
#define BIAS_QUIETO_G     0.05f
#define BIAS_MUESTRAS     200      /* 1 s quieto antes de aprender */
#define BIAS_K            0.002f

#define LOG_DIAG_MS       2000     /* diagnostico por consola (0 = apagado) */

#if CONFIG_FREERTOS_HZ < 1000
#warning "Se recomienda CONFIG_FREERTOS_HZ=1000 para muestrear el IMU cada 5 ms exactos"
#endif

/* ------------------------------------------------------------------------
 * Ejes: chip -> pantalla -> avion
 *
 * Marco PANTALLA (con la pantalla horizontal y la imagen derecha):
 *   Xp = hacia la derecha de la pantalla
 *   Yp = hacia arriba de la pantalla
 *   Zp = saliendo de la pantalla, hacia el piloto
 *
 * IMU_EJE_P{X,Y,Z}: que eje del chip (0=X, 1=Y, 2=Z) corresponde a cada eje de
 * pantalla, e IMU_SIGNO_P{X,Y,Z} el signo. Valores para BSP_DISPLAY_ROTATION=90.
 * (El QMI8658 va del lado de atras de la placa, por eso Zp = -Zchip.)
 * Comprobacion en 10 s con el log "diag" (ver guia): placa parada frente a uno
 * -> acc_pantalla ~ (0, +1, 0); acostada boca arriba -> (0, 0, +1).
 * ------------------------------------------------------------------------ */
#define IMU_EJE_PX    0
#define IMU_SIGNO_PX  (+1)
#define IMU_EJE_PY    1
#define IMU_SIGNO_PY  (-1)
#define IMU_EJE_PZ    2
#define IMU_SIGNO_PZ  (-1)

/* Si se gira la imagen 180 grados (90 <-> 270), X e Y de pantalla se invierten */
#if BSP_DISPLAY_ROTATION == 270
#define ROT_SIGNO     (-1)
#else
#define ROT_SIGNO     (+1)
#endif

/* Chequeo en compilacion: el mapeo tiene que ser una rotacion (mano derecha) */
#define _E(i, j)  ((IMU_EJE_P##i == (j)) ? IMU_SIGNO_P##i : 0)
#define _DET (  _E(X,0) * (_E(Y,1) * _E(Z,2) - _E(Y,2) * _E(Z,1)) \
              - _E(X,1) * (_E(Y,0) * _E(Z,2) - _E(Y,2) * _E(Z,0)) \
              + _E(X,2) * (_E(Y,0) * _E(Z,1) - _E(Y,1) * _E(Z,0)) )
_Static_assert(_DET == 1, "IMU_EJE/IMU_SIGNO no forman un sistema de mano derecha: "
                          "si invertis un eje, inverti tambien otro (o cambia el orden)");

#define RAD2DEG   57.2957795f
#define DEG2RAD   0.0174532925f

/* chip -> avion. Avion: X adelante (= -Zp), Y ala derecha (= Xp), Z abajo (= -Yp) */
static inline void chip_a_avion(const float c[3], float b[3])
{
    const float px = ROT_SIGNO * IMU_SIGNO_PX * c[IMU_EJE_PX];
    const float py = ROT_SIGNO * IMU_SIGNO_PY * c[IMU_EJE_PY];
    const float pz = IMU_SIGNO_PZ * c[IMU_EJE_PZ];
    b[0] = -pz;
    b[1] = px;
    b[2] = -py;
}

static inline void chip_a_pantalla(const float c[3], float p[3])
{
    p[0] = ROT_SIGNO * IMU_SIGNO_PX * c[IMU_EJE_PX];
    p[1] = ROT_SIGNO * IMU_SIGNO_PY * c[IMU_EJE_PY];
    p[2] = IMU_SIGNO_PZ * c[IMU_EJE_PZ];
}

/* ------------------------------------------------------------------------ */

typedef struct {
    float x, dx;
    bool init;
} suav_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static actitud_t s_pub;

static inline float envolver180(float a)
{
    while (a > 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

static inline float alfa(float fc_hz, float dt)
{
    const float tau = 1.0f / (2.0f * (float)M_PI * fc_hz);
    return dt / (dt + tau);
}

static float suavizar(suav_t *f, float x, float dt, bool circular)
{
    if (!f->init) {
        f->x = x;
        f->dx = 0.0f;
        f->init = true;
        return x;
    }
    float delta = x - f->x;
    if (circular) delta = envolver180(delta);
    f->dx += alfa(SUAV_FC_D_HZ, dt) * (delta / dt - f->dx);
    const float fc = SUAV_FC_MIN_HZ + SUAV_BETA * fabsf(f->dx);
    f->x += alfa(fc, dt) * delta;
    if (circular) f->x = envolver180(f->x);
    return f->x;
}

static inline void normalizar(float v[3])
{
    const float n = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (n > 1e-6f) {
        v[0] /= n;
        v[1] /= n;
        v[2] /= n;
    }
}

/* Estado del filtro */
static struct {
    float g[3];          /* direccion de "abajo" en ejes del avion */
    float bias[3];       /* bias del giroscopo [dps], ejes del avion */
    float bola;
    float g_ref;         /* |a| medido en reposo (idealmente 1 g) */
    int quieto;
    bool primera;
    uint32_t n;
    suav_t s_al, s_ca;
} s_f = { .g = {0, 0, 1}, .g_ref = 1.0f, .primera = true };

void actitud_reiniciar(void)
{
    memset(&s_f, 0, sizeof(s_f));
    s_f.g[2] = 1.0f;
    s_f.g_ref = 1.0f;
    s_f.primera = true;
}

/* Procesa UNA muestra del IMU (ejes del chip) con su dt en segundos.
 * La llama la tarea de 200 Hz; el simulador web llama a esta misma funcion. */
void actitud_procesar_muestra(const bsp_qmi8658_muestra_t *m, float dt)
{
    float *g = s_f.g, *bias = s_f.bias;

    float a[3], w_dps[3];
    chip_a_avion(m->acc_g, a);
    chip_a_avion(m->gyr_dps, w_dps);

    /* gravedad medida por el acelerometro: el sensor mide la reaccion
     * (apunta "arriba"), asi que "abajo" es -a */
    float g_acc[3] = { -a[0], -a[1], -a[2] };
    const float a_norm = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);

    if (s_f.primera) {
        /* referencia absoluta desde la primera muestra (sin poner a cero) */
        memcpy(g, g_acc, sizeof(s_f.g));
        normalizar(g);
        s_f.g_ref = a_norm;
        s_f.primera = false;
    }

    /* --- aprendizaje lento del bias del giroscopo (solo quieto) --- */
    const float wx = w_dps[0] - bias[0], wy = w_dps[1] - bias[1], wz = w_dps[2] - bias[2];
    const float w_norm = sqrtf(wx * wx + wy * wy + wz * wz);
    if (w_norm < BIAS_QUIETO_DPS && fabsf(a_norm - s_f.g_ref) < BIAS_QUIETO_G) {
        s_f.g_ref += GREF_K * (a_norm - s_f.g_ref);
        if (s_f.quieto < BIAS_MUESTRAS) {
            s_f.quieto++;
        } else {
            for (int i = 0; i < 3; i++) bias[i] += BIAS_K * (w_dps[i] - bias[i]);
        }
    } else {
        s_f.quieto = 0;
    }

    /* --- 1) PREDICCION con el giroscopo: dg/dt = -w x g --- */
    const float w[3] = { wx * DEG2RAD, wy * DEG2RAD, wz * DEG2RAD };
    const float wxg[3] = {
        w[1] * g[2] - w[2] * g[1],
        w[2] * g[0] - w[0] * g[2],
        w[0] * g[1] - w[1] * g[0],
    };
    for (int i = 0; i < 3; i++) g[i] -= wxg[i] * dt;
    normalizar(g);

    /* --- 2) CORRECCION con el acelerometro (mezcla complementaria) ---
     * En un viraje coordinado o una aceleracion |a| se aleja de g_ref
     * (30 grados de alabeo -> 1.155 g): ahi se confia solo en el giroscopo. */
    if (a_norm > 0.3f) {
        float confianza = 1.0f - fabsf(a_norm - s_f.g_ref) / GATE_G;
        if (confianza < 0.0f) confianza = 0.0f;
        const float k = (dt / (TAU_S + dt)) * confianza;
        for (int i = 0; i < 3; i++) g[i] += k * (g_acc[i] / a_norm - g[i]);
        normalizar(g);
    }

    /* --- angulos --- */
    const float alabeo = atan2f(g[1], g[2]) * RAD2DEG;
    const float cabeceo = atan2f(-g[0], sqrtf(g[1] * g[1] + g[2] * g[2])) * RAD2DEG;

    /* bola: angulo de la fuerza especifica en el plano lateral, amortiguado */
    const float beta = atan2f(g_acc[1], g_acc[2]) * RAD2DEG;
    s_f.bola += (dt / (BOLA_TAU_S + dt)) * (beta - s_f.bola);

    /* --- suavizado anti-temblor --- */
    const float al_s = suavizar(&s_f.s_al, alabeo, dt, true);
    const float ca_s = suavizar(&s_f.s_ca, cabeceo, dt, false);

    s_f.n++;
    taskENTER_CRITICAL(&s_mux);
    s_pub.alabeo = al_s;
    s_pub.cabeceo = ca_s;
    s_pub.bola = s_f.bola;
    s_pub.muestras = s_f.n;
    s_pub.valido = true;
    taskEXIT_CRITICAL(&s_mux);
}

#ifndef ACTITUD_SIN_TAREA
static void tarea_actitud(void *arg)
{
    (void)arg;
    uint32_t errores = 0;
    int64_t t_prev = esp_timer_get_time();
    int64_t t_log = t_prev;
    TickType_t despertar = xTaskGetTickCount();
    const TickType_t periodo = pdMS_TO_TICKS(PERIODO_MS) ? pdMS_TO_TICKS(PERIODO_MS) : 1;

    for (;;) {
        vTaskDelayUntil(&despertar, periodo);

        bsp_qmi8658_muestra_t m;
        if (bsp_qmi8658_leer(&m) != ESP_OK) {
            if (++errores % 200 == 1) {
                ESP_LOGW(TAG, "error leyendo el IMU (%lu)", (unsigned long)errores);
            }
            continue;
        }

        const int64_t t = esp_timer_get_time();
        float dt = (float)(t - t_prev) * 1e-6f;
        t_prev = t;
        if (dt < 0.001f) dt = 0.001f;
        if (dt > 0.05f) dt = 0.05f;

        actitud_procesar_muestra(&m, dt);

#if LOG_DIAG_MS > 0
        if (t - t_log > (int64_t)LOG_DIAG_MS * 1000) {
            t_log = t;
            float p[3];
            chip_a_pantalla(m.acc_g, p);
            ESP_LOGI(TAG, "diag acc_pantalla=(%+.2f %+.2f %+.2f) alabeo=%+6.1f cabeceo=%+5.1f "
                     "bola=%+5.1f |g|=%.3f bias=(%+.2f %+.2f %+.2f)dps",
                     p[0], p[1], p[2], s_pub.alabeo, s_pub.cabeceo, s_f.bola, s_f.g_ref,
                     s_f.bias[0], s_f.bias[1], s_f.bias[2]);
        }
#endif
    }
}

esp_err_t actitud_iniciar(i2c_master_bus_handle_t bus)
{
    ESP_RETURN_ON_ERROR(bsp_qmi8658_init(bus), TAG, "QMI8658 no inicializado");
    BaseType_t ok = xTaskCreatePinnedToCore(tarea_actitud, "actitud", 4096, NULL, 5, NULL, 0);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

#endif /* ACTITUD_SIN_TAREA */

void actitud_obtener(actitud_t *out)
{
    taskENTER_CRITICAL(&s_mux);
    *out = s_pub;
    taskEXIT_CRITICAL(&s_mux);
}
