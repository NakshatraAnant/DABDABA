@echo off
node "%~dp0..\Tools\DataBuild\build.mjs" %*
exit /b %errorlevel%
