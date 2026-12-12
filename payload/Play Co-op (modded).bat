@echo off
rem Starts FFB Co-op with the mods enabled in Mewtator, in the same order,
rem plus "Co-op Compat", which lets FurnitureSale, QuickCleanup, Collar Menu
rem Extender and Solo Leveling run with FFB Co-op. Without that folder those
rem four are skipped. Combat Speed+ is always skipped.
rem Both players need the same mod folders in the same order.
setlocal DisableDelayedExpansion
cd /d "%~dp0"
set "LIST=%~dp0Mewtator\mods\mewtator_dll_manifest.txt"
set "MODS="
if exist "%LIST%" copy /y "%LIST%" "%LIST%.solo" >nul
type nul > "%LIST%"
set "COMPAT=%~dp0Mewtator\mods\Co-op Compat"
set "MEWCOOP_COMPAT="
if exist "%COMPAT%\CoopCompat.dll" if exist "%COMPAT%\CoopCompatEnd.dll" set "MEWCOOP_COMPAT=1"
rem CoopCompat.dll must load first and CoopCompatEnd.dll last.
if defined MEWCOOP_COMPAT set MODS="%COMPAT%"
if defined MEWCOOP_COMPAT >>"%LIST%" echo %COMPAT%\CoopCompat.dll
for /f "usebackq delims=" %%M in ("Mewtator\mods\modlist.txt") do call :add "%%M"
if defined MEWCOOP_COMPAT >>"%LIST%" echo %COMPAT%\CoopCompatEnd.dll
set "SteamAppId=686060"
set "SteamGameId=686060"
"FFB Co-op\mewcoop_loader.exe" "%~dp0Mewgenics.exe" -modpaths %MODS%
set "RC=%errorlevel%"
rem The DLLs are loaded by now: put the solo DLL list back.
if exist "%LIST%.solo" move /y "%LIST%.solo" "%LIST%" >nul
if not "%RC%"=="0" pause
exit /b %RC%

:add
if /i "%~1"=="Co-op Compat" exit /b
if /i "%~1"=="Combat Speed+" exit /b
if defined MEWCOOP_COMPAT goto :addok
if /i "%~1"=="FurnitureSale" exit /b
if /i "%~1"=="QuickCleanup" exit /b
if /i "%~1"=="Collar Menu Extender" exit /b
if /i "%~1"=="Solo Leveling" exit /b
:addok
set MODS=%MODS% "%~dp0Mewtator\mods\%~1"
for %%D in ("%~dp0Mewtator\mods\%~1\*.dll") do >>"%LIST%" echo %%~fD
exit /b
