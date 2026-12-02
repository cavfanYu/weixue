@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0publish_ota.ps1" %*
if errorlevel 1 pause
