@echo off
rem Cross-compiles and stages the Linux dedicated server (needs the Linux cross-compile toolchain for this engine version).
call "%~dp0env.bat" || exit /b %errorlevel%
call "%UAT%" BuildCookRun -project="%PROJECT%" -noP4 -server -serverplatform=Linux -noclient -build -cook -stage -pak -iostore -package -archive -archivedirectory="%~dp0..\Build\LinuxServer" -serverconfig=Development -utf8output %*
exit /b %errorlevel%
