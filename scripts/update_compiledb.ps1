# ============================================================
#  update_compiledb.ps1 — обновление базы компиляции для clangd
#
#  Что делает:
#    1. Запускает `pio run -t compiledb` — перегенерирует compile_commands.json.
#    2. Перезапускает сервер clangd, чтобы он подхватил обновлённую базу.
#
#  Запуск (удобнее из корня проекта, но работает из любого места):
#    .\scripts\update_compiledb.cmd   (рекомендуется: не зависит от ExecutionPolicy)
#    .\scripts\update_compiledb.ps1   (если ExecutionPolicy разрешает локальные скрипты)
#    powershell -ExecutionPolicy Bypass -File .\scripts\update_compiledb.ps1
#
#  Полезно запускать после создания новых модулей/драйверов: clangd увидит
#  новые файлы проекта без перезагрузки окна VS Code.
# ============================================================

$ErrorActionPreference = 'Stop'

# Корень проекта — родительская папка для scripts\
$projectRoot = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $projectRoot

# --- 1. Поиск pio -----------------------------------------------------------

$pioCommand = Get-Command -Name 'pio' -ErrorAction SilentlyContinue
if (-not $pioCommand) {
    # Типичное место установки PlatformIO Core, если pio не добавлен в PATH
    $pioFallback = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\pio.exe'
    if (Test-Path -LiteralPath $pioFallback) {
        $pioCommand = $pioFallback
    }
    else {
        Write-Host 'ОШИБКА: команда pio не найдена ни в PATH, ни в ~/.platformio/penv/Scripts.' -ForegroundColor Red
        exit 1
    }
}

# --- 2. Генерация compile_commands.json --------------------------------------

Write-Host '==> Генерация compile_commands.json (pio run -t compiledb)...' -ForegroundColor Cyan

& $pioCommand run -t compiledb

if ($LASTEXITCODE -ne 0) {
    Write-Host "ОШИБКА: PlatformIO завершился с кодом $LASTEXITCODE — compile_commands.json не обновлён." -ForegroundColor Red
    exit $LASTEXITCODE
}

if (-not (Test-Path -LiteralPath (Join-Path $projectRoot 'compile_commands.json'))) {
    Write-Host 'ОШИБКА: compile_commands.json не появился в корне проекта.' -ForegroundColor Red
    exit 1
}

Write-Host '==> compile_commands.json обновлён.' -ForegroundColor Green

# --- 3. Перезапуск сервера clangd --------------------------------------------
# Из внешнего скрипта нельзя вызвать команду VS Code «clangd: Restart language
# server», поэтому завершаем процессы clangd: расширение vscode-clangd считает
# это падением сервера и поднимет его заново автоматически — уже с новой базой.
# Если открыто несколько окон VS Code, перезапустятся серверы во всех.

$clangdProcesses = Get-Process -Name 'clangd' -ErrorAction SilentlyContinue
if ($clangdProcesses) {
    Write-Host '==> Перезапуск сервера clangd...' -ForegroundColor Cyan
    $clangdProcesses | Stop-Process -Force
    Write-Host '==> Готово: clangd перезапущен (VS Code поднимет его автоматически).' -ForegroundColor Green
}
else {
    Write-Host '==> Сервер clangd сейчас не запущен — перезапуск не требуется.' -ForegroundColor Yellow
}
