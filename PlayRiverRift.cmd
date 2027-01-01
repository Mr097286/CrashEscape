@echo off
setlocal
set "UE-LocalDataCachePath=%~dp0DerivedDataCache"
"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0CrashEscape.uproject" "/Game/Maps/FoundryPass?Match=1?Bots=14?River=1?game=/Script/CrashEscape.CRFoundryGameMode" -game -windowed -ResX=1600 -ResY=900 "-ShaderWorkingDir=%~dp0Intermediate\Shaders" -ddc=InstalledNoZenLocalFallback
endlocal
