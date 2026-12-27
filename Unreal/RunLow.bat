@echo off
rem Place next to the packaged GTA_Lipetsk.exe (or pass the executable path).
set "GAME=%~1"
if "%GAME%"=="" set "GAME=%~dp0GTA_Lipetsk.exe"
if not exist "%GAME%" (echo Packaged executable not found. Build in Unreal first. & exit /b 1)
start "GTA Lipetsk Low" "%GAME%" -d3d11 -preferAMD -windowed -ResX=1280 -ResY=720 -ExecCmds="t.MaxFPS 30,r.ScreenPercentage 65,sg.ShadowQuality 0,sg.PostProcessQuality 0,sg.EffectsQuality 0"
