# Punto de guardado del trabajo

**28-12-2026 · cierre de H1 (traducción en el PC).**

## Qué hay
- El juego traducido arranca en el PC y llega a menú, introducción y tutorial. Compilar y ejecutar: [TRADUCCION.md](TRADUCCION.md).
- No hay VPK. Nada probado en Vita3K ni en la Vita. Ninguna consola reservada.
- **Prueba principal:** misma partida automática (menú, dificultad y primera lección del tutorial, 2.000 imágenes, sin vídeos) con el código original emulado y con el traducido. Los datos fijos del juego coinciden en las 2.000 imágenes, y el montón en las 200 en que se compara (una de cada 10). También coinciden 3 capturas, los sonidos pedidos y lo guardado.
- Función por función con datos al azar solo se pudieron comparar 391 de 1.338; 24 salieron distintas. Las 5 del juego usan MMX o preguntan por el procesador; las otras 19 son de la biblioteca de Windows, y dos (4a066a y 4a8678) están sin analizar.

## Sin comprobar
- Niveles normales, jefes, galería, créditos y partidas guardadas.
- El aspecto no se ha comparado con el juego original en marcha.
- El sonido está mudo a propósito (se anota qué suena).
- Las rutinas matemáticas de Windows (seno, potencia…) y la apertura de imágenes se ejecutan traducidas también en la partida de referencia. Las imágenes se comprobaron aparte, emuladas, en la carga inicial; la matemática, instrucción a instrucción contra el procesador del PC.

## Lo siguiente (H2, dibujo)
1. Llegar a un nivel normal con teclas automáticas y comparar la referencia también ahí.
2. Capa de dibujo que junte piezas: el tutorial hace ~6.000 llamadas por imagen; casi todo es `glTranslatef` + `glCallList` (letras y baldosas).
3. Abrir los PNG con código propio que no pida 107 MiB de golpe. Sin eso no cabe en la Vita.
4. Preparar el Vita3K propio en `work/vita3k/` y el primer VPK (H3).

## Trampas
- La partida de referencia (`--original`) tarda varios minutos: lanzarla en segundo plano. No recompilar mientras corre.
- `hash.txt` debe salir igual en las dos partidas. Si difiere, `TBP_DUMP=<fotograma>` guarda `globals.bin` para ver qué dato cambia.
- Una diferencia puede ser de la referencia, no de la traducción: ya pasó con las banderas del procesador en el seno.
- No anteponer `msys64/ucrt64/bin` al ejecutar Python.
