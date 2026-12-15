@echo off
rem Compiles the Win64 editor target (all modules, including BharatEditor).
call "%~dp0env.bat" || exit /b %errorlevel%
call "%UBT%" BharatEditor Win64 Development -Project="%PROJECT%" -WaitMutex -NoHotReload %*
exit /b %errorlevel%
