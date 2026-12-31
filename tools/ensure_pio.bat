@echo off
rem Find Python 3.10-3.13 and make sure PlatformIO is importable.
rem On success: PIO_PY is the python executable (quoted-safe path, no args).
rem
rem Callers:
rem   call "%~dp0tools\ensure_pio.bat"     (project root)
rem   call "%~dp0..\tools\ensure_pio.bat"  (translator/)

set "PIO_PY="
set "PATH=%LocalAppData%\Programs\Python\Launcher;%LocalAppData%\Programs\Python\Python312;%LocalAppData%\Programs\Python\Python312\Scripts;%LocalAppData%\Programs\Python\Python313;%LocalAppData%\Programs\Python\Python313\Scripts;%PATH%"

call :try_py 3.12
if defined PIO_PY goto :have_py
call :try_py 3.11
if defined PIO_PY goto :have_py
call :try_py 3.10
if defined PIO_PY goto :have_py
call :try_py 3.13
if defined PIO_PY goto :have_py

if exist "%LocalAppData%\Programs\Python\Python312\python.exe" set "PIO_PY=%LocalAppData%\Programs\Python\Python312\python.exe" & goto :have_py
if exist "%LocalAppData%\Programs\Python\Python311\python.exe" set "PIO_PY=%LocalAppData%\Programs\Python\Python311\python.exe" & goto :have_py
if exist "%LocalAppData%\Programs\Python\Python310\python.exe" set "PIO_PY=%LocalAppData%\Programs\Python\Python310\python.exe" & goto :have_py

where python >nul 2>&1
if not errorlevel 1 (
    python -c "import sys; raise SystemExit(0 if (3,10) <= sys.version_info[:2] <= (3,13) else 1)" >nul 2>&1
    if not errorlevel 1 (
        for /f "delims=" %%i in ('python -c "import sys; print(sys.executable)"') do set "PIO_PY=%%i"
    )
)
if defined PIO_PY goto :have_py

echo.
echo Python 3.10-3.13 not found. Install Python 3.12 from python.org, then:
echo    py -3.12 -m pip install --user platformio
echo PlatformIO's build system does not support Python 3.14.
exit /b 1

:have_py
"%PIO_PY%" -m platformio --version >nul 2>&1
if errorlevel 1 (
    echo PlatformIO not found. Installing...
    "%PIO_PY%" -m pip install --user platformio
    if errorlevel 1 (
        echo.
        echo Failed to install PlatformIO. Try:
        echo    "%PIO_PY%" -m pip install --user platformio
        exit /b 1
    )
)
exit /b 0

:try_py
where py >nul 2>&1
if errorlevel 1 exit /b 0
py -%1 -c "pass" >nul 2>&1
if errorlevel 1 exit /b 0
for /f "delims=" %%i in ('py -%1 -c "import sys; print(sys.executable)"') do set "PIO_PY=%%i"
exit /b 0
