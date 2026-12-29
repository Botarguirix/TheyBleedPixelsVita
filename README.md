# They Bleed Pixels para PS Vita

Port no oficial. **Aquí no hay nada del juego**: necesitas tu propia copia de Steam, y el convertidor genera el VPK y los
datos en tu PC. Lo que genera es para tu uso personal: no lo compartas. El permiso sobre el juego es de sus autores (Spooky Squid Games).

## Qué hace falta
- Windows y **They Bleed Pixels** de Steam (App ID 211260, build 19191019). Otra versión no sirve: el convertidor lo comprueba.
- [Python 3.10 o más nuevo](https://www.python.org) y `py -m pip install capstone numpy pillow`.
- [VitaSDK](https://vitasdk.org) en `C:\vitasdk`, con vitaGL, vitaShaRK, SceShaccCgExt, mathneon, taiHEN, FreeType, libpng, zlib y bzip2.
- [MSYS2](https://www.msys2.org) con `pacman -S mingw-w64-i686-gcc make`.
- [git](https://git-scm.com). El convertidor descarga el código de [vitaGL](https://github.com/Rinnegatamante/vitaGL) (preguntando
  antes) y lo compila: con la versión que trae VitaSDK los fondos y las paredes salen rotos.
- [ffmpeg](https://ffmpeg.org) en el PATH, solo si quieres los vídeos.
- Una Vita con HENkaku/Ensō, VitaShell, `libshacccg.suprx` y unos 500 MB libres.

## Cómo se usa
Doble clic en `CONVERTIR.bat`. La primera vez tarda bastante. Todo queda en `work/para_la_vita/`, con un `LEEME.txt`
que dice qué copiar a la consola.

## Estado
- Niveles 0 a 11 jugados en una PS Vita a 60 fps (un tramo del nivel 7 a 59), sin overclock.
- **Sin probar:** mapas 12 a 16, continuar desde un punto de control, el sonido de oído y los botones L y R jugando.
- El VPK que sale del convertidor limita las gotas de sangre a la vez (en los combates grandes se ven menos). No cambia
  daño, choques, puntuación ni ritmo.

## Documentación
[CHECKPOINT](docs/CHECKPOINT.md) · [ROADMAP](docs/ROADMAP.md) · [TRADUCCION](docs/TRADUCCION.md) ·
licencias de código ajeno en [licencias/](licencias/).
