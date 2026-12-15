@echo off
rem Captures a CSV profile on a connected Android test phone and checks it against the tier budget.
rem Usage: perf_capture.bat standard|high|ultra [frames, default 1800 = 60 s at 30 fps] [baseline.csv]
rem Needs: adb on PATH, a Development build installed (Scripts\build_android.bat), the phone unlocked.
setlocal
set "TIER=%~1"
if "%TIER%"=="" (
  echo Usage: perf_capture.bat standard^|high^|ultra [frames] [baseline.csv]
  exit /b 2
)
set "FRAMES=%~2"
if "%FRAMES%"=="" set "FRAMES=1800"
set "PKG=com.workingtitle.bharat"
set "DEVICE_DIR=/sdcard/Android/data/%PKG%/files/UnrealGame/Bharat"
set "OUT=%~dp0..\Build\Perf"
if not exist "%OUT%" mkdir "%OUT%"

rem The device profile is forced so a 12 GB phone can also measure the Standard tier.
if /i "%TIER%"=="standard" set "PROFILE=Android_Standard"
if /i "%TIER%"=="high" set "PROFILE=Android_High"
if /i "%TIER%"=="ultra" set "PROFILE=Android_Ultra"
if "%PROFILE%"=="" (
  echo Unknown tier %TIER%
  exit /b 2
)

echo ../../../Bharat/Bharat.uproject /Game/Maps/Mumbai/Mumbai_WP -DeviceProfile=%PROFILE% -csvCaptureFrames=%FRAMES% -csvExitOnCompletion -nosound > "%OUT%\UECommandLine.txt"
adb shell rm -rf "%DEVICE_DIR%/Saved/Profiling/CSV"
adb push "%OUT%\UECommandLine.txt" "%DEVICE_DIR%/UECommandLine.txt" || exit /b 1
adb shell am force-stop %PKG%
adb shell monkey -p %PKG% -c android.intent.category.LAUNCHER 1 >nul
echo Capturing %FRAMES% frames on %PROFILE%. The app exits by itself when the capture is complete.
:wait
timeout /t 10 /nobreak >nul
adb shell pidof %PKG% >nul 2>&1 && goto wait
adb pull "%DEVICE_DIR%/Saved/Profiling/CSV" "%OUT%\%TIER%" || exit /b 1
adb shell rm "%DEVICE_DIR%/UECommandLine.txt"
for /f "delims=" %%F in ('dir /b /o-d "%OUT%\%TIER%\CSV\*.csv"') do (
  set "CSV=%OUT%\%TIER%\CSV\%%F"
  goto found
)
echo No CSV capture found.
exit /b 1
:found
if "%~3"=="" (
  node "%~dp0..\Tools\Perf\check_budgets.mjs" --tier %TIER% --csv "%CSV%"
) else (
  node "%~dp0..\Tools\Perf\check_budgets.mjs" --tier %TIER% --csv "%CSV%" --baseline "%~3"
)
exit /b %errorlevel%
