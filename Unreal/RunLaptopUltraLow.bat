@echo off
rem Specific profile for i3-2330M / 8GB / Radeon HD 7400M 512MB. Requires a built EXE.
set "GAME=%~1"
if "%GAME%"=="" set "GAME=%~dp0GTA_Lipetsk.exe"
if not exist "%GAME%" (echo Packaged executable not found. Build in Unreal first. & exit /b 1)
start "GTA Lipetsk Ultra Low" "%GAME%" -d3d11 -preferAMD -windowed -ResX=800 -ResY=450 -NoVSync -ExecCmds="t.MaxFPS 30,r.ScreenPercentage 60,r.Streaming.PoolSize 128,sg.ShadowQuality 0,sg.PostProcessQuality 0,sg.EffectsQuality 0,sg.FoliageQuality 0,r.ViewDistanceScale 0.6"
