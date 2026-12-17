#ifndef __HORIZONTE_H__
#define __HORIZONTE_H__

#include "lvgl.h"

/*
 * Horizonte artificial.
 *
 * ImgHorizonte (200x200) es una imagen de SquareLine cuyo contenido se
 * reemplaza por un buffer RGB565 propio que se redibuja en cada cuadro:
 * cielo, tierra, linea de horizonte, escala de cabeceo e indice de alabeo,
 * todo rotado por software con aritmetica de punto fijo (sin rotar un PNG).
 *
 * Todas las funciones se llaman desde el contexto de LVGL (con el lock tomado),
 * por ejemplo desde los callbacks prepare()/step() de la pantalla.
 */

#ifdef __cplusplus
extern "C" {
#endif

/* Reserva el buffer y lo engancha a img_horizonte. img_bola puede ser NULL. */
void horizonte_iniciar(lv_obj_t *img_horizonte, lv_obj_t *img_bola);

/* Redibuja si cambio la actitud. Angulos en grados (ver actitud.h). */
void horizonte_actualizar(float alabeo, float cabeceo, float bola);

/* Fuerza el proximo redibujado (al volver a la pantalla). */
void horizonte_forzar_redibujo(void);

#ifdef __cplusplus
}
#endif

#endif
