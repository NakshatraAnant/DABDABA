@echo off
rem Builds the Android app bundle (ASTC, arm64, Vulkan) for the closed test. Shipping: pass -clientconfig=Shipping.
call "%~dp0env.bat" || exit /b %errorlevel%
call "%UAT%" BuildCookRun -project="%PROJECT%" -noP4 -platform=Android -cookflavor=ASTC -clientconfig=Development -build -cook -stage -pak -iostore -package -archive -archivedirectory="%~dp0..\Build\Android" -distribution -utf8output %*
exit /b %errorlevel%
