@echo off
rem Shared settings for the Windows build scripts. Override UE_ROOT if Unreal Engine is installed elsewhere.
if "%UE_ROOT%"=="" set "UE_ROOT=C:\Program Files\Epic Games\UE_5.8"
set "PROJECT=%~dp0..\Game\Dabdaba.uproject"
set "UAT=%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat"
set "UBT=%UE_ROOT%\Engine\Build\BatchFiles\Build.bat"
set "EDITOR_CMD=%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if not exist "%UBT%" (
  echo Unreal Engine not found at "%UE_ROOT%". Set UE_ROOT to your engine folder.
  exit /b 2
)
