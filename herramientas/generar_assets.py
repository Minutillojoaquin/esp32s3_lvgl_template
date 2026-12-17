#!/usr/bin/env python3
"""
Genera los assets del horizonte artificial.

Salidas:
  squareline/assets/horizonte.png   200x200  vista previa (nivelado) para ImgHorizonte
  squareline/assets/avion.png       152x16   avion de referencia amarillo (ImgAvion)
  squareline/assets/bisel_ai.png    240x240  caja + bisel + escala de alabeo + tubo del inclinometro (ImgBiselAI)
  squareline/assets/bola.png        12x12    bola del inclinometro (ImgBola)
  components/lvgl_ui/horizonte/horizonte_texturas.c/.h
      mascaras alfa (A8) de la escala de cabeceo y del indice de alabeo que el
      render dibuja rotadas cuadro a cuadro. Son solo alfa (blanco), asi que no
      dependen del orden de bytes (LV_COLOR_16_SWAP).

Uso (desde la raiz del proyecto):
  pip install cairocffi numpy pillow
  python3 herramientas/generar_assets.py
"""
import math
import os
import sys

import cairocffi as cairo
import numpy as np
from PIL import Image

RAIZ = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DIR_PNG = os.path.join(RAIZ, "squareline", "assets")
DIR_TEX = os.path.join(RAIZ, "components", "lvgl_ui", "horizonte")

# ---------------------------------------------------------------------------
# Geometria (unica fuente de verdad: se copia a horizonte_texturas.h)
# ---------------------------------------------------------------------------
PANEL = 240            # PanelActitud 240x240 centrado en la pantalla 320x240
HZ_IMG = 200           # ImgHorizonte 200x200 centrada en el panel
HZ_RADIO = 98          # radio que se dibuja cada cuadro (el bisel tapa desde 96)
BISEL_RINT = 96        # radio interno del bisel (abertura)
BISEL_REXT = 118       # radio externo del bisel
PX_POR_GRADO = 2.2     # escala de cabeceo: 10 grados = 22 px -> horizonte visible hasta +-43.6 grados
CABECEO_MAX = 90       # la escala llega a +-90 grados

TUBO_RADIO = 107       # radio del arco del inclinometro (centro de la bola)
TUBO_SEMI_ARCO = 22    # el tubo cubre 180 +- 22 grados
BOLA_D = 12
BOLA_MAX_GRADOS = 17   # desplazamiento maximo de la bola sobre el arco

CIELO = (0x5F, 0xA0, 0xFA)
TIERRA = (0x82, 0x62, 0x3C)
AMARILLO = (0xFF, 0xD0, 0x1E)
FUENTE = "DejaVu Sans"

# Escala de cabeceo (textura en el marco del horizonte)
LAD_W = 100                                  # u en [-50, 50)
LAD_MARGEN = 12
LAD_H = int(math.ceil(2 * (CABECEO_MAX * PX_POR_GRADO + LAD_MARGEN)))
LAD_H += LAD_H % 2
LAD_T0 = LAD_H // 2                          # fila del horizonte (0 grados)
LAD_U0 = LAD_W // 2                          # columna del centro

# Indice de alabeo (triangulo que gira con el horizonte, punta en r = 96)
PUN_W, PUN_H = 15, 13
PUN_U0 = 7.5                                 # columna del centro
PUN_V_TOP = -BISEL_RINT                      # v de la fila 0 (arriba)


def rgb(c, a=1.0):
    return (c[0] / 255.0, c[1] / 255.0, c[2] / 255.0, a)


def superficie(w, h):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    return s, cairo.Context(s)


def a_rgba(s):
    """Superficie cairo (ARGB premultiplicado) -> array RGBA no premultiplicado."""
    w, h = s.get_width(), s.get_height()
    buf = np.frombuffer(s.get_data(), dtype=np.uint8).reshape(h, s.get_stride() // 4, 4)[:, :w, :]
    b, g, r, a = [buf[..., i].astype(np.float32) for i in range(4)]
    out = np.zeros((h, w, 4), np.uint8)
    nz = a > 0
    for i, ch in enumerate((r, g, b)):
        c = np.zeros_like(ch)
        c[nz] = np.clip(ch[nz] * 255.0 / a[nz] + 0.5, 0, 255)
        out[..., i] = c
    out[..., 3] = a
    return out


def guardar_png(arr, nombre):
    os.makedirs(DIR_PNG, exist_ok=True)
    modo = "RGBA" if arr.shape[2] == 4 else "RGB"
    Image.fromarray(arr, modo).save(os.path.join(DIR_PNG, nombre))
    print("  PNG", nombre, arr.shape[1], "x", arr.shape[0])


# ---------------------------------------------------------------------------
# Texturas del horizonte (mascaras alfa)
# ---------------------------------------------------------------------------
def textura_escala():
    s, c = superficie(LAD_W, LAD_H)
    c.set_source_rgba(1, 1, 1, 1)
    c.select_font_face(FUENTE, cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
    c.set_font_size(10.5)
    c.set_line_cap(cairo.LINE_CAP_BUTT)
    for g in range(-CABECEO_MAX, CABECEO_MAX + 1, 5):
        if g == 0:
            continue                       # la linea del horizonte la dibuja el render
        y = LAD_T0 - g * PX_POR_GRADO      # cabeceo positivo hacia arriba
        if g % 10 == 0:
            semi, grosor = 20, 1.6
        else:
            semi, grosor = 9, 1.3
        c.set_line_width(grosor)
        c.move_to(LAD_U0 - semi, y)
        c.line_to(LAD_U0 + semi, y)
        c.stroke()
        if g % 10 == 0:
            txt = str(abs(g))
            xb, yb, tw, th, _, _ = c.text_extents(txt)
            for lado in (-1, 1):
                cx = LAD_U0 + lado * (semi + 4 + tw / 2 + 1)
                c.move_to(round(cx - tw / 2 - xb), round(y - th / 2 - yb))
                c.show_text(txt)
    return a_rgba(s)[..., 3]


def textura_puntero():
    s, c = superficie(PUN_W, PUN_H)
    c.set_source_rgba(1, 1, 1, 1)
    # punta arriba (fila 0 = v -96), base abajo
    c.move_to(PUN_U0, 0.6)
    c.line_to(PUN_U0 + 6.2, PUN_H - 0.6)
    c.line_to(PUN_U0 - 6.2, PUN_H - 0.6)
    c.close_path()
    c.fill()
    return a_rgba(s)[..., 3]


def escribir_texturas(lad, pun):
    os.makedirs(DIR_TEX, exist_ok=True)
    h = os.path.join(DIR_TEX, "horizonte_texturas.h")
    with open(h, "w") as f:
        f.write("/* Generado por herramientas/generar_assets.py - no editar a mano */\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        defs = [
            ("HZ_IMG", HZ_IMG), ("HZ_RADIO", HZ_RADIO), ("HZ_BISEL_RINT", BISEL_RINT),
            ("HZ_PX_POR_GRADO_X1000", int(round(PX_POR_GRADO * 1000))),
            ("HZ_CABECEO_MAX", CABECEO_MAX),
            ("HZ_LAD_W", LAD_W), ("HZ_LAD_H", LAD_H), ("HZ_LAD_T0", LAD_T0), ("HZ_LAD_U0", LAD_U0),
            ("HZ_PUN_W", PUN_W), ("HZ_PUN_H", PUN_H), ("HZ_PUN_U0_X2", int(PUN_U0 * 2)),
            ("HZ_PUN_V_TOP", PUN_V_TOP),
            ("HZ_TUBO_RADIO", TUBO_RADIO), ("HZ_BOLA_D", BOLA_D), ("HZ_BOLA_MAX_GRADOS", BOLA_MAX_GRADOS),
        ]
        for k, v in defs:
            f.write(f"#define {k:<26} {v}\n")
        f.write("#define HZ_COLOR_CIELO             0x%02X%02X%02X\n" % CIELO)
        f.write("#define HZ_COLOR_TIERRA            0x%02X%02X%02X\n" % TIERRA)
        f.write("\nextern const uint8_t hz_tex_escala[HZ_LAD_H * HZ_LAD_W];\n")
        f.write("extern const uint8_t hz_tex_puntero[HZ_PUN_H * HZ_PUN_W];\n")
    cpath = os.path.join(DIR_TEX, "horizonte_texturas.c")
    with open(cpath, "w") as f:
        f.write("/* Generado por herramientas/generar_assets.py - no editar a mano */\n")
        f.write('#include "horizonte_texturas.h"\n\n')
        for nombre, arr in (("hz_tex_escala", lad), ("hz_tex_puntero", pun)):
            f.write(f"const uint8_t {nombre}[{arr.shape[0] * arr.shape[1]}] = {{\n")
            flat = arr.flatten()
            for i in range(0, len(flat), 24):
                f.write("    " + ",".join(str(int(x)) for x in flat[i:i + 24]) + ",\n")
            f.write("};\n\n")
    print("  C  ", os.path.relpath(cpath, RAIZ), f"(escala {LAD_W}x{LAD_H}, puntero {PUN_W}x{PUN_H})")


def muestrear(tex, tx, ty):
    """Bilineal, igual que el render en C (tx, ty en pixeles de textura)."""
    h, w = tex.shape
    x0 = np.floor(tx - 0.5).astype(int)
    y0 = np.floor(ty - 0.5).astype(int)
    fx = (tx - 0.5) - x0
    fy = (ty - 0.5) - y0
    ok = (x0 >= 0) & (y0 >= 0) & (x0 < w - 1) & (y0 < h - 1)
    x0c, y0c = np.clip(x0, 0, w - 2), np.clip(y0, 0, h - 2)
    t = tex.astype(np.float32)
    a = (t[y0c, x0c] * (1 - fx) + t[y0c, x0c + 1] * fx) * (1 - fy) + \
        (t[y0c + 1, x0c] * (1 - fx) + t[y0c + 1, x0c + 1] * fx) * fy
    return np.where(ok, a, 0.0)


def vista_previa(lad, pun, alabeo=0.0, cabeceo=0.0):
    """Misma matematica que horizonte_render() en C, para la imagen de SquareLine."""
    n = HZ_IMG
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    dx = xx + 0.5 - n / 2
    dy = yy + 0.5 - n / 2
    s, c = math.sin(math.radians(alabeo)), math.cos(math.radians(alabeo))
    u = dx * c - dy * s
    v = dx * s + dy * c
    d = v - cabeceo * PX_POR_GRADO
    img = np.where(d[..., None] < 0, np.array(CIELO, np.float32), np.array(TIERRA, np.float32))
    a_lin = np.clip(1.25 - np.abs(d), 0, 1)
    a_esc = muestrear(lad, u + LAD_U0, d + LAD_T0) / 255.0
    a_pun = muestrear(pun, u + PUN_U0, v - PUN_V_TOP) / 255.0
    a = np.maximum(np.maximum(a_lin, a_esc), a_pun)[..., None]
    img = img * (1 - a) + 255.0 * a
    dentro = (dx * dx + dy * dy) <= HZ_RADIO * HZ_RADIO
    img = np.where(dentro[..., None], img, 0.0)
    return np.clip(img + 0.5, 0, 255).astype(np.uint8)


# ---------------------------------------------------------------------------
# Imagenes estaticas
# ---------------------------------------------------------------------------
def png_avion():
    w, h = 152, 16
    s, c = superficie(w, h)
    cy = h / 2
    c.set_line_join(cairo.LINE_JOIN_MITER)

    def forma():
        # ala izquierda con pestania hacia abajo
        c.move_to(1.5, cy - 2.2)
        c.line_to(54, cy - 2.2)
        c.line_to(54, cy + 6.5)
        c.line_to(49.6, cy + 6.5)
        c.line_to(49.6, cy + 2.2)
        c.line_to(1.5, cy + 2.2)
        c.close_path()
        # ala derecha (espejo)
        c.move_to(w - 1.5, cy - 2.2)
        c.line_to(w - 54, cy - 2.2)
        c.line_to(w - 54, cy + 6.5)
        c.line_to(w - 49.6, cy + 6.5)
        c.line_to(w - 49.6, cy + 2.2)
        c.line_to(w - 1.5, cy + 2.2)
        c.close_path()
        # punto central
        c.rectangle(w / 2 - 3, cy - 3, 6, 6)

    forma()
    c.set_source_rgba(0, 0, 0, 1)
    c.set_line_width(2.2)
    c.stroke_preserve()
    c.set_source_rgba(*rgb(AMARILLO))
    c.fill()
    return a_rgba(s)


def png_bisel():
    n = PANEL
    s, c = superficie(n, n)
    ctr = n / 2

    # caja cuadrada con esquinas redondeadas
    r = 22
    c.new_sub_path()
    c.arc(n - r, r, r, -math.pi / 2, 0)
    c.arc(n - r, n - r, r, 0, math.pi / 2)
    c.arc(r, n - r, r, math.pi / 2, math.pi)
    c.arc(r, r, r, math.pi, 3 * math.pi / 2)
    c.close_path()
    g = cairo.LinearGradient(0, 0, 0, n)
    g.add_color_stop_rgb(0, 0.20, 0.20, 0.21)
    g.add_color_stop_rgb(1, 0.11, 0.11, 0.12)
    c.set_source(g)
    c.fill()

    # tornillos
    for (x, y) in ((18, 18), (n - 18, 18), (18, n - 18), (n - 18, n - 18)):
        rg = cairo.RadialGradient(x - 2, y - 2, 1, x, y, 7.5)
        rg.add_color_stop_rgb(0, 0.62, 0.60, 0.55)
        rg.add_color_stop_rgb(1, 0.25, 0.24, 0.22)
        c.arc(x, y, 7, 0, 2 * math.pi)
        c.set_source(rg)
        c.fill()
        c.set_source_rgba(0.08, 0.08, 0.08, 1)
        c.set_line_width(1.6)
        c.move_to(x - 4.2, y + 4.2)
        c.line_to(x + 4.2, y - 4.2)
        c.stroke()

    # anillo del bisel
    c.arc(ctr, ctr, BISEL_REXT, 0, 2 * math.pi)
    c.set_source_rgba(0.06, 0.06, 0.065, 1)
    c.fill()
    c.arc(ctr, ctr, BISEL_REXT - 0.5, 0, 2 * math.pi)
    c.set_source_rgba(0.32, 0.32, 0.34, 1)
    c.set_line_width(1.2)
    c.stroke()

    # escala de alabeo fija (0 arriba, positivo en sentido horario)
    def radial(grados, r1, r2, ancho):
        a = math.radians(grados - 90)
        c.move_to(ctr + r1 * math.cos(a), ctr + r1 * math.sin(a))
        c.line_to(ctr + r2 * math.cos(a), ctr + r2 * math.sin(a))
        c.set_line_width(ancho)
        c.stroke()

    c.set_source_rgba(1, 1, 1, 1)
    c.set_line_cap(cairo.LINE_CAP_BUTT)
    for lado in (-1, 1):
        for g_, r2, w_ in ((10, 104, 2.0), (20, 104, 2.0), (30, 112, 2.6), (60, 112, 2.6), (90, 108, 2.2)):
            radial(lado * g_, BISEL_RINT + 0.5, r2, w_)
        # 45 grados: triangulito
        a = math.radians(lado * 45 - 90)
        p = lambda rr, da: (ctr + rr * math.cos(a + da), ctr + rr * math.sin(a + da))
        c.move_to(*p(BISEL_RINT + 1, 0))
        c.line_to(*p(BISEL_RINT + 8, 0.035))
        c.line_to(*p(BISEL_RINT + 8, -0.035))
        c.close_path()
        c.fill()
    # indice fijo de 0 grados (triangulo con la punta hacia el centro)
    c.move_to(ctr, ctr - BISEL_RINT - 0.5)
    c.line_to(ctr + 6.5, ctr - BISEL_RINT - 12)
    c.line_to(ctr - 6.5, ctr - BISEL_RINT - 12)
    c.close_path()
    c.fill()

    # tubo del inclinometro (arco abajo, curvado hacia arriba en los extremos)
    a0 = math.radians(90 - TUBO_SEMI_ARCO)
    a1 = math.radians(90 + TUBO_SEMI_ARCO)
    c.set_line_cap(cairo.LINE_CAP_ROUND)
    c.arc(ctr, ctr, TUBO_RADIO, a0, a1)
    c.set_source_rgba(0.0, 0.0, 0.0, 1)
    c.set_line_width(BOLA_D + 5)
    c.stroke()
    c.arc(ctr, ctr, TUBO_RADIO, a0, a1)
    c.set_source_rgba(0.80, 0.80, 0.78, 1)
    c.set_line_width(BOLA_D + 2)
    c.stroke()
    c.arc(ctr, ctr, TUBO_RADIO - 3, a0 + 0.05, a1 - 0.05)
    c.set_source_rgba(1, 1, 1, 0.45)
    c.set_line_width(1.5)
    c.stroke()
    # hilos de referencia (separados un diametro de bola)
    c.set_line_cap(cairo.LINE_CAP_BUTT)
    c.set_source_rgba(0.05, 0.05, 0.05, 1)
    da = math.degrees((BOLA_D / 2 + 1.2) / TUBO_RADIO)
    for lado in (-1, 1):
        radial(180 + lado * da, TUBO_RADIO - 8, TUBO_RADIO + 8, 1.4)

    # sombra interna de la abertura y abertura transparente
    c.arc(ctr, ctr, BISEL_RINT + 1, 0, 2 * math.pi)
    c.set_source_rgba(0, 0, 0, 0.9)
    c.set_line_width(2.5)
    c.stroke()
    c.set_operator(cairo.OPERATOR_CLEAR)
    c.arc(ctr, ctr, BISEL_RINT, 0, 2 * math.pi)
    c.fill()
    c.set_operator(cairo.OPERATOR_OVER)
    return a_rgba(s)


def png_bola():
    d = BOLA_D
    s, c = superficie(d, d)
    r = d / 2
    g = cairo.RadialGradient(r - 1.8, r - 1.8, 0.4, r, r, r)
    g.add_color_stop_rgb(0, 0.55, 0.55, 0.58)
    g.add_color_stop_rgb(0.45, 0.10, 0.10, 0.11)
    g.add_color_stop_rgb(1, 0.0, 0.0, 0.0)
    c.arc(r, r, r - 0.3, 0, 2 * math.pi)
    c.set_source(g)
    c.fill()
    return a_rgba(s)


def main():
    print("Generando assets en", RAIZ)
    lad = textura_escala()
    pun = textura_puntero()
    escribir_texturas(lad, pun)
    guardar_png(vista_previa(lad, pun), "horizonte.png")
    guardar_png(png_avion(), "avion.png")
    guardar_png(png_bisel(), "bisel_ai.png")
    guardar_png(png_bola(), "bola.png")
    if "--muestras" in sys.argv:          # vistas para revisar el aspecto
        for al, ca in ((25, 10), (-60, -15), (170, 30)):
            guardar_png(vista_previa(lad, pun, al, ca), f"_muestra_{al}_{ca}.png")


if __name__ == "__main__":
    main()
