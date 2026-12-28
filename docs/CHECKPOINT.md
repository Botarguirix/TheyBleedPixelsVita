# Punto de guardado del trabajo

**28-12-2026 · cierre de H2 (dibujo en el PC).**

## Qué hay
- El juego traducido se juega en el PC con el dibujo propio (`recomp/host/gl_batch.c`), pensado para compilarse también en la Vita. Órdenes: [TRADUCCION.md](TRADUCCION.md).
- No hay VPK. Nada probado en Vita3K ni en la Vita. Ninguna consola reservada.

## Comprobado
- **Código original emulado contra traducido:** 2.000 imágenes de menú y tutorial, y 1.400 imágenes del prólogo jugando. Los datos fijos del juego coinciden en todas; el montón, en una de cada 10 (las que se comparan). También los sonidos pedidos y las capturas.
- **Dibujo original contra dibujo propio:** los 11 capítulos en dificultad normal y los 10 en fácil (entrada y primeros segundos, 7 capturas cada uno). Además extras, opciones, pausa, instrucciones y vídeo inicial. Lo que cambia son redondeos en bordes de píxel.
- **PNG propio contra el del juego:** las mismas imágenes en toda la carga.
- Memoria del juego: pico 89 MiB (antes 411), 43 MiB en uso. Dibujos por imagen: unos 12 (antes ~6.000 llamadas).

## Sin comprobar
- Niveles completos de principio a fin, jefes, niveles extra, galería, créditos y partidas guardadas.
- El sonido está mudo a propósito (se anota qué suena).
- La velocidad: el PC estaba cargado y con medidores puestos; sus fps no dicen nada de la Vita.
- De la fase anterior: 24 funciones sueltas distintas con datos al azar, dos de la biblioteca de Windows sin analizar (4a066a y 4a8678).

## Lo siguiente (H3, primer VPK en Vita3K)
1. Vita3K propio en `work/vita3k/` (paquete ya descargado en ShogunShowdownVita, compilador de efectos en FlynnSOCVita: copiar, no tocar).
2. Compilar la traducción con VitaSDK (`GUEST_WINDOW` de 128 MiB; opciones de `.ARM.exidx` y FPSCR de la guía 33).
3. Sustituir SDL del PC por ventana, mando y táctil de la Vita.
4. Imágenes grandes comprimidas (248 → ~62 MiB) y lienzos a 960×544 (`screen_w`, `screen_h`).
5. Reescribir los dos efectos de pantalla para la Vita, en variantes.

## Trampas
- La partida de referencia (`--original`) tarda minutos: en segundo plano. No recompilar mientras corre algo.
- Tras cambiar `recomp/host/natives.txt` hay que ejecutar `lift_all.py` antes de compilar, y mirar que no dé error.
- `hash.txt` solo se compara entre partidas con el mismo dibujo (los números de textura cambian).
- Una diferencia puede ser de la referencia, no de la traducción: ya pasó con las banderas del procesador en el seno.
- Si el PC se queda sin RAM, una captura puede fallar; ahora queda negra y se avisa en la traza. No lanzar más de 2 partidas a la vez (`TBP_JOBS`).
- `work/play` crece deprisa (capturas): borrar lo viejo. Quedan ~11 GB en C:.
- No anteponer `msys64/ucrt64/bin` al ejecutar Python.
