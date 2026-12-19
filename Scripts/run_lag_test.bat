@echo off
rem 150 ms lag test (DECISIONS.md D-043): a dedicated server and one client on the LagTest map with packet simulation.
call "%~dp0env.bat" || exit /b %errorlevel%
set "EDITOR=%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe"
start "Dabdaba lag-test server" "%EDITOR%" "%PROJECT%" /Game/Maps/Test/LagTest -server -log -port=7777 -DabdabaAllowGuests -PktLag=75 -PktLagVariance=10 -PktLoss=1
timeout /t 10 /nobreak >nul
"%EDITOR%" "%PROJECT%" 127.0.0.1:7777 -game -windowed -resx=1280 -resy=720 -log -PktLag=75 -PktLagVariance=10 -PktLoss=1 -ExecCmds="stat net"
