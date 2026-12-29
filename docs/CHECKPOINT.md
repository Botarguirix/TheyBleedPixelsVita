# Punto de guardado del trabajo

**28-12-2026 · sonido hecho (parte de H4) y primera prueba en una Vita: arranca, llega al Prólogo y va a 60 fps en el tutorial, también con sangre.**

## Vídeos, LiveArea y controles de la Vita (29-12-2026)

- Vídeos en la .75 (444/222 MHz, sin overclock): introducción vista, saltable, 30 imágenes/s y el juego a 59,9 fps. En sus primeros 5 s llegan pocas imágenes porque el original las tiene así (cuadros repetidos): no es un fallo.
- El decodificador pide memoria contigua (3, 11 y 1 MiB): la vitaGL reserva 1 MiB de ella en vez de 16, y 40 MiB de memoria normal. Libre tras arrancar: 141 MiB de usuario, 12 MiB de vídeo, 25 MiB contigua (10 MiB durante un vídeo).
- `tools/vita_art.py`: PS Vita en pixel art en la carga y en «Control Setup», «gamepad» cambiado por «PS Vita», L1/L2/R1/R2 por L/R. Las imágenes quedan en `work/`; `pack_images.py` las usa. Botones PlayStation: los trae el juego.
- Vistos en la consola: vídeo y pantalla de carga. «Control Setup» y los botones de PlayStation también. Sin ver: L/R, transición de página en consola, un vídeo entero, el sonido de oído.
- Columna «Keyboard» de «Control Setup» quitada (visto en Vita3K y en la .75): no se dibuja (`gl_batch.c`), el cursor arranca en «Attack» y no pasa a la derecha (`lifter.py`, 4631ff) y el fondo se repinta (`vita_art.py`). En el PC, `TBP_VITAUI=1` enseña lo mismo.
- `work/videos/` va en `ux0:data/theybleedpixels/game/video/`. Instalados en la .75 los dos VPK; partida del usuario comprobada. El fondo nuevo y los dos `eboot.bin` están en la .75; el turno quedó libre.

## Convertidor y release (29-12-2026, consola 75, 444/222, sin overclock)
- `CONVERTIR.bat` -> `tools/convertir.py`: desde una carpeta limpia genera VPK y datos (imágenes idénticas a las de trabajo; `sound.tbs` mismo tamaño).
- Sin `artifacts/private/`: la sangre va traducida con tope de 300 gotas (`particles_native.c`; `sangre.txt` en los datos lo cambia) y los efectos salen de los sombreadores del propio juego (`effects_public.h`), quitando las distorsiones cuando no hay ninguna (con ellas, el combate caía a 50 fps, **[GPU-bound]**).
- En la consola, tutorial: 59,9 fps, peor imagen 15,7 ms (la personal: 12,8). `TBP_SIN_PRIVADOS=1` compila así desde esta carpeta.
- Imágenes del LiveArea en `livearea/`.
- Release privada **v0.1.0** (solo convertidor; `tools/haz_release.py`), descargada y con la misma huella. Zip personal para otra Vita en `build/release/` (no se sube).

## Release probada en la consola (29-12-2026, .75, 444/222, sin overclock)
- **v0.1.0 está rota:** compilada con la vitaGL de VitaSDK salen rotos fondos y paredes. El convertidor ya compila vitaGL `ee07531` (`NO_DEBUG=1 NO_SPLASHSCREEN=1`), la misma que se usa aquí.
- v0.1.1 (publicada): niveles 0-11 con buena imagen. Tramos por debajo de 60: nivel 7 a 58,4 (68 imágenes lentas de 300), 11 a 59,3 (112), 10 con 69 lentas **[CPU-bound en 10 y 11]**.
- En la .75 quedó instalada la v0.1.1, con tu partida original.

## Release 1.0 y repositorio público (29-12-2026)
- Publicada la v1.0: solo el convertidor (sin VPK, porque llevaría código del juego traducido). El usuario pidió hacer público el repositorio.
- Desde ahora todo lo que se suba se ve: preguntar antes de cada commit/push si hay duda, y nunca nada del juego ni datos locales.
- El usuario deja como están los tramos por debajo de 60 (niveles 7, 10 y 11).

## Para retomar (29-12-2026, checkpoint)
**Dónde quedó:** release probada y arreglada. Publicada la **v0.1.1** en el repositorio privado (descargada, misma huella); la v0.1.0 queda marcada como rota.

**Probado en la Vita (.75, 444/222, sin overclock):** v0.1.1 del convertidor, niveles 0-11 cargan y se ven bien; vídeos, pantalla de carga y «Control Setup» (con la compilación de desarrollo).

**Falta:**
- 60 fps fijos en tramos de los niveles 7, 10 y 11 con la release. En la release el recorrido de partículas va traducido (el nativo está en `artifacts/private/particles.h`).
- Parones de carga y muerte (hasta 0,8 s).
- Sin ver: mapas 12-16, continuar desde un punto de control, sonido de oído, L y R jugando, transición de página en consola, un vídeo entero, el convertidor en un PC sin las herramientas.
- `sound.tbs` del convertidor mide lo mismo que el de trabajo y difiere en unos bytes: sin mirar.

**Siguiente paso:** los tramos lentos de los niveles 10 y 11 con la release.

**Consolas:** ninguna reservada (la .75 se soltó en los dos sistemas de turnos; tiene instalada la v0.1.1 y la partida original del usuario). Sin procesos propios abiertos.

**En este PC, no en git (no borrar):** `work/`, `build/`, `artifacts/`. Zips en `build/release/` (los `PERSONAL_*` no se suben). Para compilar la Vita: `TBP_VITAGL` = ruta completa de `work/vitagl`; `TBP_SIN_PRIVADOS=1` compila como la release.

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

## Datos completos y recorrido de niveles (29-12-2026, consola 75, 444/222, sin overclock)
- Datos completos copiados (434 MiB, 375 archivos, tamaños verificados) en `ux0:data/theybleedpixels/game`. FTP de VitaShell, ~1,8 MiB/s.
- Entradas 0 a 11 del menú cargan y se juegan en el PC y en la consola, sin fallos. Los mapas 12 a 16 no salen por ese menú (probablemente en Extras): sin probar.
- En la consola: niveles 1-6 y 8-10 a 59,9 fps; **7: un tramo a 59,1** (era 57,2) [GPU-bound, muchas capas de fondo]; 11 a 59,9 fps (un «37,6» anotado antes era un tramo que incluía la carga: no era el juego).
- Cambios: recorrido de huecos de partículas en C; cuentas dentro del código en `unit_001/002/005`; no se pinta el hueco transparente del marco; **en la Vita se quita la lluvia tenue del nivel 7** (`faint_veil` en `gl_batch.c`; en el PC, `TBP_NOHAZE=1`).
- Cargas: leer las imágenes con `sceIoPread` las hace 3 veces más rápido, y una imagen que ya está en la textura no se vuelve a leer. **Parón al morir: de 0,55 a 0,23 s.** La carga de nivel sigue en ~1,5 s: lo que más pesa es pasar las imágenes de 2048 o menos de ancho a la memoria de vídeo (la librería las reordena; 1800x3900 tarda 1 s).
- El juego guarda puntos de control en la consola (`save/savedata/checkpoint*.bin`); falta probar que se retoman.
- La versión de jugar arranca y llega al menú sin vídeos.
- Trampas: el agente reanuda una copia anterior y la da por buena (usar `--transfer-state` distinto cada vez y comprobar descargando); sin `novid.txt` las pulsaciones automáticas llegan a destiempo.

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
