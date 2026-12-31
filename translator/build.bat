@echo off
rem === MERIDIAN translator — compile shack-head firmware ===================
cd /d "%~dp0"

call "%~dp0..\tools\ensure_pio.bat"
if errorlevel 1 goto err

echo Compiling translator firmware with PlatformIO...
"%PIO_PY%" -m platformio run
if errorlevel 1 goto err

echo.
echo BUILD OK - firmware: .pio\build\shack-head\firmware.bin
echo Flash it over USB with flash.bat
pause
exit /b 0

:err
echo.
echo BUILD FAILED - see messages above.
pause
exit /b 1
