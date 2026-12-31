@echo off
rem === MERIDIAN - compile firmware =========================================
rem Embeds web\index.html into the firmware, then builds with PlatformIO.
rem Output: .pio\build\waveshare-relay6ch\firmware.bin
cd /d "%~dp0"

call "%~dp0tools\ensure_pio.bat"
if errorlevel 1 goto err

echo [1/2] Embedding web dashboard...
"%PIO_PY%" tools\embed_web.py
if errorlevel 1 goto err

echo [2/2] Compiling firmware with PlatformIO...
"%PIO_PY%" -m platformio run
if errorlevel 1 goto err

echo.
echo BUILD OK - firmware: .pio\build\waveshare-relay6ch\firmware.bin
echo Flash it over USB with flash.bat, or upload the .bin via the
echo dashboard: Settings - System - Firmware update.
pause
exit /b 0

:err
echo.
echo BUILD FAILED - see messages above.
pause
exit /b 1
