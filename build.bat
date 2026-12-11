@echo off
rem Builds wrapper\build\winmm\Release\winmm.dll (32-bit) and the language launcher Tarzan.exe, and copies them, with
rem the default TarzanRevived.ini, into game\ (made by python tools\build.py): the DLL into game\it\ and game\en\.
rem Needs Visual Studio 2022 with the C++ desktop tools.
setlocal
set "CMAKE=%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set CMAKE=cmake
cd /d "%~dp0"
if not exist wrapper\build\CMakeCache.txt (
    "%CMAKE%" -S wrapper -B wrapper\build -A Win32 || exit /b 1
)
"%CMAKE%" --build wrapper\build --config Release -- /m /v:minimal || exit /b 1
set BUILT=
for %%L in (it en) do (
    if exist game\%%L\TARZAN.EXE (
        copy /y wrapper\build\winmm\Release\winmm.dll game\%%L\ >nul
        echo game\%%L\winmm.dll updated
        set BUILT=1
    )
)
if defined BUILT (
    copy /y wrapper\build\launcher\Release\Tarzan.exe game\ >nul
    if not exist game\TarzanRevived.ini copy /y wrapper\TarzanRevived.ini game\ >nul
) else (
    echo game\ not built yet: run python tools\build.py
)
