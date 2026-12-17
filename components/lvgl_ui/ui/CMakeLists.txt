SET(SOURCES screens/ui_ScreBienvenida.c
    screens/ui_ScreHorizonte.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    images/ui_img_horizonte_png.c
    images/ui_img_avion_png.c
    images/ui_img_bisel_ai_png.c
    images/ui_img_bola_png.c)

add_library(ui ${SOURCES})
