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
| `recomp/host/fmod.c` | Sonido: por ahora **mudo**, solo anota qué suena y cuándo |
| `recomp/host/gl_batch.c` | **Dibujo propio**: junta los cuadrados sueltos del juego en pocos dibujos. El mismo código servirá en la Vita |
| `recomp/host/gl_pc.c` | Dibujo original en PC, llamada por llamada (`TBP_GL=direct`), como referencia |
| `recomp/host/image_native.c` | Abre los PNG con libpng en lugar del código del juego |
| `recomp/host/debug_pc.c` | Teclas automáticas, capturas y reloj simulado de 1/60 s |
| `recomp/host/oracle_pc.c` | Partida de referencia: el código **original** emulado sobre la misma capa |

## Memoria del juego
Programa y datos fijos 0x00400000–0x0257F000 (33 MiB); hilo 0x02580000; montón desde 0x02800000.

## Trampas
- El lector de PNG del juego llegaba a pedir 107 MiB de golpe para una imagen. Con el propio, el pico de memoria del juego baja de 411 a 89 MiB.
- El original dibuja pieza a pieza: ~6.000 llamadas por imagen. La capa propia lo deja en unas 12.
- El juego sube 41 imágenes a la tarjeta gráfica: 248 MiB sin comprimir. **En la Vita hay que comprimirlas** (unos 62 MiB en DXT5).
- Dos imágenes (50×44 y tres lienzos de vídeo) se crean con memoria sin inicializar, también en el original: su contenido cambia entre partidas.
- Las instrucciones MMX/SSE2 no se traducen. Solo se usan si el procesador dice tenerlas, y el nuestro responde que no.
- El programa toma la hora del reloj para una clave interna: en las pruebas se fija la fecha.
- Los vídeos (Theora) se descodifican con el código traducido: lento. En la Vita serán H.264.
- `TBP_NOVIDEO=1` salta los vídeos (solo pruebas). `TBP_RES=960x544` dibuja al tamaño de la Vita.
- El juego cambia de índices de 16 a 32 bits en la sangre: la capa acepta los dos.

## Comparar el dibujo
```
python recomp/levels.py 1 11             # cada capítulo con los dos dibujos, y los compara
python recomp/levels.py 1 10 --novice    # lo mismo en dificultad fácil
python recomp/compare.py <partidaA> <partidaB>
```
`playtest.py --unlocked` usa una partida inventada con todo abierto. En el progreso del juego: 0 = visto, 1 = nuevo, 2 = cerrado.
