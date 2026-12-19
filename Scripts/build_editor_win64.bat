@echo off
rem Compiles the Win64 editor target (all modules, including DabdabaEditor).
call "%~dp0env.bat" || exit /b %errorlevel%
call "%UBT%" DabdabaEditor Win64 Development -Project="%PROJECT%" -WaitMutex -NoHotReload %*
exit /b %errorlevel%
