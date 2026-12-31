@echo off
rem === MERIDIAN release preflight (builds only; never flashes) =============
cd /d "%~dp0"

call "%~dp0tools\ensure_pio.bat"
if errorlevel 1 goto err

"%PIO_PY%" tools\preflight.py
if errorlevel 1 goto err

echo.
echo PREFLIGHT OK - both firmware images are ready. Nothing was flashed.
pause
exit /b 0

:err
echo.
echo PREFLIGHT FAILED - do not flash; see messages above.
pause
exit /b 1
