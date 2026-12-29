@echo off
chcp 65001 >nul
cd /d "%~dp0"
where py >nul 2>nul && (py -3 tools\convertir.py) || (python tools\convertir.py)
echo.
pause
