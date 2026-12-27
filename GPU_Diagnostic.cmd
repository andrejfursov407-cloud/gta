@echo off
start "" /wait /D "%~dp0" "%~dp0GTA_Lipetsk.exe" --gpu-test --screenshots
echo Diagnostic log: "%~dp0gta-gpu-diagnostics.txt"
pause
