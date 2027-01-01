@echo off
setlocal
cd /d "%~dp0"
if not exist out mkdir out
cd out
where cl >nul 2>nul
if not errorlevel 1 goto msvc
where gcc >nul 2>nul
if errorlevel 1 goto no_compiler
where g++ >nul 2>nul
if errorlevel 1 goto no_compiler
goto mingw

:msvc
cl /nologo /utf-8 /O2 /MT /DCJSON_HIDE_SYMBOLS /c ..\src\cJSON.c || exit /b 1
cl /nologo /utf-8 /std:c++17 /O2 /MT /EHsc /DCJSON_HIDE_SYMBOLS /LD ..\src\plugin.cpp cJSON.obj shell32.lib /Fe:CodexMonitor.dll || exit /b 1
cl /nologo /utf-8 /std:c++17 /O2 /MT /EHsc /DCJSON_HIDE_SYMBOLS ..\src\test.cpp cJSON.obj /Fe:QuotaTest.exe || exit /b 1
cl /nologo /utf-8 /std:c++17 /O2 /MT /EHsc /DCJSON_HIDE_SYMBOLS ..\src\monitor_test.cpp cJSON.obj shell32.lib /Fe:MonitorTest.exe || exit /b 1
cl /nologo /utf-8 /std:c++17 /O2 /MT /EHsc ..\src\smoke.cpp /Fe:SmokeTest.exe || exit /b 1
goto test

:mingw
gcc -O2 -DCJSON_HIDE_SYMBOLS -c ..\src\cJSON.c -o cJSON.o || exit /b 1
g++ -std=c++17 -O2 -static -s -DCJSON_HIDE_SYMBOLS -shared ..\src\plugin.cpp cJSON.o -lshell32 -o CodexMonitor.dll || exit /b 1
g++ -std=c++17 -O2 -static -s -DCJSON_HIDE_SYMBOLS ..\src\test.cpp cJSON.o -o QuotaTest.exe || exit /b 1
g++ -std=c++17 -O2 -static -s -DCJSON_HIDE_SYMBOLS ..\src\monitor_test.cpp cJSON.o -lshell32 -o MonitorTest.exe || exit /b 1
g++ -std=c++17 -O2 -static -s ..\src\smoke.cpp -o SmokeTest.exe || exit /b 1

:test
.\QuotaTest.exe || exit /b 1
.\MonitorTest.exe || exit /b 1
if not exist mock mkdir mock || exit /b 1
copy /Y SmokeTest.exe mock\codex.exe >nul || exit /b 1
.\SmokeTest.exe || exit /b 1
exit /b 0

:no_compiler
echo Use an x64 Visual Studio developer prompt or add x64 MinGW-w64 gcc and g++ to PATH.
exit /b 1
