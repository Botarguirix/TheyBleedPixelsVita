# They Bleed Pixels PS Vita — Roadmap

Leyenda: ✅ visto en la Vita · 🖥️ solo en PC (incluye Vita3K) · ⬜ pendiente.
Cifras y ruta: [VIABILIDAD.md](VIABILIDAD.md). Reglas: [../CLAUDE.md](../CLAUDE.md).

**Estado (28-12-2026):** el juego traducido se juega en el PC con el dibujo propio que usará la Vita: menús, tutorial y todos los capítulos cargan. Sin sonido. Nada probado en Vita3K ni en la Vita.

## Hitos
| # | Hito | Se da por hecho cuando… | Estado |
|---|---|---|---|
| H0 | Viabilidad: copia legal, motor, memoria, ruta | El informe está entregado | 🖥️ |
| H0b | Visto bueno del usuario | El usuario acepta la ruta | ✅ aceptada el 28-12-2026 |
| H1 | Traducción en el PC | El juego traducido arranca y calcula lo mismo que el original | 🖥️ |
| H2 | Dibujo en el PC | Título, menús y primer nivel se ven como el original | 🖥️ |
| H3 | Primer VPK en Vita3K propio | Llega al menú y al primer nivel | ⬜ |
| H4 | Mando, sonido, partidas y vídeos en Vita3K | Un nivel completo con todo | ⬜ |
| H5 | **Juego al 100 % en Vita3K** | Todos los niveles, dificultades, menús, galería y créditos | ⬜ |
| H6 | Arranque en la Vita | Menú y primer nivel vistos en captura | ⬜ |
| H7 | 60 fps fijos en la Vita | Medidos en todos los niveles, con memoria, audio y núcleos | ⬜ |
| H8 | Juego completo en la Vita | Jugado de principio a fin, sin cierres | ⬜ |
| H9 | Convertidor y release | Probado desde una carpeta limpia | ⬜ |

Tras H3 conviene una prueba corta en una Vita solo para medir velocidad: Vita3K no sirve para eso, y es el mayor riesgo.

## Por piezas
| Pieza | Estado |
|---|---|
| Traductor de 32 bits adaptado a este juego | 🖥️ |
| Capa de dibujo que junta piezas (vitaGL) | 🖥️ en PC; falta en la Vita |
| Abrir imágenes con poca memoria | 🖥️ |
| Comprimir las imágenes grandes para la Vita (248 → ~62 MiB) | ⬜ |
| Efectos de pantalla separados | ⬜ |
| Reproductor del banco de sonido | ⬜ |
| Vídeos en H.264 | ⬜ |
| Controles y dibujos de botones de Vita | ⬜ |
| Partidas guardadas | ⬜ |
| Logros locales | ⬜ |
| Pantalla de carga e inicial, icono y LiveArea | ⬜ |
| VPK de jugar y VPK de pruebas | ⬜ |

## Decisiones pendientes del usuario
- Más adelante: descargar ffmpeg para los vídeos (BtbN/FFmpeg-Builds en GitHub, 163 MB).
- Más adelante: qué consola usar en H3 y H6.

## Builds
| Fecha | VPK (SHA-256) | RAM pico | VRAM pico | Audio | Núcleos 0/1/2/3 | fps | Relojes | Dónde se vio |
|---|---|---|---|---|---|---|---|---|

## Cambios respecto al original
- Los bordes de imagen repiten el último píxel (antes mezclaban con transparente). Sin cambio visible.

Cada recorte se anota aquí con la forma de apagarlo.
