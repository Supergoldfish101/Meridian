@echo off
rem === MERIDIAN translator — compile + flash over USB ======================
rem Connect the ESP32-C3 SuperMini via USB-C first.
cd /d "%~dp0"

call "%~dp0..\tools\ensure_pio.bat"
if errorlevel 1 goto err

echo Building and uploading translator over USB...
"%PIO_PY%" -m platformio run -t upload
if errorlevel 1 goto err

echo.
echo FLASHED. If unconfigured, join "MERIDIAN-HEAD" with password "meridian"
echo (browse to http://192.168.4.1). Pair it to the garage at rotor.local
pause
exit /b 0

:err
echo.
echo FLASH FAILED - is the ESP32-C3 plugged in? See messages above.
pause
exit /b 1
