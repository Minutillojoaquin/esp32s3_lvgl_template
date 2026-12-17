# Horizonte artificial: guía paso a paso

Placa: Waveshare ESP32-S3-Touch-LCD-2 · ESP-IDF 5.2 · LVGL 8.4 · SquareLine Studio 1.6.3

![Capturas del simulador](img/capturas_simulador.png)

*Capturas tomadas con el mismo `horizonte.c` y la misma UI, compilados con LVGL 8.4 en la PC y `LV_COLOR_16_SWAP=1`: bienvenida, nivelado, alabeo 25° con cabeceo +10°, alabeo −45° con cabeceo −20°, vuelo invertido y cabeceo +60°.*

---

## 0. Qué archivos cambian en el template

| Ruta | Estado |
|---|---|
| `components/esp_bsp/bsp_i2c.h` | modificado (I2C en SDA 48 / SCL 47) |
| `components/esp_bsp/bsp_display.h/.c` | modificado (ST7789 240×320, SPI 39/38, DC 42, CS 45, BL 1) |
| `components/esp_bsp/bsp_touch.h/.c` | modificado (CST816S; si no responde, no reinicia) |
| `components/esp_bsp/bsp_lvgl.c` | modificado (horizontal sin gap, LVGL en el núcleo 1) |
| `components/esp_bsp/bsp_qmi8658.h/.c` | **nuevo**: driver del IMU |
| `components/esp_bsp/CMakeLists.txt` | modificado |
| `components/sensor_actitud/` | **nuevo**: `actitud.c/.h` + `CMakeLists.txt` (filtro complementario) |
| `components/lvgl_ui/horizonte/` | **nuevo**: `horizonte.c/.h`, `horizonte_texturas.c/.h` |
| `components/lvgl_ui/screens/scr_bienvenida.c/.h`, `scr_horizonte.c/.h` | **nuevos** |
| `components/lvgl_ui/screens/screens.c/.h`, `screens_timeout.c` | modificados (registro de pantallas) |
| `components/lvgl_ui/CMakeLists.txt` | modificado |
| `components/lvgl_ui/ui/` | export de SquareLine (se incluye uno de referencia) |
| `main/main.c`, `main/CMakeLists.txt`, `main/idf_component.yml` | modificados |
| `sdkconfig`, `sdkconfig.defaults`, `partitions.csv` | sdkconfig modificado, defaults nuevo |
| `.github/workflows/compilar.yml` | **nuevo** |
| `herramientas/generar_assets.py`, `herramientas/generar_ui_referencia.py` | **nuevos** |
| `squareline/assets/*.png` | **nuevos** |
| `components/esp_lcd_jd9853/`, `components/esp_lcd_touch_axs5106/`, `screens/scr_main.*` | **borrados** (eran de la placa de 1,47") |

Cambios en `sdkconfig`: flash de 16 MB con `partitions.csv` (app de 6 MB), CPU a 240 MHz, `-O2` (*Optimize for performance*), FreeRTOS a 1000 Hz y refresco de LVGL cada 15 ms. `LV_COLOR_16_SWAP` sigue activado.

## 1. Assets (solo si querés cambiar el diseño)

Los PNG ya están generados en `squareline/assets/`. Para regenerarlos:

```bash
pip install cairocffi numpy pillow
python3 herramientas/generar_assets.py          # PNG + horizonte_texturas.c/.h
python3 herramientas/generar_ui_referencia.py   # (opcional) ui/ de referencia
```

Los colores, la escala (2,2 px por grado) y los radios están arriba del todo en `generar_assets.py`. El script también escribe esos valores en `horizonte_texturas.h`, así que el código en C siempre coincide con las imágenes.

## 2. SquareLine Studio

**Project Settings** (o al crear el proyecto):

- Resolución **320 × 240**, profundidad de color **16 bit**, casilla **16 bit swap: ACTIVADA**, LVGL **8.3.x**, tema **Dark**.
- *UI Files Export Path*: `<repo>/components/lvgl_ui/ui`

El swap es lo que hace que SquareLine convierta los PNG con los bytes en el orden de `LV_COLOR_16_SWAP=1`. El `ui.c` exportado trae un `#error` si no coinciden.

**Assets:** arrastrá los 4 PNG de `squareline/assets/` al panel *Assets*.

**Pantalla `ScreBienvenida`** (tiene que ser la primera de la lista). Fondo `#000000`, opacidad 255.

| Objeto | Tipo | Align | X | Y | Texto / estilo |
|---|---|---|---|---|---|
| `LblTitulo` | Label | CENTER | 0 | −30 | "HORIZONTE ARTIFICIAL", Montserrat 20, `#FFD01E` |
| `LblSubtitulo` | Label | CENTER | 0 | 2 | "Indicador de actitud", Montserrat 14, blanco |
| `LblCreditos` | Label | CENTER | 0 | 70 | 2 líneas, Montserrat 14, `#9A9A9A`, texto centrado |

**Pantalla `ScreHorizonte`.** Fondo `#000000`, opacidad 255. Jerarquía en este orden (el último queda arriba de todo):

| Objeto | Padre | Tipo / asset | Align | X | Y | Tamaño | Esquina sup. izq. en pantalla |
|---|---|---|---|---|---|---|---|
| `PanelActitud` | ScreHorizonte | Panel | CENTER | 0 | 0 | 240 × 240 | (40, 0) |
| `ImgHorizonte` | PanelActitud | `horizonte.png` | CENTER | 0 | 0 | 200 × 200 | (60, 20) |
| `ImgAvion` | PanelActitud | `avion.png` | CENTER | 0 | 0 | 152 × 16 | (84, 112) |
| `ImgBiselAI` | PanelActitud | `bisel_ai.png` | CENTER | 0 | 0 | 240 × 240 | (40, 0) |
| `ImgBola` | PanelActitud | `bola.png` | CENTER | 0 | **107** | 12 × 12 | (154, 221) |

Configuración de `PanelActitud`: quitar el flag *Scrollable*, Bg opa **0**, Border width **0**, Radius **0** y Padding 0 en los cuatro lados.

> No agregues eventos de cambio de pantalla. El paso de ScreBienvenida a ScreHorizonte a los 3 s lo hace `scr_bienvenida.c`, y así sigue funcionando después de cada exportación. Los nombres tienen que ser exactamente estos, porque el código usa `ui_ImgHorizonte` y `ui_ImgBola`.

**Export → Export UI Files.** Esto reemplaza `components/lvgl_ui/ui/`.

## 3. Compilar con GitHub Actions

1. `git add -A && git commit -m "Horizonte artificial" && git push`
2. En GitHub, abrí la pestaña **Actions** → *Compilar firmware*. Corre solo en cada push; también podés lanzarlo con **Run workflow**.
3. Cuando termine en verde, bajá el artefacto **horizonte-esp32s3** desde el final de la página y descomprimí el zip.
4. El archivo que se flashea es **`horizonte_0x0.bin`**: bootloader, tabla de particiones y app unidos, para escribir en 0x0.

## 4. Flashear desde Chrome

1. Abrí <https://espressif.github.io/esptool-js/> y conectá la placa por USB-C.
2. Tocá **Connect** y elegí el puerto *USB JTAG/serial debug unit*. Si no aparece, mantené **BOOT**, apretá **RST**, soltá BOOT y volvé a intentar.
3. Flash Address **0x0**, archivo `horizonte_0x0.bin` → **Program**.
4. Apretá **RST**. En la pestaña **Console** del mismo sitio se ven los logs.

## 5. Verificación en la placa (5 minutos)

**a) Orientación de la imagen.** Si el texto de la bienvenida sale dado vuelta, cambiá `BSP_DISPLAY_ROTATION` de 90 a 270 en `bsp_display.h`. Los ejes del IMU siguen a ese valor solos.

**b) Ejes del IMU.** Cada 2 s el log muestra una línea así:
`actitud: diag acc_pantalla=(+0.01 +1.00 -0.02) alabeo= +0.3 cabeceo= -0.5 ...`

| Posición de la placa | `acc_pantalla` esperado |
|---|---|
| Parada, pantalla hacia vos (montada en el panel) | ≈ (0, **+1**, 0) |
| Acostada, pantalla hacia arriba | ≈ (0, 0, **+1**) |
| Apoyada sobre su borde izquierdo (el derecho arriba) | ≈ (**+1**, 0, 0) |

Si algún eje sale con otro signo o en otro lugar, corregí `IMU_EJE_P*` / `IMU_SIGNO_P*` en `components/sensor_actitud/actitud.c`. Siempre hay que cambiar **dos** signos, o intercambiar dos ejes. Si queda mal, el compilador avisa con un `_Static_assert`.

**c) Sentido del movimiento**, con la placa parada frente a vos:

- **Alabeo a la derecha:** girá la placa en sentido horario. El horizonte tiene que girar al revés (sube del lado derecho), `alabeo` positivo y la bola hacia la derecha.
- **Nariz arriba:** inclinás la parte de arriba de la placa hacia vos. El horizonte baja y `cabeceo` es positivo.

**d) Rendimiento.** También cada 2 s:
`horizonte: pantalla 45.0 fps (refresco medio 9 ms) | horizonte 50.0 cuadros/s, render 2900 us`
El valor de "pantalla ... fps" tiene que ser ≥ 25 mientras movés la placa. Si ves rayas o ruido en la imagen, bajá `BSP_LCD_PIXEL_CLOCK_HZ` a 40 MHz.

## Rangos finales

- **Alabeo:** 360° continuos, incluido el vuelo invertido.
- **Cabeceo:** se mide de −90° a +90°. La escala está marcada hasta 90°. La línea del horizonte queda a la vista hasta **±43,6°** (2,2 px por grado sobre un radio visible de 96 px). Más allá, la esfera muestra solo cielo o tierra con la escala, como en un instrumento real.
