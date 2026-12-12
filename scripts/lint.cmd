@echo off
rem Thin wrapper for lint.ps1: bypasses ExecutionPolicy (Restricted by default).
rem Usage (from project root, in PowerShell or cmd): scripts\lint.cmd
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0lint.ps1" %*
exit /b %ERRORLEVEL%
