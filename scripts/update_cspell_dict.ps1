# ============================================================
#  update_cspell_dict.ps1 — автопополнение словаря орфографии cspell
#
#  Что делает:
#    1. Запускает cspell (npx) по файлам проекта с конфигом cspell.json.
#    2. Собирает ВСЕ слова, которые cspell не знает (те самые
#       подчёркнутые "Unknown word.cSpell" в VS Code).
#    3. Дописывает их в словарь проекта .vscode/cspell-project-dict.txt
#       (с сортировкой и без дублей).
#
#  Запуск (удобнее из корня проекта, но работает из любого места):
#    .\scripts\update_cspell_dict.cmd   (рекомендуется: не зависит от ExecutionPolicy)
#    .\scripts\update_cspell_dict.ps1   (если ExecutionPolicy разрешает локальные скрипты)
#
#  После запуска подчёркивания исчезают (если VS Code не подхватил словарь
#  сам — выполните "CSpell: Reload" или перезагрузите окно).
#  Зависимости ставятся из package.json (npm install): cspell, русский словарь
#  @cspell/dict-ru_ru и @cspell/cspell-types (локальная схема для cspell.json).
# ============================================================

$ErrorActionPreference = 'Stop'

# Корень проекта — родительская папка для scripts\
$projectRoot = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $projectRoot

$dictPath = Join-Path $projectRoot '.vscode\cspell-project-dict.txt'

# Словарь должен существовать до запуска cspell — иначе cspell выдаёт ошибку ENOENT.
if (-not (Test-Path -LiteralPath $dictPath)) {
    New-Item -ItemType File -Path $dictPath -Force | Out-Null
}

# --- 1. Поиск незнакомых слов -------------------------------------------------

Write-Host '==> Поиск незнакомых слов (npx cspell)...' -ForegroundColor Cyan

# cspell выводит слова в stdout; код возврата 1 означает «есть незнакомые слова» —
# это не ошибка для нас, поэтому проверяем именно наличие вывода.
# `npx -y cspell` (без @latest) использует локальный cspell из node_modules;
# @latest заставлял бы скачивать свежую версию из интернета при каждом запуске.
$unknown = @()
foreach ($line in (& npx -y cspell lint --no-progress --no-summary --words-only --unique 2>$null)) {
    $word = $line.Trim()
    if ($word) { $unknown += $word }
}

if (-not $unknown) {
    Write-Host '==> Незнакомых слов не найдено — словарь актуален.' -ForegroundColor Green
    exit 0
}

# --- 2. Слияние с существующим словарем ---------------------------------------

$existing = @()
if (Test-Path -LiteralPath $dictPath) {
    foreach ($line in (Get-Content -LiteralPath $dictPath)) {
        $word = $line.Trim()
        # Пропускаем комментарии и пустые строки
        if ($word -and -not $word.StartsWith('#')) { $existing += $word }
    }
}

$merged = @($existing + $unknown) | Sort-Object -Unique

$header = @(
    '# Словарь проекта для cspell (орфография в комментариях и строках).',
    '# Наполняется автоматически: scripts\update_cspell_dict.cmd',
    '# Допускается и ручное пополнение — по одному слову на строку.',
    ''
)

Set-Content -LiteralPath $dictPath -Value ($header + $merged) -Encoding UTF8

$added = $merged.Count - $existing.Count
Write-Host ("==> Готово: добавлено {0} новых слов, всего в словаре {1}." -f $added, $merged.Count) -ForegroundColor Green
Write-Host ("==> Словарь: {0}" -f $dictPath) -ForegroundColor Green
if ($added -gt 0 -and $Host.Name -eq 'ConsoleHost') {
    Write-Host '==> Если подчёркивания в VS Code не исчезли сами — Ctrl+Shift+P → "CSpell: Reload".' -ForegroundColor Yellow
}
