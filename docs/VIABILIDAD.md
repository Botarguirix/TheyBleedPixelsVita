# Viabilidad: They Bleed Pixels en PS Vita

Fecha: 28-12-2026. Todo sale de leer los archivos del juego en el PC. **No se ha ejecutado ni medido nada en Vita3K ni en una Vita.**
Leyenda: 📏 medido en los archivos · 🔎 deducido leyendo el programa, sin ejecutarlo · ⚠️ estimación.

## Copia del juego
| Dato | Valor |
|---|---|
| Tienda | Steam, App ID 211260, build 19191019, depósito 211261 |
| Versión | El programa no declara número; compilado el 10-07-2025 |
| `They Bleed Pixels PC.exe` | 1 153 536 bytes, SHA-256 `59c1be46135ef47f9ebbc87f78b2a3145c1ce9cda4ef4742d8745afb0812b478` |
| `steam_api.dll` | Firma digital de Valve válida |
| Comparación con el manifiesto de Steam | 400 archivos coinciden por SHA-1. Tamaño total idéntico: 359 773 269 bytes. `ParallaxSimpleData.bin` no se puede comparar así porque está vacío (0 bytes) y figura en el manifiesto. Los otros 27 son la partida guardada |
| Protección | Ninguna encontrada; no hay que saltarse nada |

## Qué es por dentro
| Pieza | Dato |
|---|---|
| Programa | Nativo de Windows, 32 bits. 0,67 MiB de código, unas 210 800 instrucciones, 1 074 funciones con llamada directa 📏 |
| Decimales | 19 % son instrucciones x87 (antiguas); hay que imitarlas con exactitud 📏 |
| Memoria fija | 32,4 MiB 📏 |
| Dibujo | OpenGL 1.x (piezas sueltas y listas guardadas), 73 funciones 📏. Un lienzo y un efecto final a pantalla completa 🔎 |
| Programas gráficos | 3 parejas: efectos, efectos con marco animado y vídeo 📏 |
| Resolución | 1280×720 de base 🔎 → 960×544 |
| Ritmo | Un paso de lógica por imagen, espera calculada para 16,67 ms; trae un modo propio de 30 fps 🔎 |
| Sonido | FMOD Studio 1.10.18: 125 sonidos Vorbis a 48 kHz, 90 eventos 📏 |
| Vídeos | 10 Theora de 1280×720 a 30 fps, 158 MB 📏 |
| Steam | Logros, marcadores y repeticiones |

## Presupuestos
| Recurso | Previsión | Límite |
|---|---|---|
| VRAM en un nivel | ~50 MiB de imágenes sin comprimir (38,1 comunes + ~5,8 del nivel + hasta 6,5 de fondo) más pantalla y lienzos ⚠️ | 112 MiB |
| VRAM en menús | La hoja mayor ocupa 35,5 MiB; toda la carpeta de pantallas, 371,6 por idioma: cargar por pantalla y comprimir | 112 MiB |
| RAM | 150–200 MiB ⚠️ (32,4 fijos, 17,2 de efectos de sonido, código, datos y colchón) | 381 MiB |
| CPU | Sin medir. Referencia: el port de Touhou 12.3, del mismo tipo y bastante mayor, documenta 60 fps en Vita real | 16,67 ms |
| GPU | El efecto final a pantalla completa es lo más caro | 16,67 ms |
| Audio | Efectos ya descomprimidos y música leída poco a poco en otro núcleo | 1 ms por frame |

## Caminos
| Camino | Trabajo | Riesgo | 60 fps |
|---|---|---|---|
| **A. Traducir el programa original a código de Vita** | Medio | Bajo-medio | Probable ⚠️ |
| B. Rehacer el juego desde los datos | Muy alto | Alto: saltos y golpes no serían iguales | Sí |
| C. Emular Windows en la Vita | Alto | Muy alto | No |

**Recomendación: A.** Conserva saltos, golpes, enemigos y puntuación. Solo se escribe de nuevo lo que toca al sistema: dibujo, sonido, mando, archivos, vídeo y Steam.
Base: traductor de `Touhou123Vita/recomp` (licencia MIT, del mismo autor), copiado aquí sin tocar aquel proyecto.

## Ruta de dibujo: vitaGL
- El juego ya habla OpenGL y vitaGL es su equivalente en la Vita.
- vkvita no: es para juegos de Vulkan, y su licencia GPL-3.0 obligaría a más condiciones. sceGxm directo: solo si las medidas demuestran que vitaGL no llega.
- No se pasará cada pieza una a una: una capa propia juntará las piezas en envíos grandes. Las listas guardadas serán bloques ya preparados.
- Efecto final: se separará en versiones pequeñas y solo se pagará el que esté activo. `highp` para posiciones; `mediump`/`lowp` para color.

## Vídeo y audio
- Vídeos: convertirlos en el PC a H.264 + AAC, que la Vita reproduce por hardware. Hace falta ffmpeg (no instalado).
- FMOD no tiene versión pública para Vita: reproductor propio que lee el banco de sonido del usuario.

## Qué irá justo
1. **[CPU-bound]** Muchos enemigos y sangre a la vez, por los decimales antiguos.
2. **[GPU-bound]** Efecto de pantalla completa con fondos superpuestos.
3. **Sonido:** que música, bucles y variaciones suenen como el original.
4. **[VMEM-bound]** Menús y galería.

Si no llega a 60: juntar dibujos → efectos a media resolución → tope de partículas y sangre. Nunca controles, daño, choques ni ritmo.

## Controles propuestos
El juego usa dirección y dos botones, así que cabe entero.
| Vita | Acción |
|---|---|
| Cruceta o stick izquierdo | Mover (zona muerta ajustada para la Vita) |
| ✕ | Saltar |
| □ | Atacar |
| L / R | Repetidos de atacar y saltar, configurables |
| START | Pausa |
| Pantalla táctil | Menús y zoom en la galería; nunca necesaria para jugar |
| Panel trasero | Apagado, para evitar toques sin querer |

Los textos y dibujos de botones mostrarán los de la Vita.

## Qué se podrá publicar
- **Sí:** un convertidor para PC con el que cada persona genera su VPK desde su copia, más el código propio.
- **No:** el VPK terminado, porque lleva código traducido del juego; tampoco datos, música, vídeos ni textos.
- Los marcadores de Steam no funcionarán; los logros pueden ser locales.

## Documentación consultada (28-12-2026)
- Leídos: vitaGL (último cambio 18-12-2026), vkvita, psp2-tooling, DMR y CapUnlocker en GitHub; índices de VitaSDK y de wiki.henkaku.xyz.
- No se pudo leer playstationdev.wiki: pide una comprobación contra robots.
- psp2-tooling exige una consola de desarrollo o módulos de Sony: se usará vita-agent.
- DMR sube la RAM hasta 381 MiB y solo está probado en 3.65; el juego tiene que pedirla.
