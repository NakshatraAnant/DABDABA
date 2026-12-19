@echo off
rem Builds the Android app bundle (ASTC, arm64, Vulkan) for the closed test. Shipping: pass -clientconfig=Shipping,
rem which first checks that the release checklist, the history reviews and the photo-match scores are complete.
call "%~dp0env.bat" || exit /b %errorlevel%
echo %* | findstr /i "Shipping" >nul && (
  node "%~dp0..\Tools\DataBuild\build.mjs" --check --release || exit /b 1
)
call "%UAT%" BuildCookRun -project="%PROJECT%" -noP4 -platform=Android -cookflavor=ASTC -clientconfig=Development -build -cook -stage -pak -iostore -package -archive -archivedirectory="%~dp0..\Build\Android" -distribution -utf8output %*
exit /b %errorlevel%
