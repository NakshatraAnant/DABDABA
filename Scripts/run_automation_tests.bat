@echo off
rem Runs every Dabdaba.* automation test headless and writes a JSON report to Build\TestReports.
call "%~dp0env.bat" || exit /b %errorlevel%
set "REPORT=%~dp0..\Build\TestReports"
if not exist "%REPORT%" mkdir "%REPORT%"
"%EDITOR_CMD%" "%PROJECT%" -ExecCmds="Automation RunTests Dabdaba;Quit" -TestExit="Automation Test Queue Empty" -ReportExportPath="%REPORT%" -unattended -nopause -nullrhi -nosplash -log -stdout %*
exit /b %errorlevel%
