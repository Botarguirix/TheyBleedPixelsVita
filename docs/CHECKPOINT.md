# Punto de guardado del trabajo

**28-12-2026 · sonido hecho (parte de H4) y primera prueba en una Vita: arranca, llega al Prólogo y va a 60 fps en el tutorial, también con sangre.**

## Para retomar
- H3 está subido al repositorio privado (`e31d35e`). El sonido **no tiene commit** todavía.
- **Siguiente:** commit (pedir permiso), datos completos por FTP, menú y niveles en la consola, sonido de oído, vídeos.
- Grabación de una partida en el PC: `work/capturas/sonido_prueba.wav`. Falta que el usuario la escuche.
- Permiso pendiente: descargar ffmpeg para los vídeos (BtbN/FFmpeg-Builds, 163 MB).
- Turnos: antes de tocar una consola, `../VitaTurnos/turnos.sh` y `vita_reserva.sh`. La consola 75 quedó libre.
- Sin procesos propios abiertos ni consolas reservadas.
- Para compilar la Vita: `TBP_VITAGL` = ruta completa de `work/vitagl`. `work/`, `build/` y `artifacts/` solo están en este PC: no borrarlos.
- Las capturas viejas de `work/run` y `work/play` están en PNG; `compare.py`, `playtest.py` y `sheet.py` usan BMP: repetir la partida para comparar.

## Visto en la Vita (consola 75, PCH-1101, 3.65; relojes 444/222/222/166, sin overclock)
- Antes: Prólogo quieto a 54,4 fps, **[GPU-bound]**: el círculo mágico (efecto de anillo, siempre encendido) hacía pasar la pantalla entera por el programa de todas las distorsiones.
- Arreglo: ese programa solo en el recuadro de cada efecto y uno ligero en el resto (`split_screen` en `gl_batch.c`, variante `CALM` en `effects.h`). En el PC las imágenes salen iguales (2 píxeles distintos).
- Después: 59,9–60 fps; 9,2–9,4 ms por imagen (lógica 8,6, dibujo 0,8). Sin esperar a la pantalla, 101 fps.
- Con las variables del programa ligero en `half3` la consola se quedaba en negro al compilarlo; con `vec3` compila.
- Al golpear eran 55,8 fps (arreglado, ver «Sangre a 60 fps»). Al entrar en el nivel, un tirón de 0,35 s.
- Sonido 0,31 ms por imagen, 11 voces. Memoria libre: usuario 158 MiB, vídeo 12 MiB, phycont 10 MiB.
- Sin probar en la Vita: los demás efectos de pantalla (explosión, remolino, llama, teletransporte, onda), el menú y el sonido de oído.
- Registros: `work/capturas/vita/log_2.txt` (antes) y `log_6.txt` (después). Captura: `work/capturas/vita60.png`.
- El registro de la versión de pruebas separa dibujo y lógica cada 300 imágenes; con `perf.txt` hace además las pruebas de «sin dibujar», «1 solo punto» y «sin esperar».
- En la consola queda la app de pruebas (TBPX00002) con datos **solo de menú y Prólogo**; archivos de control a la papelera.

## Sangre a 60 fps (medido en la consola 75, 444/222, sin overclock)
- Tramo de la demostración (hasta ~1.100 gotas): antes 56 fps y peor imagen 25,6 ms; ahora 59,9 fps y peor 12,8 ms, 0 imágenes por encima del tope. Sala quieta: 9,3 → 8,3 ms.
- Pasos y lo que dio cada uno (peor imagen): atajo de 53 bits en `guest.c`, casi nada (25,6); conversión a entero nativa `x87_ftol2`, 19,8; cuentas dentro del código en `unit_007/008`, 19,3; dibujo, vuelo y goteo de la sangre en C, 12,8.
- **`artifacts/private/particles.h`** (la sangre en C) no está en git, como `effects.h`: solo existe en este PC y sin él no compila.
- `TBP_PCHECK=1` en el PC compara cada resultado nativo con el juego traducido: vuelo 116.000 y dibujo 2.100 sin diferencias; el goteo casi no sale en esta escena (sin verificar de verdad).
- El lifter pone los enganches (`HOOKS` en `lifter.py`); las unidades ya generadas se editaron a mano igual.
- Quedan dos tirones de carga: ~0,35 s al entrar en el nivel y ~0,05 s al reiniciar la sala.
- Archivos de control en la consola: `pad.txt` y `novid.txt` (el agente borra con retraso los nombres que ya se tiraron a la papelera).

## Instalar en consola
- El instalador del agente falló con los 436 MiB de datos dentro del VPK (código -4 a los ~307 MiB). Con 127 MiB fue bien.
- La copia por el agente va a ~230 KiB/s: para el juego completo, copiar los datos por FTP (VitaShell) a `ux0:data/theybleedpixels/game/`.

## Qué hay
- Dos VPK en `build/vita/`: `tbp.vpk` (jugar, TBPX00001) y `tbp_pruebas.vpk` (pruebas, TBPX00002). Órdenes: [TRADUCCION.md](TRADUCCION.md).
- Vita3K propio en `work/vita3k/`, con los datos del juego y una partida inventada con todo abierto.
- Probado en la Vita solo lo de arriba. Ninguna consola reservada.

## Comprobado en Vita3K (VPK de pruebas, fotos hechas desde dentro del juego)
- Menú, dificultad, elección de capítulo, portada y Prólogo: moverse, saltar, daño, muerte y pausa, con iconos de botones de PlayStation.
- 60 fps en el emulador cuando el PC está libre. **No dice nada de la velocidad en la Vita.**
- El VPK de jugar arranca y sigue vivo 30 s sin errores; su imagen no se ha visto.
- Con sonido: carga `sound.tbs`, pide y mezcla los sonidos (11–14 voces) a 60 fps; mezcla 0,14–0,28 ms por imagen en el emulador. **No se ha escuchado la salida de Vita3K.**

## Comprobado en PC
- Sonido frente al motor original (`tests/mixer_bench.c`): música con parecido 1,000 (nivel 7, 0,94); efectos con volumen dentro de ~4 %; los 90 eventos tocan sin fallos.
- Efectos reescritos: 0 píxeles distintos en el capítulo 1. Cargador de imágenes sin paleta: diferencias de 4 niveles como mucho. Con paleta: tono medio ~0,3–2 sobre 255.
- Memoria del juego: pico 27 MiB (antes 91).

## Memoria reservada en la Vita (suma de lo pedido, no medida en consola)
- RAM ~217 MiB: juego 96, montón propio 64 (incluye 18 de efectos y 6 por pista de música), código y datos 9, vitaGL 24 + 16, pila y pantalla ~8. Falta sumar el compilador de efectos.
- Vídeo: 100 MiB reservados; imágenes 70 MiB de pico, contadas por el programa.

## Sin comprobar
- La ventana de Vita3K se captura en negro: la imagen se ve por las fotos internas.
- Los otros capítulos en Vita3K, efectos de distorsión, niveles completos, jefes, extras, galería, créditos y partidas guardadas.
- Vídeos (no van en los datos), carga de los núcleos.
- Sonido: cómo suena en Vita3K y en la Vita; el tirón al cargar la música de un nivel (se lee entera, ~6 MiB).

## Lo siguiente (resto de H4)
1. Partidas guardadas y controles completos (L/R, stick, táctil).
2. Vídeos en H.264: hace falta ffmpeg (permiso del usuario).
3. Efectos de pantalla: compilarlos una sola vez y guardarlos; ahora el primer arranque los compila.
4. Conviene una prueba corta en una Vita para medir velocidad: es el mayor riesgo.

## Trampas
- `artifacts/private/effects.h` solo está en este PC y hace falta para compilar. La herramienta de la release tendrá que generarlo desde la copia de cada persona. No borrar `artifacts/`.
- No recompilar mientras corre `tbp_host.exe`. Con el PC cargado, compilar la Vita entera tarda ~20 min; después solo lo cambiado.
- `sound.tbs` sale de `python recomp/pack_sound.py` (~3 min, necesita mingw32); `prepara_datos.py` lo copia.
- Tras cambiar `recomp/host/natives.txt` hay que ejecutar `lift_all.py` y mirar que no dé error.
- `hash.txt` solo se compara entre partidas con el mismo dibujo.
- Si el PC se queda sin RAM, una captura puede salir negra; se avisa en la traza. No lanzar más de 2 partidas a la vez (`TBP_JOBS`).
- Quedan ~2,8 GB en C:. `work/play` crece deprisa.
- No anteponer `msys64/ucrt64/bin` al ejecutar Python.
