# ============================================================
#  lint.ps1 — полная проверка всех файлов src/ через clang-tidy
#
#  Что делает:
#    1. Прогоняет clang-tidy по каждому .cpp из src/ по правилам .clang-tidy
#       и базе compile_commands.json (заголовки — через включения).
#       Таргет AVR и пути avr-libc передаются clang-tidy явно: под Windows он
#       по умолчанию работает в режиме MSVC и не понимает флаги avr-g++.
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

# --- 2b. Таргет AVR и avr-libc для clang-tidy ---------------------------------
# Windows-сборка clang-tidy по умолчанию работает в режиме MSVC: не понимает
# флаги avr-g++ (-mmcu) и не находит заголовки avr-libc — файлы «не разбираются».
# Даём явный таргет avr и путь avr-libc, выведенный из команды avr-g++ из
# compile_commands.json — переносимо между машинами с PlatformIO.
# __STDC_LIMIT_MACROS/CONSTANT_MACROS: avr-libc 2.0 прячет *_MAX/INT*_C в C++
# за этими макросами (avr-g++ обходит сам, clang — нет; EncButton ждёт UINT8_MAX).
$extraArgs = @()
try {
    $cdb = Get-Content -Raw -LiteralPath (Join-Path $projectRoot 'compile_commands.json') | ConvertFrom-Json
    $cmd = ($cdb | Where-Object { $_.command -match 'avr-g\+\+' } | Select-Object -First 1).command
    if ($cmd -and $cmd -match '^"?(.+?avr-g\+\+\.exe)"?\s') {
        $toolchainRoot = Split-Path -Parent (Split-Path -Parent $Matches[1])
        $avrLibc = Join-Path $toolchainRoot 'avr\include'
        if (Test-Path -LiteralPath $avrLibc) {
            $extraArgs = @('--extra-arg=-target', '--extra-arg=avr',
                           '--extra-arg=-isystem', "--extra-arg=$avrLibc",
                           '--extra-arg=-D__STDC_LIMIT_MACROS',
                           '--extra-arg=-D__STDC_CONSTANT_MACROS')
        }
    }
}
catch { }
if ($extraArgs.Count -eq 0) {
    Write-Host 'ВНИМАНИЕ: не удалось определить таргет AVR/пути avr-libc — clang-tidy может не разобрать файлы.' -ForegroundColor Yellow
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
    $raw = & $tidyCommand -p $projectRoot --quiet @extraArgs $file.FullName 2>&1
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
            # clang-tidy печатает пути и абсолютные (D:\...\src\...), и
            # относительные (src\...) — относительные достраиваем от корня,
            # иначе диагностики своих файлов теряются
            $diagFile = ($diagFileOrig -replace '/', '\')
            if (-not [System.IO.Path]::IsPathRooted($diagFile)) {
                $diagFile = Join-Path $projectRoot $diagFile
            }
            $diagFile = $diagFile.ToLower()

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
