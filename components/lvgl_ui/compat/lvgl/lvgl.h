/* Puente para la UI exportada por SquareLine (plantilla "Eclipse with SDL"):
 * ui.h hace #include "lvgl/lvgl.h", pero en ESP-IDF el componente LVGL se
 * llama lvgl__lvgl. Este archivo redirige al lvgl.h real. Esta fuera de ui/
 * para que no se borre al volver a exportar desde SquareLine. */
#pragma once
#include <lvgl.h>
