# start-ai.ps1
# Laduje narzedzia AVR ze Sloebera do PATH biezacej sesji i uruchamia OpenCode.
# Uzycie:  .\start-ai.ps1        (w katalogu projektu ATU_500)
# Jesli PowerShell blokuje skrypt:  Set-ExecutionPolicy -Scope CurrentUser RemoteSigned
#
# UWAGA: katalog tools\make celowo NIE jest dodawany do PATH — zawiera sh.exe,
# ktory psuje sciezki z backslashami w wygenerowanym makefile Sloebera.

$SloeberRoot = "D:\Sloeber443"

function Find-ToolDir {
    param([string]$Base, [string]$Exe)

    if (-not (Test-Path $Base)) { return $null }
    if (Test-Path (Join-Path $Base $Exe)) { return $Base }

    $found = Get-ChildItem -Path $Base -Filter $Exe -Recurse -File -ErrorAction SilentlyContinue |
             Select-Object -First 1
    if ($found) { return $found.DirectoryName }

    return $null
}

$AvrGccPath  = Find-ToolDir -Base "$SloeberRoot\arduinoPlugin\packages\arduino\tools\avr-gcc" -Exe "avr-gcc.exe"
$AvrDudePath = Find-ToolDir -Base "$SloeberRoot\arduinoPlugin\packages\arduino\tools\avrdude" -Exe "avrdude.exe"

$paths = @($AvrGccPath, $AvrDudePath) | Where-Object { $_ }
if (-not $paths) {
    Write-Host "Nie znaleziono narzedzi AVR w $SloeberRoot" -ForegroundColor Red
    return
}

$env:PATH = ($paths -join ";") + ";" + $env:PATH

Write-Host "Srodowisko AVR zaladowane:" -ForegroundColor Green
$paths | ForEach-Object { Write-Host "  $_" }
Write-Host ""
Write-Host "Build:   .\build.ps1" -ForegroundColor Cyan
Write-Host "Rebuild: .\build.ps1 -Clean" -ForegroundColor Cyan
Write-Host "Upload:  .\build.ps1 -Upload" -ForegroundColor Cyan
Write-Host ""

#opencode
C:\Users\witol\AppData\Local\Programs\ai.opencode.desktop\OpenCode.exe
