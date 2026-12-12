@echo off
rem Thin wrapper for update_compiledb.ps1: bypasses ExecutionPolicy (Restricted by default).
rem Usage (from project root, in PowerShell or cmd): scripts\update_compiledb.cmd
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0update_compiledb.ps1" %*
exit /b %ERRORLEVEL%
