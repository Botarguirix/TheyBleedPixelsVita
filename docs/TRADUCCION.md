# Traducción del programa (hito H1)

El programa original (32 bits, Windows) se convierte función por función a C y se compila para otra máquina.
No se cambia ningún cálculo. El C generado es código derivado del juego: vive en `artifacts/` y **no se sube**.

## Órdenes
```
python recomp/discover.py            # localiza funciones            (~1 min)
python recomp/lift_all.py            # genera el C en artifacts/      (~1 min)
python recomp/build_host.py          # compila la versión de PC       (~1 min la primera vez)
python recomp/build_host.py --run    # la ejecuta con ventana; guarda en work/run/save
python recomp/playtest.py <nombre> <fotogramas> <capturas> <teclas> [--original]
python recomp/sheet.py <salida.png> work/play/<nombre>
python recomp/verdis.py <dirección> [n]   # ver el original con nombres
```
Pruebas: `python -m unittest tests.test_recomp_instructions tests.test_recomp_discover` y
`python recomp/verify/functions.py --build`, luego `--part 0/3`, `1/3` y `2/3` a la vez.
La carpeta del juego se cambia con la variable `TBP_GAME`. Solo se lee.

## Piezas
| Archivo | Qué hace |
|---|---|
| `recomp/analysis`, `recomp/lift`, `recomp/runtime` | Traductor de Touhou123Vita (MIT, ver `licencias/`) adaptado a este juego |
| `recomp/host/kernel32.c`, `sdl.c`, `ttf.c`, `steam.c` | Lo que el juego pide a Windows, SDL, letras y Steam (sin Steam: partidas locales) |
| `recomp/host/fmod.c`, `mixer.c` | Sonido: lo que el juego pide a FMOD y **reproductor propio** (volúmenes, variaciones, bucles, posición, filtro al recibir daño) |
| `recomp/host/audio_pc.c`, `recomp/vita/audio_vita.c` | Salida de sonido; en la Vita, en su propio núcleo |
| `recomp/pack_sound.py`, `tools/banco_fmod.c` | Convierte el sonido de la copia en `sound.tbs`, midiendo volumen y tono con las DLL del propio juego |
| `recomp/host/gl_batch.c` | **Dibujo propio**: junta los cuadrados sueltos del juego en pocos dibujos. El mismo código servirá en la Vita |
| `recomp/host/gl_pc.c` | Dibujo original en PC, llamada por llamada (`TBP_GL=direct`), como referencia |
| `recomp/host/image_native.c` | Abre los PNG con libpng y, si existen, las imágenes convertidas (sin pasar por la memoria del juego) |
| `artifacts/private/effects.h` | **No se sube** (deriva de los efectos del juego). Efectos de pantalla reescritos: un texto para PC y Vita, versión ligera y con distorsiones |
| `recomp/pack_images.py` | Convierte las imágenes a paleta de 256 colores (`.tbt`); `--raw` las deja exactas para comparar |
| `recomp/pack_videos.py`, `recomp/vita/video_vita.c` | Vídeos a H.264 960×544 (con ffmpeg) y reproductor de la consola en lugar del Theora del juego |
| `tools/livearea.py` | Imágenes del LiveArea desde `work/livearea/` (no se suben) |
| `recomp/vita/` | Lo propio de la Vita: pantalla, reloj, mando, medidas |
| `recomp/build_vita.py` | Hace el VPK de jugar y, con `--test`, el de pruebas |
| `recomp/host/sdl_pc.c` | Ventana, teclas y mando en el PC |
| `recomp/host/debug_pc.c` | Teclas automáticas, capturas y reloj simulado de 1/60 s |
| `recomp/host/oracle_pc.c` | Partida de referencia: el código **original** emulado sobre la misma capa |

## VPK y Vita3K
```
python recomp/pack_images.py work/packed --jobs 2
python recomp/pack_sound.py                      # work/sonido/sound.tbs
python tools/prepara_datos.py work/vita3k/fs/ux0/data/theybleedpixels/game work/packed
python recomp/pack_videos.py work/vita3k/fs/ux0/data/theybleedpixels/game/video
python tools/livearea.py                         # si están los cuatro dibujos en work/livearea/
python recomp/build_vita.py --test --jobs 2     # sin --test, el de jugar
pwsh tools/vita3k.ps1 -Segundos 45 -Teclas "300:cross,360:cross" -Fotos "290,500"
```
`TBP_VITAGL` = carpeta con la vitaGL sin logo (`work/vitagl`). Las fotos salen de dentro del juego (`shot-N.bmp`);
la ventana de Vita3K se captura en negro. En la Vita, los datos van en `ux0:data/theybleedpixels/game/`.

## Memoria del juego
Programa y datos fijos 0x00400000–0x0257F000 (33 MiB); hilo 0x02580000; montón desde 0x02800000.

## Trampas
- El lector de PNG del juego llegaba a pedir 107 MiB de golpe para una imagen. Con el propio, el pico de memoria del juego baja de 411 a 89 MiB.
- El original dibuja pieza a pieza: ~6.000 llamadas por imagen. La capa propia lo deja en unas 12.
- El juego sube 41 imágenes a la tarjeta gráfica: 248 MiB sin comprimir. En la Vita van con paleta: ~70 MiB con todo. DXT5 ocuparía más, porque vitaGL redondea a potencia de 2, y se ve peor casi siempre.
- Dos imágenes (50×44 y tres lienzos de vídeo) se crean con memoria sin inicializar, también en el original: su contenido cambia entre partidas.
- Las instrucciones MMX/SSE2 no se traducen. Solo se usan si el procesador dice tenerlas, y el nuestro responde que no.
- El programa toma la hora del reloj para una clave interna: en las pruebas se fija la fecha.
- Los vídeos del juego son Theora: en la Vita se cambian las cuatro funciones de su reproductor (0047a6c0 abrir, 0047a8a0 avanzar, 0047a9f0 dibujar, 0047ab40 cerrar). El juego abre la introducción al arrancar y la avanza después: el reproductor no empieza hasta entonces. En Vita3K, `sceAvPlayerCurrentTime` da cifras falsas: se cuenta por reloj.
- En la versión de pruebas las pulsaciones automáticas van en `pad.txt` (`keys.txt` solo vale en PC).
- «Control Setup» es la pantalla 7 (`0x91d4b8`, función 0x4626b0; entrada en 0x462e20). Casillas 0-4 del mando y 5-15 del teclado; cursor en `0x4d2b68`. Los rótulos van pintados en `scr_06_optionsback.jpg`.
- `TBP_NOVIDEO=1` salta los vídeos (solo pruebas). `TBP_RES=960x544` dibuja al tamaño de la Vita.
- El juego cambia de índices de 16 a 32 bits en la sangre: la capa acepta los dos.

- La portada de cada capítulo se sube **encima** de una textura ya creada (`glTexSubImage2D`): también ahí puede llegar una imagen convertida.
- El nombre «Content/» viene unas veces en la carpeta y otras en el archivo.
- El compilador de la Vita no acepta mezclar tipos en `lerp` con un `float` suelto.
- vitaGL reserva vídeo antes que sus fondos: pedir los 112 MiB enteros falla en silencio y todo cae en la memoria normal. Se usan 8 + 92.
- En Vita3K, `vglMemFree` da cifras falsas: la memoria de imágenes la cuenta `gl_batch.c`.

## Comparar el sonido
`tests/mixer_bench.c` toca un evento con el reproductor propio y escribe el audio; `banco_fmod <juego> <carpeta> --medir`
hace lo mismo con el motor original. En PC, `TBP_AUDIO_DUMP=<archivo>` graba lo que suena y `TBP_MUTE=1` calla los altavoces.

## Comparar el dibujo
```
python recomp/levels.py 1 11             # cada capítulo con los dos dibujos, y los compara
python recomp/levels.py 1 10 --novice    # lo mismo en dificultad fácil
python recomp/compare.py <partidaA> <partidaB>
```
`playtest.py --unlocked` usa una partida inventada con todo abierto. En el progreso del juego: 0 = visto, 1 = nuevo, 2 = cerrado.
