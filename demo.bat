@echo off
rem === MERIDIAN - demo mode (no hardware needed) ============================
rem Serves the dashboard locally with a simulated rotator and opens it.
cd /d "%~dp0web"
start "MERIDIAN demo server" /min python -m http.server 8123
timeout /t 1 /nobreak >nul
start "" "http://localhost:8123/?sim=1"
echo Demo opened at http://localhost:8123/?sim=1
echo A minimized window "MERIDIAN demo server" keeps it running - close it to stop.
timeout /t 4 >nul
exit /b 0
