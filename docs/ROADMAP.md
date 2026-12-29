# They Bleed Pixels PS Vita — Roadmap

Leyenda: ✅ visto en la Vita · 🖥️ solo en PC (incluye Vita3K) · ⬜ pendiente.
Cifras y ruta: [VIABILIDAD.md](VIABILIDAD.md). Reglas: [../CLAUDE.md](../CLAUDE.md).

**Estado (28-12-2026):** el juego traducido se juega en el PC y ya arranca en un Vita3K propio: menú, elección de capítulo y Prólogo, con mando y sonido propio. En la Vita arranca, llega al Prólogo y va a 60 fps en el tutorial, también con sangre.

## Hitos
| # | Hito | Se da por hecho cuando… | Estado |
|---|---|---|---|
| H0 | Viabilidad: copia legal, motor, memoria, ruta | El informe está entregado | 🖥️ |
| H0b | Visto bueno del usuario | El usuario acepta la ruta | ✅ aceptada el 28-12-2026 |
| H1 | Traducción en el PC | El juego traducido arranca y calcula lo mismo que el original | 🖥️ |
| H2 | Dibujo en el PC | Título, menús y primer nivel se ven como el original | 🖥️ |
| H3 | Primer VPK en Vita3K propio | Llega al menú y al primer nivel | 🖥️ |
| H4 | Mando, sonido, partidas y vídeos en Vita3K | Un nivel completo con todo | ⬜ (hecho el sonido) |
| H5 | **Juego al 100 % en Vita3K** | Todos los niveles, dificultades, menús, galería y créditos | ⬜ |
| H6 | Arranque en la Vita | Menú y primer nivel vistos en captura | ⬜ (visto el Prólogo; falta capturar el menú) |
| H7 | 60 fps fijos en la Vita | Medidos en todos los niveles, con memoria, audio y núcleos | ⬜ |
| H8 | Juego completo en la Vita | Jugado de principio a fin, sin cierres | ⬜ |
| H9 | README, herramienta del VPK personal y release | Probado desde una carpeta limpia (ver «Release») | ⬜ |

Tras H3 conviene una prueba corta en una Vita solo para medir velocidad: Vita3K no sirve para eso, y es el mayor riesgo.

## Por piezas
| Pieza | Estado |
|---|---|
| Traductor de 32 bits adaptado a este juego | 🖥️ |
| Capa de dibujo que junta piezas (vitaGL) | 🖥️ PC y Vita3K |
| Abrir imágenes con poca memoria | 🖥️ |
| Imágenes ligeras para la Vita, con paleta (248 → ~70 MiB) | 🖥️ |
| Efectos de pantalla separados | 🖥️ versión ligera; falta ver las distorsiones |
| Reproductor del banco de sonido | 🖥️ comparado con el original en PC; corre en Vita3K, sin escuchar allí |
| Vídeos en H.264 | ✅ vistos en la Vita |
| Controles y dibujos de botones de Vita | ✅ dibujos de Vita y menú sin teclado, vistos en la consola; falta ver L/R jugando |
| Partidas guardadas | ⬜ |
| Logros locales | ⬜ |
| Pantalla de carga e inicial, icono y LiveArea | ⬜ |
| VPK de jugar y VPK de pruebas | 🖥️ (sin icono propio) |

## Release (guías 35 y 36 de VitaComun, en GitHub; la copia local no las tiene)
- **Este port no publica VPK:** funciona con código traducido del juego. La release lleva solo la herramienta, y lo dicen las notas y el README.
- La herramienta va adjunta a la release y en el repositorio. Con la copia de cada persona:
  - [ ] comprueba la versión por SHA-256 y se detiene si no es la admitida;
  - [ ] traduce el programa y convierte los datos en su PC;
  - [ ] deja el VPK en `build/personal/` (ignorada por git);
  - [ ] admite imágenes propias para la LiveArea;
  - [ ] dice qué lleva el VPK.
- [ ] README: cómo sacar el VPK personal, versión admitida y qué se ha visto en la Vita.
- [ ] Antes de subir: ejecutarla entera una vez y mirar `git status` y `git ls-files`.
- [ ] Anotar lo que no se haya probado. Release y repositorio público: solo con permiso del usuario.

## Decisiones pendientes del usuario
- Más adelante: descargar ffmpeg para los vídeos (BtbN/FFmpeg-Builds en GitHub, 163 MB).
- Más adelante: qué consola usar en H3 y H6.

## Builds
| Fecha | VPK (SHA-256) | RAM pico | VRAM pico | Audio | Núcleos 0/1/2/3 | fps | Relojes | Dónde se vio |
|---|---|---|---|---|---|---|---|---|
| 29-12-2026 | niveles (jugar `5f5bcb2b…`, pruebas `faf099df…`) | 158 MiB libres de usuario | 100 de 112 MiB (12 libres) | 0,31–0,73 ms | audio en el 2; resto sin medir | **59,9 en 1-6 y 8-11; 7: 59,1 en un tramo** | 444/222 (sin overclock) | Vita 75 |
| 28-12-2026 | sangre nativa (jugar `4d7aabd9…`, pruebas `89f6eb42…`) | 158 MiB libres de usuario | 100 de 112 MiB (12 libres) | 0,31–0,50 ms | audio en el 2; resto sin medir | **59,9 en tutorial y sangre** | 444/222 (sin overclock) | Vita 75 |
| 28-12-2026 | pruebas, efectos por recuadro (jugar `cd4c0c4d…`, pruebas `ddddbb4d…`) | 158 MiB libres de usuario | 100 de 112 MiB (12 libres) | 0,31 ms | audio en el 2; resto sin medir | **60 quieto; 55,8 al golpear** | 444/222 (sin overclock) | Vita 75 |
| 28-12-2026 | pruebas `62546789…` (datos reducidos) | 158 MiB libres de usuario | 100 de 112 MiB (12 libres) | 0,31–0,47 ms | audio en el 2; resto sin medir | **54,4 en el Prólogo** | 444/222 (sin overclock) | Vita 75 |
| 28-12-2026 | jugar `d3b7b6bf…`, pruebas `62546789…` | ~217 MiB reservados (sin medir) | 70 MiB en imágenes, 100 reservados | 0,14–0,28 ms en Vita3K | audio en el 2; resto sin medir | 60 en Vita3K, no vale para la Vita | — | Vita3K: Prólogo con sonido |
| 28-12-2026 | jugar `29c3a789…`, pruebas `7154a7ec…` | ~185 MiB reservados (sin medir) | 70 MiB en imágenes, 100 reservados | mudo | sin medir | 60 en Vita3K, no vale para la Vita | — | Vita3K: menú y Prólogo |

## Cambios respecto al original
- Imágenes a 256 colores (calidad 38–54 dB): diferencia leve de tono. Se apaga convirtiendo con `--raw`, pero no cabe en la Vita.
- Dibujo a 960×544 en vez de 1280×720.
- Música en ADPCM (126 MiB en la tarjeta en total; sin comprimir ~450). Se apaga con `pack_sound.py --raw`.
- Sonido: no se hace el ecualizador suave que el original pone a los efectos; su volumen medido sí se respeta.
- Los bordes de imagen repiten el último píxel (antes mezclaban con transparente). Sin cambio visible.

Cada recorte se anota aquí con la forma de apagarlo.

## Release 1.0 (29-12-2026)
Solo herramientas: el VPK lleva código traducido y no puede ser público. El usuario da por cerrados los tramos por debajo de 60 (niveles 7, 10 y 11). Sin probar: mapas 12-16, puntos de control, sonido de oído, L y R.
