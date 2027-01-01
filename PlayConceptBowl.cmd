@echo off
set "UE-LocalDataCachePath=%~dp0DerivedDataCache"
"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0CrashEscape.uproject" "/Game/Maps/CrashBowlConcept?Bots=14?Match=1?LoadoutCar=13" -game -windowed -ResX=1600 -ResY=900 "-ShaderWorkingDir=%~dp0Intermediate\Shaders" -ddc=InstalledNoZenLocalFallback
