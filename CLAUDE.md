# They Bleed Pixels → PS Vita

Hablar en **español** y sin tecnicismos: el usuario dice qué quiere y qué ve; la ingeniería la hace la IA.
Leer primero [docs/CHECKPOINT.md](docs/CHECKPOINT.md) y [docs/ROADMAP.md](docs/ROADMAP.md). Traducción: [docs/TRADUCCION.md](docs/TRADUCCION.md). Cifras, riesgos y ruta: [docs/VIABILIDAD.md](docs/VIABILIDAD.md).

## Reglas comunes
- **Reglas básicas (mandan):** [20_REGLAS_BASICAS.md](https://github.com/Botarguirix/VitaComun4Claude/blob/main/conocimiento/20_REGLAS_BASICAS.md).
- La copia local `../_VitaComun` está atrasada (28-12-2026): le faltan las guías 20–23, 25–29 y 31–33. Leerlas en GitHub. No actualizar ni mezclar esa carpeta sin permiso: tiene archivos propios de este PC.
- Rutas de este PC, consolas de prueba y otros datos locales: `CLAUDE.local.md` (no se sube).
- Al terminar algo útil para otros ports, añadirlo a `_VitaComun` sin cambiar lo que escribieron otros.

## Lo que pidió el usuario para este port
- **Prioridad: jugabilidad y 60 fps fijos.** Ante la duda, siempre 60 fps. Se pueden recortar efectos y partículas; nunca controles, daño, choques ni ritmo.
- **Primero completo al 100 % en Vita3K**, después en la consola. Vita3K no demuestra velocidad: eso solo se mide en la Vita.
- **Vita3K propio de este proyecto:** `work/vita3k/` (`emu/`, `fs/`, `config.yml` con su `pref-path`). Nunca usar ni tocar el de otro proyecto. Cerrar solo el proceso que se abrió.
- **Controles adaptados a la Vita** (límites y ventajas); propuesta en VIABILIDAD.
- Relojes 500/222 MHz: los sube el usuario. Recordar en cada build que es overclock y que da calor y desgaste. Anotar siempre con qué relojes se midió.

## Siempre
- Pico < 381 MiB de RAM y < 112 MiB de VRAM; audio < 1 ms por frame. Informarlo en cada build, con la carga de cada núcleo.
- Nada es «funciona» hasta verlo en la Vita. Tras cada build: instalar, capturar y contar en una o dos frases qué se ve y si cumple.
- Ante un fallo: diagnóstico, arreglo y volver a probar, en ese orden.
- Registros de rendimiento y error con `[CPU-bound]`, `[GPU-bound]`, `[VMEM-bound]`, `[RAM-bound]` o `[bandwidth-bound]` y la causa.
- **Al cerrar cada hito** se hace commit y se sube al repositorio **privado** (lo pidió el usuario el 28-12-2026). Hacerlo público o sacar una release: preguntar siempre.
- **Preguntar antes de** cualquier otro commit, push o release, de cada descarga (nombre, origen, tamaño) y de tocar `ur0:tai/config.txt`.
- No tocar otros proyectos: solo leerlos.
- Dos VPK por build: el de jugar y el de pruebas (guía 29). `docs/CHECKPOINT.md` al cerrar cada paso (guía 28).

## Consolas
1. `bash ../VitaTurnos/turnos.sh estado`. Si no se puede consultar GitHub, no usar ninguna.
2. Pedir permiso al usuario diciendo cuál, tomar el turno allí y también con `vita_reserva.sh`.
3. Comprobar con `system snapshot` que no hay otra app abierta. Un solo cliente por consola.
4. Al terminar: cerrar el juego, quitar archivos de prueba y soltar los dos turnos.

## Juego
- Copia legal de Steam, App ID 211260, build 19191019. Huella y comprobación en VIABILIDAD.
- Original (solo lectura): `C:\Program Files (x86)\Steam\steamapps\common\they bleed pixels`.
- No tocar la carpeta con números que hay dentro: es la partida guardada del usuario.
- Programa nativo de Windows de 32 bits (C/C++, sin motor comercial) con OpenGL, SDL2 y FMOD Studio 1.10.18. **No es XNA.**

## Qué no sale de este PC
- Datos, sonido, vídeos, textos y código traducido del juego: solo en `work/` y `build/` (ignorados por git).
- El VPK lleva código traducido, así que es **personal**. En una release solo va el convertidor (guía 30).
- Ni rutas personales, ni direcciones de consolas, ni correos en el repositorio.
