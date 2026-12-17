#ifndef __ACTITUD_H__
#define __ACTITUD_H__

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"
#include "bsp_qmi8658.h"

/*
 * Estimacion de actitud (alabeo y cabeceo) con el QMI8658.
 *
 *   alabeo  [-180, 180] grados, positivo = ala derecha abajo (giro de 360 completo)
 *   cabeceo [ -90,  90] grados, positivo = nariz arriba
 *   bola    angulo de la fuerza lateral [grados], positivo = bola a la derecha
 *
 * Referencia absoluta: la gravedad. No hay "puesta a cero" al arrancar; el
 * instrumento muestra la actitud real desde la primera muestra.
 */
typedef struct {
    float alabeo;
    float cabeceo;
    float bola;
    uint32_t muestras;     /* contador de muestras procesadas (para saber si hay datos nuevos) */
    bool valido;           /* false hasta la primera lectura correcta */
} actitud_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Inicializa el QMI8658 y lanza la tarea de 200 Hz (nucleo 0). */
esp_err_t actitud_iniciar(i2c_master_bus_handle_t bus);

/* Copia la ultima actitud (seguro desde cualquier tarea). */
void actitud_obtener(actitud_t *out);

/* Uso interno y simulador: procesa una muestra del IMU (ejes del chip). */
void actitud_procesar_muestra(const bsp_qmi8658_muestra_t *m, float dt);
void actitud_reiniciar(void);

#ifdef __cplusplus
}
#endif

#endif
