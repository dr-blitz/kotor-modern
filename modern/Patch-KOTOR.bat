@echo off
setlocal EnableExtensions
title kotor-modern-patcher
color 0F

set "HERE=%~dp0"
set "PATCHER=%HERE%install-steam-patcher.ps1"
set "ENGINE=%HERE%engine.exe"
set "POWERSHELL=powershell.exe"

if not exist "%PATCHER%" goto missing
if not exist "%ENGINE%" goto missing
where powershell.exe >nul 2>&1
if errorlevel 1 goto nops

:menu
cls
echo.
echo   kotor-modern-patcher - Windows x64
echo   github.com/dr-blitz/kotor-modern
echo.
echo   Patches a retail Steam or GOG copy of Star Wars: Knights of the Old Republic 1 or 2
echo   with the 64-bit modern engine. The original executable is backed up first and can be
echo   put back at any time.
echo.
echo   1. Install / patch KOTOR 1 or 2 (finds Steam and GOG installs)
echo   2. Check patch status
echo   3. Restore the vanilla game
echo   4. Dry-run preview (no changes)
echo   Q. Quit
echo.
set "CHOICE="
set /p "CHOICE=Type a number and press Enter: "
if not defined CHOICE goto end
if /i "%CHOICE%"=="Q" goto end
if "%CHOICE%"=="1" goto install
if "%CHOICE%"=="2" goto status
if "%CHOICE%"=="3" goto uninstall
if "%CHOICE%"=="4" goto preview
goto menu

:install
set "ACTION=Install / patch"
set "ARGS="
goto ask

:status
set "ACTION=Check patch status"
set "ARGS=-Status"
goto ask

:uninstall
set "ACTION=Restore the vanilla game"
set "ARGS=-Uninstall"
goto ask

:preview
set "ACTION=Dry-run preview"
set "ARGS=-DryRun"
goto ask

:ask
cls
echo.
echo   %ACTION%
echo.
echo   Press Enter to find the game automatically, or type the game folder
echo   (the one that holds chitin.key) and press Enter.
echo.
set "GAMEPATH="
set /p "GAMEPATH=Game folder: "
set "PATHARG="
if not defined GAMEPATH goto run
set "GAMEPATH=%GAMEPATH:"=%"
if "%GAMEPATH:~-1%"=="\" set "GAMEPATH=%GAMEPATH:~0,-1%"
set PATHARG=-GamePath "%GAMEPATH%"

:run
echo.
echo   Running install-steam-patcher.ps1 %ARGS% %PATHARG%
echo.
"%POWERSHELL%" -NoProfile -ExecutionPolicy Bypass -File "%PATCHER%" %ARGS% %PATHARG%
set "CODE=%ERRORLEVEL%"
echo.
if "%CODE%"=="0" echo   Finished.
if not "%CODE%"=="0" echo   Exit code %CODE% - read the lines above.
echo.
pause
goto menu

:missing
cls
echo.
echo   Patch-KOTOR.bat must stay in the same folder as install-steam-patcher.ps1 and
echo   engine.exe. Extract the whole zip to a folder of its own and run it from there.
echo.
pause
goto end

:nops
cls
echo.
echo   Windows PowerShell was not found on PATH. On Windows 10 and 11 it ships with
echo   the system; check that the Windows PowerShell feature is not removed.
echo.
pause

:end
endlocal
exit /b 0
