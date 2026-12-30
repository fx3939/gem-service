@echo off
rem ---------------------------------------------------------------------------
rem  One-shot: build, start gem-service, run host_sim, stop, report.
rem
rem    run.bat            -> port 5000
rem    run.bat 5001       -> port 5001
rem
rem  Both the server and the simulator write to log files under obj\, so there is
rem  never a need to select text in a console window (which is how Ctrl+C gets
rem  pressed and the server dies).
rem ---------------------------------------------------------------------------
setlocal EnableExtensions
cd /d "%~dp0"
if defined VCVARS call "%VCVARS%" >nul

set "PORT=%~1"
if "%PORT%"=="" set "PORT=5000"

set "LOGDIR=%~dp0obj"
set "SLOG=%LOGDIR%\run-server.log"
set "HLOG=%LOGDIR%\run-host.log"
set "LAUNCH=%LOGDIR%\_srv.bat"
set "RC=1"

rem ---- 1/3 build -----------------------------------------------------------
echo === 1/3  build ===
call "%~dp0compile.bat"
if errorlevel 1 (
    echo    BUILD FAILED
    exit /b 1
)

if not exist "%LOGDIR%" mkdir "%LOGDIR%"
del /q "%SLOG%" "%HLOG%" >nul 2>&1

rem ---- 2/3 start -----------------------------------------------------------
echo.
echo === 2/3  start gem-service on port %PORT% ===

rem A tiny launcher keeps the redirection out of the nested-quote mess that
rem `start cmd /c "..."` creates. `start` without /b gives the server its own
rem console, so it cannot hold this window's output pipe open.
> "%LAUNCH%" echo @"%LOGDIR%\gem-service.exe" %PORT% ^> "%SLOG%" 2^>^&1
start "gem-service" /min cmd /c "%LAUNCH%"

set /a tries=0
:wait
set /a tries+=1
netstat -an | findstr /C:":%PORT% " | findstr /C:"LISTENING" >nul 2>&1
if not errorlevel 1 goto ready
if %tries% geq 15 goto nolisten
ping -n 2 127.0.0.1 >nul
goto wait

:nolisten
echo    gem-service never started listening on %PORT%.
echo    --- server log ---
type "%SLOG%" 2>nul
goto cleanup

:ready
echo    ready after %tries%s

rem ---- 3/3 end to end ------------------------------------------------------
echo.
echo === 3/3  host_sim ===
"%~dp0obj\host_sim.exe" %PORT% > "%HLOG%" 2>&1
set "RC=%ERRORLEVEL%"
type "%HLOG%"

rem ---- cleanup -------------------------------------------------------------
:cleanup
echo.
powershell -NoProfile -Command "Get-Process gem-service -ErrorAction SilentlyContinue | Stop-Process -Force" >nul 2>&1
del /q "%LAUNCH%" >nul 2>&1
echo === done: exit code %RC% ===
if exist "%SLOG%" echo     server log: %SLOG%
if exist "%HLOG%" echo     host log  : %HLOG%
exit /b %RC%
