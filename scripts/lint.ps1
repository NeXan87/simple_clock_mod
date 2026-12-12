# ============================================================
#  lint.ps1 — полная проверка всех файлов src/ через clang-tidy
#
#  Что делает:
#    1. Прогоняет clang-tidy по каждому .cpp из src/ по правилам .clang-tidy
#       и базе compile_commands.json (заголовки — через включения).
#    2. Скрывает предупреждения из стороннего кода (lib/, Arduino core).
#    3. Печатает найденные проблемы по файлам и сводку с топом проверок.
#
#  Запуск:
#    .\scripts\lint.cmd    (рекомендуется: не зависит от ExecutionPolicy)
#    .\scripts\lint.ps1
#
#  После добавления новых файлов сначала обновить базу:
#    .\scripts\update_compiledb.cmd
# ============================================================

$ErrorActionPreference = 'Stop'

# Корень проекта — родительская папка для scripts\
$projectRoot = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $projectRoot

# --- 1. Поиск clang-tidy -----------------------------------------------------

$tidyCommand = Get-Command -Name 'clang-tidy' -ErrorAction SilentlyContinue
if (-not $tidyCommand) {
    $tidyFallback = 'C:\Program Files\LLVM\bin\clang-tidy.exe'
    if (Test-Path -LiteralPath $tidyFallback) {
        $tidyCommand = $tidyFallback
    }
    else {
        Write-Host 'ОШИБКА: clang-tidy не найден ни в PATH, ни в C:\Program Files\LLVM\bin.' -ForegroundColor Red
        exit 1
    }
}

# --- 2. Проверки перед запуском ----------------------------------------------

if (-not (Test-Path -LiteralPath (Join-Path $projectRoot '.clang-tidy'))) {
    Write-Host 'ОШИБКА: в корне проекта нет .clang-tidy.' -ForegroundColor Red
    exit 1
}

if (-not (Test-Path -LiteralPath (Join-Path $projectRoot 'compile_commands.json'))) {
    Write-Host 'ОШИБКА: нет compile_commands.json — сначала запустите .\scripts\update_compiledb.cmd' -ForegroundColor Red
    exit 1
}

# --- 3. Сбор файлов ----------------------------------------------------------

$files = @(Get-ChildItem -Path (Join-Path $projectRoot 'src') -Recurse -Filter '*.cpp' | Sort-Object FullName)
if ($files.Count -eq 0) {
    Write-Host 'ОШИБКА: в src/ не найдено ни одного .cpp файла.' -ForegroundColor Red
    exit 1
}

# Нормализованный префикс своих файлов (для отсечения чужих заголовков)
$srcPrefix = ((Join-Path $projectRoot 'src') -replace '/', '\').ToLower() + '\'

$totalWarnings = 0
$totalErrors = 0
$skippedForeign = 0
$dbProblem = $false
$checkStats = @{}

Write-Host "==> Прогон clang-tidy по $($files.Count) файлам src/..." -ForegroundColor Cyan
$sw = [Diagnostics.Stopwatch]::StartNew()

foreach ($file in $files) {
    $relName = $file.FullName.Substring($projectRoot.Length + 1)
    Write-Host "--- $relName" -ForegroundColor DarkCyan

    # EAP 'Continue' на время вызова: в PS 5.1 перенаправление stderr нативной
    # команды (2>&1) при ErrorActionPreference 'Stop' даёт завершающую ошибку
    $ErrorActionPreference = 'Continue'
    $raw = & $tidyCommand -p $projectRoot --quiet $file.FullName 2>&1
    $ErrorActionPreference = 'Stop'

    $keepNotes = $false
    $lines = @($raw | Where-Object { $null -ne $_ })
    foreach ($item in $lines) {
        $line = $item.ToString()

        if ($line -match '^(.*?):(\d+):(\d+): (error|warning): (.*)$') {
            $diagFileOrig = $Matches[1]
            $diagLine = $Matches[2]
            $level = $Matches[4]
            $message = $Matches[5]
            $diagFile = ($diagFileOrig -replace '/', '\').ToLower()

            if ($diagFile.StartsWith($srcPrefix)) {
                # имя проверки — в конце сообщения, в квадратных скобках
                if ($message -match '\[([^\]]+)\]$') {
                    $check = $Matches[1]
                    if (-not $checkStats.ContainsKey($check)) { $checkStats[$check] = 0 }
                    $checkStats[$check]++
                }
                if ($level -eq 'error') { $totalErrors++ } else { $totalWarnings++ }
                $color = 'Yellow'
                if ($level -eq 'error') { $color = 'Red' }
                Write-Host ("    {0}:{1}: {2}" -f (Split-Path -Leaf $diagFileOrig), $diagLine, $message) -ForegroundColor $color
                $keepNotes = $true
            }
            else {
                $skippedForeign++
                $keepNotes = $false
            }
        }
        elseif ($keepNotes -and ($line -match '^(.*?):(\d+):(\d+): note: ')) {
            Write-Host "    $($line.Trim())" -ForegroundColor DarkGray
        }
        elseif ($line -match 'ompile command not found|Error while processing') {
            $dbProblem = $true
            Write-Host "    ПРОБЛЕМА С БАЗОЙ КОМПИЛЯЦИИ: $relName — запустите .\scripts\update_compiledb.cmd" -ForegroundColor Magenta
        }
    }
}

$sw.Stop()

# --- 4. Сводка ---------------------------------------------------------------

Write-Host ''
Write-Host '================= ИТОГ =================' -ForegroundColor Cyan
Write-Host ("Файлов проверено:        {0}" -f $files.Count)
Write-Host ("Предупреждений (src/):   {0}" -f $totalWarnings)
Write-Host ("Ошибок (src/):           {0}" -f $totalErrors)
if ($skippedForeign -gt 0) {
    Write-Host ("Скрыто (чужой код):      {0}" -f $skippedForeign) -ForegroundColor DarkGray
}
Write-Host ("Время:                   {0:N1} c" -f $sw.Elapsed.TotalSeconds)

if ($checkStats.Count -gt 0) {
    Write-Host ''
    Write-Host 'Топ срабатывающих проверок:' -ForegroundColor Cyan
    $checkStats.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 10 | ForEach-Object {
        Write-Host ("    {0,-50} {1}" -f $_.Key, $_.Value)
    }
}

Write-Host ''
if ($dbProblem) {
    Write-Host 'Некоторые файлы отсутствуют в compile_commands.json — обновите базу: .\scripts\update_compiledb.cmd' -ForegroundColor Magenta
    exit 1
}
if ($totalErrors -gt 0) {
    Write-Host 'Есть ошибки — см. выше.' -ForegroundColor Red
    exit 1
}
Write-Host 'Ошибок нет.' -ForegroundColor Green
exit 0
