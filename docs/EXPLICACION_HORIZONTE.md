# Horizonte artificial: cómo funciona (para la defensa)

## 1. Vista general

```
 QMI8658 ──I2C 400 kHz──► tarea "actitud" (núcleo 0, 200 Hz)
 (acel + giro)              │  1. lee 12 bytes (ax ay az gx gy gz)
                            │  2. pasa los ejes del chip a ejes del avión
                            │  3. filtro complementario → vector "abajo" g
                            │  4. alabeo = atan2(gy, gz), cabeceo = atan2(-gx, √(gy²+gz²))
                            │  5. suavizado anti-temblor + bola
                            ▼
                     variable compartida (protegida con un spinlock)
                            ▼
 tarea LVGL (núcleo 1) ── cada 20 ms scr_horizonte_step() ──► horizonte_actualizar()
                            │  redibuja el disco de 200×200 en un buffer RGB565 (~3 ms)
                            ▼
                     LVGL compone las capas y las manda por SPI a 80 MHz al ST7789
```

Cada tarea corre en su propio núcleo, así que dibujar nunca atrasa la lectura del sensor. Ninguna tarea se queda con la CPU: la del IMU duerme con `vTaskDelayUntil` entre muestras, y la de LVGL duerme al menos 5 ms entre ciclos. Con eso la tarea IDLE siempre corre y el watchdog no salta. FreeRTOS a 1000 Hz permite esperas exactas de 5 ms; a 100 Hz, 5 ms se redondea a 0 ticks.

## 2. Por qué no alcanza con el acelerómetro

Quieto, el acelerómetro mide la gravedad, y de ahí salen el alabeo y el cabeceo. Pero mide **todas** las aceleraciones. En un viraje coordinado la fuerza que siente el avión apunta siempre "hacia el piso del avión", así que un horizonte hecho solo con el acelerómetro se ve nivelado aunque el avión esté inclinado 30°. Con un frenazo o un empujón, el horizonte también salta.

El giróscopo mide velocidad de giro. Si se integra (ángulo = ángulo + ω·dt), responde al instante y no le afectan las aceleraciones. El problema es que tiene un pequeño error fijo (bias): integrado, ese error se acumula y el horizonte se "va" de a poco (**deriva**).

## 3. El filtro complementario

Combina los dos sensores para quedarse con lo bueno de cada uno:

> **Giróscopo para lo rápido, acelerómetro para lo lento.**

En este código no se filtran ángulos sino el **vector gravedad** `g`, que es la dirección de "abajo" vista desde el avión. Así el alabeo puede dar la vuelta completa sin saltos en ±180°. Cada 5 ms:

1. **Predicción con el giróscopo:** `g ← g − (ω × g)·dt`. El avión gira con velocidad ω, entonces la gravedad, vista desde el avión, gira al revés.
2. **Corrección con el acelerómetro:** `g ← g + k·(g_acel − g)`, con `k = dt / (TAU + dt)`. Con TAU = 2 s y dt = 5 ms, k ≈ 0,0025: en cada paso se corrige un 0,25 % hacia lo que dice el acelerómetro. Los errores lentos (la deriva) se corrigen en unos segundos, y las sacudidas cortas casi no entran.
3. **Compuerta:** si el módulo de la aceleración se aleja más de 0,1 g de la gravedad medida en reposo, k pasa a 0 y se confía solo en el giróscopo. En un viraje coordinado de 30° el módulo vale 1/cos 30° = 1,155 g, así que el acelerómetro no "nivela" el horizonte por error.
4. **Ángulos:** `alabeo = atan2(g_y, g_z)` (±180°) y `cabeceo = atan2(−g_x, √(g_y² + g_z²))` (±90°).

Es la misma fórmula clásica `ángulo = α·(ángulo + ω·dt) + (1 − α)·ángulo_acel`, con α = TAU/(TAU + dt) ≈ 0,9975, aplicada al vector en lugar de a cada ángulo por separado.

**Resultados de la simulación** (mismas ecuaciones y parámetros que `actitud.c`):

| Prueba | Resultado |
|---|---|
| Vuelta completa de 360° a 90°/s con bias de 1°/s (sin aprender el bias todavía) | error máximo 2,0° |
| Viraje coordinado de 30° durante 10 s | sigue marcando 30,0° (solo con el acelerómetro marcaría 0°) |
| Viraje coordinado de 45° durante 10 s | 45,0° |
| Empujón lateral de 0,3 g durante 0,5 s | error máximo 2,3° |

**Límite honesto:** en virajes suaves (≈ 15°), el módulo de la aceleración cambia tan poco (1,035 g) que el filtro no los distingue de estar quieto, y en unos segundos el horizonte se nivela. Los aviones reales lo corrigen usando la velocidad del aire, un dato que esta placa no tiene.

**Bias del giróscopo:** cuando la placa está quieta durante 1 s (giro < 3°/s y |a| ≈ g), el bias se aprende de a poco y se resta. No es una calibración al arrancar: el horizonte muestra la actitud real desde la primera muestra, sin "poner a cero".

## 4. Temblor de la mano sin retardo

El temblor fisiológico es una oscilación pequeña de 8 a 12 Hz. A la salida se aplica un **filtro 1€** (*one-euro*, Casiez 2012), que es un pasa-bajos cuya frecuencia de corte depende de la velocidad:

- Movimiento lento, o un temblor que va y viene: corte de ≈ 2 Hz. El temblor se atenúa.
- Movimiento decidido: el corte sube (2 Hz + 0,25 Hz por cada °/s) y casi no hay retardo.

En la simulación, un temblor de ±0,40° a 9 Hz queda en ±0,17°, y en un giro a 120°/s el retardo es menor a 5 ms. Además, el QMI8658 tiene su propio filtro pasa-bajos interno a ~60 Hz, que evita el *aliasing* porque se muestrea a 200 Hz.

## 5. El dibujo: por qué no se rota un PNG

Rotar con LVGL una imagen grande en cada cuadro es lento, porque LVGL 8 hace una transformación genérica por cada píxel. En cambio, `horizonte.c` dibuja el disco directamente en un buffer RGB565:

- Para cada píxel se calculan `u` (a lo largo del horizonte) y `v` (perpendicular) rotando con seno y coseno. Por fila se calcula una sola vez; al avanzar un píxel solo se **suma** cos y sen, en punto fijo de 16 bits.
- `d = v − cabeceo × 2,2`: si d < 0 el píxel es cielo, si no es tierra. Cerca de d = 0 se dibuja la línea blanca con antialias.
- La escala de cabeceo (con los números) y el índice de alabeo son máscaras de transparencia generadas por el script. Se leen en (u, d) con interpolación bilineal, y por eso giran y se desplazan con el horizonte.
- El blanco se mezcla con tablas precalculadas de 17 niveles.

Cuesta unos 92 µs por cuadro en la PC. En la ESP32-S3 se estima entre 2 y 4 ms, y el log de la placa muestra el número real. El bisel, el avión y la bola son imágenes fijas de SquareLine que LVGL superpone. La bola solo cambia de posición con `lv_obj_set_pos`, siguiendo el arco del tubo (radio 107 px, ±17°).

**Orden de bytes:** con `LV_COLOR_16_SWAP=1`, cada color RGB565 se guarda con los bytes invertidos para mandarlo directo por SPI. Los colores del horizonte se crean con `lv_color_hex()`, que ya respeta el swap, y las imágenes de SquareLine se exportan con "16 bit swap". Si las dos configuraciones no coinciden aparecen los tonos verdes o violetas.

## 6. Preguntas probables

- **¿Por qué 200 Hz?** Es suficiente para seguir giros rápidos con poco error de integración, y cada lectura I2C dura apenas ~0,4 ms.
- **¿Qué pasa en cabeceo de 90°?** El alabeo queda indefinido (apuntando derecho arriba no hay "costado"). Los instrumentos mecánicos también se desorientan ahí. El filtro no se rompe porque trabaja con el vector, y al bajar la nariz se recupera.
- **¿Por qué no un filtro de Kalman?** Hace lo mismo con pesos que se calculan solos, pero es más complejo de ajustar y de explicar. El complementario tiene un solo parámetro (TAU) con un significado físico claro.
- **¿Se calibra al encender?** No. La referencia es la gravedad, que es absoluta. Solo se aprende el bias del giróscopo cuando está quieto.
