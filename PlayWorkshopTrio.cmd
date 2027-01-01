@echo off
set "UE-LocalDataCachePath=%~dp0DerivedDataCache"
"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0CrashEscape.uproject" "/Game/Maps/MountainWorkshop?Trio=1?Bots=5?Match=1" -game -windowed -ResX=1600 -ResY=900 "-ShaderWorkingDir=%~dp0Intermediate\Shaders" -ddc=InstalledNoZenLocalFallback
