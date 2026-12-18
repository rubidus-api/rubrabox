@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion

:: The version is semantic and lives in VER.txt (vMAJOR.MINOR.PATCH); bump it
:: there when cutting a release. The build stamp is the moment this build was
:: made, shown in the About window. wmic is removed from current Windows 11
:: builds, so the timestamp comes from PowerShell.
set /p VERSION_STRING=<VER.txt
set VER_CORE=!VERSION_STRING:v=!
for /f "tokens=1-3 delims=." %%a in ("!VER_CORE!") do (
    set VER_MAJOR=%%a
    set VER_MINOR=%%b
    set VER_PATCH=%%c
)
for /f "delims=" %%I in ('powershell -NoProfile -Command "Get-Date -Format 'yyyy-MM-dd HH:mm'"') do set BUILD_STAMP=%%I

:: MSYS2 Build Script for rubrabox
:: Requirements: MSYS2 with mingw-w64-x86_64-gcc installed
:: Sources live in src\; Makefile offers the same builds non-interactively.

:: Common Warning Flags for robust error detection
set WARNING_FLAGS=-Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wdouble-promotion -Wconversion -Wlogical-op -Wno-unused-parameter -Wno-overlength-strings

:: Non-interactive usage: build.bat debug ^| release ^| test
:: (skips the menu, does not auto-start the exe, and exits with the build result)
set NONINTERACTIVE=
set choice=
if /i "%~1"=="debug" set choice=1
if /i "%~1"=="release" set choice=2
if /i "%~1"=="test" set choice=3
if defined choice (
    set NONINTERACTIVE=1
    goto dispatch
)

:menu
echo ========================================
echo RubraBox MSYS2 Build
echo ========================================
echo 1. Debug Build   (Warnings, Symbols, No Opt)
echo 2. Release Build (Warnings, Optimized, Stripped)
echo 3. Run Tests
echo 4. Exit
echo.

set /p choice="Select build mode (1, 2, 3, or 4): "

:dispatch
if "%choice%"=="1" (
    set FLAGS=%WARNING_FLAGS% -g -O0 -DDEBUG
    set MODE=Debug
) else if "%choice%"=="2" (
    set FLAGS=%WARNING_FLAGS% -O3 -flto=auto -s -DNDEBUG
    set MODE=Release
) else if "%choice%"=="3" (
    goto run_tests
) else if "%choice%"=="4" (
    echo Exiting...
    exit /b 0
) else (
    echo [Error] Invalid choice.
    goto menu
)

echo.
echo Closing existing rubrabox instance if running...
taskkill /f /im rubrabox.exe >nul 2>&1

echo Building rubrabox [%MODE%] [Version !VERSION_STRING!] using GCC...

:: Generate rbx_about_text.h from src\help.md (scripts\gen_about.py mirrors this for non-Windows hosts)
echo Generating About text from src\help.md...
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\gen_about.ps1

:: Using standard MinGW-w64 GCC command
windres src\rubrabox.rc -O coff -o rubrabox_res.o -DRBX_RC_VER_MAJOR=!VER_MAJOR! -DRBX_RC_VER_MINOR=!VER_MINOR! -DRBX_RC_VER_PATCH=!VER_PATCH! -DRBX_RC_VER_MINOR_STR=!VER_MINOR! -DRBX_RC_VER_PATCH_STR=!VER_PATCH!
gcc src\rubrabox.c src\rbx_globals.c src\rbx_utils.c src\rbx_audio.c src\rbx_display.c src\rbx_wmi.c src\rbx_hpkeys.c src\rbx_recbak.c src\rbx_recdev.c src\rbx_glyph.c src\rbx_shell.c src\rbx_sysinfo.c src\rbx_config.c src\rbx_calc.c src\rbx_timefmt.c src\monmon_calc.c src\rbx_clock.c src\rbx_command.c src\rbx_values.c src\rbx_options.c src\rbx_keys.c src\rbx_tabs.c src\rbx_caphook.c src\widgets\rbx_floater.c src\widgets\rbx_taskbox.c src\widgets\rbx_toolbar.c src\widgets\rbx_taskbox_menus.c src\widgets\rbx_window_list.c src\widgets\rbx_monitor.c src\widgets\rbx_commandbox.c src\widgets\rbx_note.c src\widgets\rbx_clip.c src\widgets\rbx_settings.c src\widgets\rbx_tabbox.c src\widgets\rbx_avbox.c src\widgets\rbx_hilite.c src\widgets\rbx_about.c rubrabox_res.o -o rubrabox.exe %FLAGS% -Wno-overlength-strings -DRBX_VERSION_W=L\"!VERSION_STRING!\" "-DRBX_BUILD_STAMP_W=L\"!BUILD_STAMP!\"" -lgdi32 -luser32 -lcomctl32 -ldwmapi -ladvapi32 -mwindows -municode -lshell32 -lole32 -loleaut32 -luuid -lpsapi -lpdh -lpathcch -lshlwapi -static -lshcore -lpropsys -limm32 -lcomdlg32 -lsetupapi -lcfgmgr32
set BUILD_RESULT=%errorlevel%
if exist rubrabox_res.o del rubrabox_res.o
:: The Monitor Monitoring Tool (R1.26), a program of its own beside rubrabox.exe
if %BUILD_RESULT% equ 0 (
    taskkill /f /im monmon.exe >nul 2>&1
    windres src\monmon.rc -O coff -o monmon_res.o -DRBX_RC_VER_MAJOR=!VER_MAJOR! -DRBX_RC_VER_MINOR=!VER_MINOR! -DRBX_RC_VER_PATCH=!VER_PATCH! -DRBX_RC_VER_MINOR_STR=!VER_MINOR! -DRBX_RC_VER_PATCH_STR=!VER_PATCH!
    gcc src\monmon.c src\monmon_calc.c monmon_res.o -o monmon.exe %FLAGS% -mwindows -municode -static -lgdi32 -luser32
    set BUILD_RESULT=!errorlevel!
    if exist monmon_res.o del monmon_res.o
)

if %BUILD_RESULT% equ 0 (
    echo.
    echo [Success] rubrabox.exe and monmon.exe [%MODE%] have been created!
    if not defined NONINTERACTIVE (
        echo Starting rubrabox...
        start rubrabox.exe
    )
) else (
    echo.
    echo [Error] Build failed. Make sure GCC is in your PATH ^(MSYS2 MinGW64^).
)

if defined NONINTERACTIVE exit /b %BUILD_RESULT%
pause
goto menu

:run_tests
echo.
echo Running Tests in test\ directory...
if not exist test\bin mkdir test\bin
set TEST_FAILED=0
for %%f in (test\*.c) do (
    echo Compiling %%f...
    gcc -I. %%f -o test\bin\%%~nf.exe %WARNING_FLAGS% -Wno-overlength-strings -lgdi32 -luser32 -lcomctl32 -ldwmapi -ladvapi32 -lshell32 -lole32 -loleaut32 -luuid -lpsapi -lpathcch -lshlwapi -lshcore -lpropsys -limm32
    if !errorlevel! neq 0 (
        echo [Error] Failed to compile %%f
        set TEST_FAILED=1
    ) else (
        echo Running test\bin\%%~nf.exe...
        test\bin\%%~nf.exe
        if !errorlevel! neq 0 (
            echo [Failed] %%f returned !errorlevel!
            set TEST_FAILED=1
        ) else (
            echo [Passed] %%f
        )
    )
)
if !TEST_FAILED! equ 0 (
    echo.
    echo [All Tests Passed]
) else (
    echo.
    echo [Some Tests Failed]
)
if defined NONINTERACTIVE exit /b !TEST_FAILED!
pause
goto menu
