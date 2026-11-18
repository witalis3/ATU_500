# ATU_500

Automatyczna skrzynka antenowa 500 W na **ATmega328P** (16 MHz, 5 V) — goła
kość wlutowana w PCB sterownika (bez modułu Arduino Nano i bez konwertera USB,
bez bootloadera). Inspirowana ATU-100 N7DDC oraz algorytmem strojenia K6JCA.

## Funkcje

- Strojenie automatyczne (algorytm K6JCA) — `atu_tune.cpp`
- Pamięć ustawień w EEPROM: banki i biny częstotliwości — `atu_eeprom.cpp`
- Tryb AUTO: detekcja TX, sprawdzanie SWR, ochrona PA (tłumik 6 dB)
- Panel: LCD 16x2 (I2C), 5 przycisków, diody LED SWR
- Ekran startowy: wersja firmware + data wersji
- Pomiar mocy i SWR z mostka: Vf (A7) / Vr (A6)

## Struktura

| Plik | Opis |
|---|---|
| `ATU_500.ino` | Szkic główny: UI, przyciski, pomiary, mostek sprzętowy, tryb AUTO |
| `ATU_500.h` | Piny, stałe, deklaracje funkcji publicznych |
| `atu_tune.cpp/.h` | Algorytm strojenia, niezależny od Arduino (`atu_hw_t`) |
| `atu_eeprom.cpp/.h` | Banki i biny w EEPROM |
| `AGENTS.md` | Kontekst projektu dla asystenta AI (OpenCode) |
| `build.sh` | Kompilacja / czyszczenie / (opcjonalnie) wgrywanie z terminala (Linux/WSL) |
| `tools/eep_dump.py` | Analiza zrzutu EEPROM → raport banków, `last_bin`, `last_bank` |
| `dumps/` | Zrzuty EEPROM/flasha z chipa i raporty |

## Budowanie

Środowisko: **WSL2 Ubuntu + `arduino-cli`** (rdzeń `arduino:avr@1.8.6`, czyli
`avr-gcc 7.3.0-atmel3.6.1` — ten sam, którym budował Sloeber).

```bash
# jednorazowa instalacja (bez sudo, wszystko w katalogu domowym)
curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | sh
arduino-cli core install arduino:avr@1.8.6
arduino-cli lib install "LiquidCrystal I2C" Bounce2 "Adafruit MCP23017 Arduino Library"

# build
./build.sh                 # przyrostowy + HEX/EEP + rozmiar
./build.sh --clean         # pełny rebuild od zera
./build.sh --upload        # opcjonalnie: wgranie ISP z WSL (Pololu przypięty do WSL)
```

Po buildzie skrypt wypisuje zajętość pamięci (szczegóły niżej).
Artefakty trafiają do `build/` (nie commitowane).

Kod można **oglądać** w Sloeberze 4.4.3 na Windows przez `U:` →
`\\wsl.localhost\Ubuntu` (projekt: `U:\home\witek\projekty\ATU_500`), ale
**nie buduj w nim** — `Build Automatically` wyłączone, a `Release/` jest
zarezerwowany dla Sloebera i `build.sh` go nie dotyka. Szczegóły: `AGENTS.md`
→ „Sloeber (Windows) — tylko do oglądania kodu”.

## Pamięć — jak czytać `avr-size`

```
Program:   29788 bytes (90.9% Full)
Data:        779 bytes (38.0% Full)
```

Procenty liczone są **do całej pamięci mikrokontrolera**, a nie do obszaru
pozostałego po bootloaderze:

| Pamięć | Rozmiar | Co pokazuje `avr-size` |
|---|---|---|
| Flash | 32 768 B (32 kB) | `Program` = `.text` + `.data` (+ `.bootloader`) |
| SRAM | 2 048 B (2 kB) | `Data` = `.data` + `.bss` + `.noinit` |

**Ten projekt nie używa bootloadera** (wgrywanie ISP przez programator
Pololu / STK500v2), więc do dyspozycji jest całe 32 kB: obecnie wolne
**~2,9 kB** flasha. Gdyby ktoś wgrywał przez bootloader Arduino, od 32 768 B
trzeba odjąć jego rozmiar (optiboot 512 B, stary ATmegaBOOT 2 048 B) — wtedy
`avr-size` podałby zbyt optymistyczny procent (86% zamiast ~92%).

Krytyczny jest **SRAM**, nie flash: przy 779 B zajętych na stos zostaje
~1 269 B. Przekroczenie 75% (1 536 B) = natychmiastowa optymalizacja
(szczegóły i sposoby oszczędzania w `AGENTS.md`).

Ekran startowy pokazuje wersję (górna linia) i datę wersji (dolna linia) —
`FW_VERSION` / `FW_DATE` w `ATU_500.ino`.

## Wgrywanie

**W kości nie ma bootloadera** — wgrywanie wyłącznie **ISP** (programator
Pololu USB AVR Programmer v2.1, STK500v2). Programator jest wspólny z innymi
urządzeniami, a jego porty w Ubuntu są wyłączone, dlatego **na co dzień
wgrywamy z Windows przez AVRDUDESS**:

1. `./build.sh` w WSL → `build/ATU_500.hex`.
2. AVRDUDESS: **MCU** `ATmega328P`, **programmer** `STK500`/`STK500v2`
   (`-c stk500v2`) na porcie COM **Programming Port** Pololu, **Flash** =
   `build/ATU_500.hex` (Intel HEX) → *Write*.
3. **„Disable flash erase” WYŁĄCZONE** — przy ISP flash programuje się tylko
   z 1→0, więc bez *chip erase* strony wymagające 0→1 zostają stare i kończy
   się to błędem `flash verification mismatch`.
4. EEPROM: w AVRDUDESS pamięć **EEPROM** → *Read*/*Write* (zrzuty do `dumps/`).

EEPROM przeżywa wgranie flasha, bo chroni go sprzętowo `EESAVE`
(`hfuse = 0xD6`, EESAVE = 0); `lfuse = 0xFF`, `hfuse = 0xD6`, `efuse = 0xFD`,
`lock = 0x3F` (brak blokady odczytu/zapisu).

**Wariant awaryjny:** `./build.sh --upload` działa, gdy programator jest
przypięty do WSL (`usbipd attach --wsl` + reguła udev
`tools/99-atu500-pololu.rules` daje stałe `/dev/atu-isp`). Bez tego nie ma
`/dev/ttyACM*` i skrypt kończy się komunikatem o `usbipd`.

## Podgląd EEPROM

Zrzut robi AVRDUDESS (Windows): pamięć **EEPROM** → *Read*, format Intel HEX →
`dumps/eeprom_YYYY-MM-DD.eep`. Analiza:

```bash
python3 tools/eep_dump.py dumps/eeprom_2026-11-15.eep -o dumps/raport.txt
```

To samo z WSL — tylko w wariancie awaryjnym (Pololu przypięty do WSL):

```bash
avrdude -c stk500v2 -p atmega328p -P /dev/atu-isp -b 115200 \
  -U eeprom:r:dumps/eeprom_2026-11-15.eep:i
```

## Historia wersji

Opis zmian wersji znajduje się w nagłówku `ATU_500.ino` (sekcja „Historia zmian”).
Stan repo: 2.0 WIP (przebudowa trybu AUTO).
