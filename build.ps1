# build.ps1 — kompilacja ATU_500 poza GUI Sloebera
#
# Uzycie:
#   .\build.ps1              # kompilacja przyrostowa + hex/eep + rozmiar
#   .\build.ps1 -Clean       # pelny rebuild od zera
#   .\build.ps1 -Upload      # kompilacja + wgranie ISP (Pololu, STK500v2)
#   .\build.ps1 -Upload -Port COM5
#
# Wgrywanie WYLACZNIE przez ISP: w kosci nie ma bootloadera (ATmega328P
# wlutowana w PCB, bez modulu Nano i bez CH340), wiec -c arduino nie zadziala.
# Nie uzywamy -D: przy ISP chip erase jest konieczny; EEPROM chroni EESAVE
# (hfuse 0xD6), wiec zapisane strojenia ATU przezywaja wgranie.
#
# UWAGA: make.exe wywolujemy PELNA sciezka i NIE dodajemy katalogu tools\make
# do PATH. Sloeber trzyma tam wlasny sh.exe — jesli make go znajdzie, potraktuje
# backslashe w sciezkach jako znaki ucieczki i build sie rozsypie.

param(
    [switch]$Clean,
    [switch]$Upload,
    [string]$Port = ""
)

$ErrorActionPreference = "Stop"

$SloeberRoot = "D:\Sloeber443"
$MakeExe     = "$SloeberRoot\arduinoPlugin\tools\make\make.exe"
$GccBin      = "$SloeberRoot\arduinoPlugin\packages\arduino\tools\avr-gcc\7.3.0-atmel3.6.1-arduino7\bin"
$AvrdudeBin  = "$SloeberRoot\arduinoPlugin\packages\arduino\tools\avrdude\6.3.0-arduino17\bin"
$AvrdudeConf = "$SloeberRoot\arduinoPlugin\packages\arduino\tools\avrdude\6.3.0-arduino17\etc\avrdude.conf"
$AvrdudeExe  = "$AvrdudeBin\avrdude.exe"

$ProjectDir = $PSScriptRoot
$ReleaseDir = Join-Path $ProjectDir "Release"
$Elf        = Join-Path $ReleaseDir "ATU_500.elf"
$Hex        = Join-Path $ReleaseDir "ATU_500.hex"
$Eep        = Join-Path $ReleaseDir "ATU_500.eep"

foreach ($p in @($MakeExe, "$GccBin\avr-gcc.exe", $AvrdudeExe)) {
    if (-not (Test-Path $p)) { throw "Brak narzedzia: $p" }
}

# Minimalny PATH: tylko narzedzia AVR + system (bez sh.exe ze Sloebera)
$env:PATH = "$GccBin;$AvrdudeBin;C:\Windows\System32;C:\Windows"

if ($Clean) {
    Write-Host "Czyszczenie artefaktow..." -ForegroundColor Yellow
    Get-ChildItem -Path $ReleaseDir -Recurse -Include *.o, *.d, *.elf, *.hex, *.eep -File -ErrorAction SilentlyContinue |
        Remove-Item -Force -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $ReleaseDir "arduino.ar") -Force -ErrorAction SilentlyContinue
}

Write-Host "Kompilacja..." -ForegroundColor Cyan
& $MakeExe -C $ReleaseDir all
if ($LASTEXITCODE -ne 0) { throw "Kompilacja nie powiodla sie (exit $LASTEXITCODE)" }

# Sloeber generuje reguly objcopy w makefile.defs, ktorego w tym projekcie nie ma.
# Dlatego hex/eep tworzymy sami — dokladnie tak, jak robi to Arduino.
Write-Host "Generowanie HEX/EEP..." -ForegroundColor Cyan
& "$GccBin\avr-objcopy.exe" -O ihex -R .eeprom $Elf $Hex
if ($LASTEXITCODE -ne 0) { throw "avr-objcopy (hex) nie powiodlo sie" }

& "$GccBin\avr-objcopy.exe" -O ihex -j .eeprom --set-section-flags=.eeprom=alloc,load `
    --change-section-lma .eeprom=0 --no-change-warnings $Elf $Eep 2>$null

Write-Host ""
& "$GccBin\avr-size.exe" -C --mcu=atmega328p $Elf

if ($Upload) {
    if (-not $Port) {
        # Programator Pololu ma dwa porty: "Programming Port" (ISP) i "TTL Serial".
        # Bierzemy ten pierwszy — TTL sluzy tylko do UART-u plytki.
        $dev = Get-CimInstance Win32_SerialPort -ErrorAction SilentlyContinue |
               Where-Object { $_.Description -match 'Pololu.*Programming' } |
               Select-Object -First 1
        if ($dev) { $Port = $dev.DeviceID }
        else { throw "Nie wykryto portu Programming programatora Pololu. Podaj -Port COMx" }
    }

    Write-Host ""
    Write-Host "Wgrywanie na $Port (ISP, Pololu/STK500v2, bez -D)..." -ForegroundColor Cyan
    # Bez -D: przy ISP wymagany jest chip erase (flash programuje sie tylko 1->0).
    # EEPROM chroni EESAVE w hfuse, wiec zapisane strojenia ATU zostaja.
    & $AvrdudeExe -C $AvrdudeConf -v -patmega328p -cstk500v2 -P $Port -b 115200 `
        "-Uflash:w:$Hex`:i"
    if ($LASTEXITCODE -ne 0) { throw "avrdude nie powiodlo sie (exit $LASTEXITCODE)" }
    Write-Host "Wgrano pomyslnie." -ForegroundColor Green
}
