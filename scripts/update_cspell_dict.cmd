@echo off
rem Thin wrapper for update_cspell_dict.ps1: bypasses ExecutionPolicy (Restricted by default).
rem Usage (from project root, in PowerShell or cmd): scripts\update_cspell_dict.cmd
chcp 65001 >nul
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0update_cspell_dict.ps1" %*
exit /b %ERRORLEVEL%
