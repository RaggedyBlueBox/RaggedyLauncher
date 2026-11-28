@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0fix_generated.ps1"
exit /b %ERRORLEVEL%
