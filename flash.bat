@echo off
rem === MERIDIAN - compile + flash over USB =================================
rem Connect the Waveshare board via USB-C first.
cd /d "%~dp0"

call "%~dp0tools\ensure_pio.bat"
if errorlevel 1 goto err

echo [1/2] Embedding web dashboard...
"%PIO_PY%" tools\embed_web.py
if errorlevel 1 goto err

echo [2/2] Building and uploading over USB...
"%PIO_PY%" -m platformio run -t upload
if errorlevel 1 goto err

echo.
echo FLASHED. If no settings are saved, join "MERIDIAN-SETUP" with password "meridian"
echo and browse to http://192.168.4.1. Saved settings survive a normal firmware upload.
pause
exit /b 0

:err
echo.
echo FLASH FAILED - see messages above.
echo Is the Waveshare plugged in over USB-C? Python 3.10-3.13 + PlatformIO are required.
pause
exit /b 1
