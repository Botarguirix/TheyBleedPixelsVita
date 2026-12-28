# Punto de guardado del trabajo

**28-12-2026 · cierre de H3 (primer VPK en Vita3K).**

## Qué hay
- Dos VPK en `build/vita/`: `tbp.vpk` (jugar, TBPX00001) y `tbp_pruebas.vpk` (pruebas, TBPX00002). Órdenes: [TRADUCCION.md](TRADUCCION.md).
- Vita3K propio en `work/vita3k/`, con los datos del juego y una partida inventada con todo abierto.
- Nada probado en la Vita. Ninguna consola reservada.

## Comprobado en Vita3K (VPK de pruebas, fotos hechas desde dentro del juego)
- Menú, dificultad, elección de capítulo, portada y Prólogo: moverse, saltar, daño, muerte y pausa, con iconos de botones de PlayStation.
- 60 fps en el emulador cuando el PC está libre. **No dice nada de la velocidad en la Vita.**
- El VPK de jugar arranca y sigue vivo 25 s sin errores; su imagen no se ha visto.

## Comprobado en PC
- Efectos reescritos: 0 píxeles distintos en el capítulo 1. Cargador de imágenes sin paleta: diferencias de 4 niveles como mucho. Con paleta: tono medio ~0,3–2 sobre 255.
- Memoria del juego: pico 27 MiB (antes 91).

## Memoria reservada en la Vita (suma de lo pedido, no medida en consola)
- RAM ~185 MiB: juego 96, montón propio 32, código y datos 9, vitaGL 24 + 16, pila y pantalla ~8. Falta sumar el compilador de efectos.
- Vídeo: 100 MiB reservados; imágenes 70 MiB de pico, contadas por el programa.

## Sin comprobar
- La ventana de Vita3K se captura en negro: la imagen se ve por las fotos internas.
- Los otros capítulos en Vita3K, efectos de distorsión, niveles completos, jefes, extras, galería, créditos y partidas guardadas.
- Sonido (mudo), vídeos (no van en los datos), carga de los núcleos.

## Lo siguiente (H4)
1. Sonido: leer el banco del juego y mezclar en otro núcleo (< 1 ms por imagen).
2. Partidas guardadas y controles completos (L/R, stick, táctil).
3. Vídeos en H.264: hace falta ffmpeg (permiso del usuario).
4. Efectos: compilarlos una sola vez y guardarlos; ahora el primer arranque los compila (varios segundos en Vita3K).
5. Conviene una prueba corta en una Vita para medir velocidad: es el mayor riesgo.

## Trampas
- `artifacts/private/effects.h` solo está en este PC y hace falta para compilar. La herramienta de la release tendrá que generarlo desde la copia de cada persona. No borrar `artifacts/`.
- No recompilar mientras corre `tbp_host.exe`. Con el PC cargado, compilar la Vita entera tarda ~20 min; después solo lo cambiado.
- Tras cambiar `recomp/host/natives.txt` hay que ejecutar `lift_all.py` y mirar que no dé error.
- `hash.txt` solo se compara entre partidas con el mismo dibujo.
- Si el PC se queda sin RAM, una captura puede salir negra; se avisa en la traza. No lanzar más de 2 partidas a la vez (`TBP_JOBS`).
- Quedan ~4 GB en C:. `work/play` crece deprisa.
- No anteponer `msys64/ucrt64/bin` al ejecutar Python.
