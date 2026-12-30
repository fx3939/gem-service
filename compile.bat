@echo off
setlocal
rem Run from an "x64 Native Tools Command Prompt for VS", or set VCVARS first.
if defined VCVARS call "%VCVARS%" >nul
where cl >nul 2>nul
if errorlevel 1 (
  echo [compile] cl.exe is not in PATH. Open an "x64 Native Tools Command Prompt for VS" or set VCVARS.
  exit /b 1
)

if not exist obj mkdir obj

set "SRCS=src\codec\item.cpp src\codec\encoder.cpp src\codec\decoder.cpp src\core\timer.cpp src\core\dispatcher.cpp src\core\transaction.cpp src\gem\variable.cpp src\gem\report.cpp src\gem\alarm.cpp src\gem\equipment.cpp src\transport\frame.cpp src\transport\server.cpp"

echo === compiling secs-tests ===
cl /nologo /std:c++20 /EHsc /W4 /permissive- /utf-8 /I src ^
   /Foobj\ /Feobj\secs-tests.exe ^
   tests\test_main.cpp tests\test_frame.cpp tests\test_codec.cpp tests\test_parse.cpp ^
   tests\test_timer.cpp tests\test_dispatcher.cpp tests\test_transaction.cpp ^
   tests\test_variable.cpp tests\test_gem_state.cpp tests\test_gem_handlers.cpp tests\test_gem_event.cpp tests\test_gem_command.cpp tests\test_gem_alarm.cpp tests\test_gem_ec.cpp %SRCS% ^
   /link ws2_32.lib
if errorlevel 1 (echo COMPILE FAILED & exit /b 1)

echo === compiling gem-service ===
cl /nologo /std:c++20 /EHsc /W4 /permissive- /utf-8 /I src ^
   /Foobj\ /Feobj\gem-service.exe ^
   src\main.cpp %SRCS% ^
   /link ws2_32.lib
if errorlevel 1 (echo COMPILE FAILED & exit /b 1)

echo === compiling host_sim ===
cl /nologo /std:c++20 /EHsc /W4 /permissive- /utf-8 /I src ^
   /Foobj\ /Feobj\host_sim.exe ^
   tools\host_sim.cpp %SRCS% ^
   /link ws2_32.lib
if errorlevel 1 (echo COMPILE FAILED & exit /b 1)

echo === OK ===
dir obj\*.exe
