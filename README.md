# ATU_500

Automatyczna skrzynka antenowa 500 W na Arduino Nano (ATmega328P, 16 MHz),
inspirowana ATU-100 N7DDC oraz algorytmem strojenia K6JCA.

## Funkcje

- Strojenie automatyczne (algorytm K6JCA) — `atu_tune.cpp`
- Pamięć ustawień w EEPROM: banki i biny częstotliwości — `atu_eeprom.cpp`
- Tryb AUTO: detekcja TX, sprawdzanie SWR, ochrona PA (tłumik 6 dB)
- Panel: LCD 16x2 (I2C), 4 przyciski, diody LED SWR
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
| `build.ps1` | Kompilacja / czyszczenie / wgrywanie z terminala |
| `start-ai.ps1` | Ładowanie toolchainu AVR + start OpenCode |

## Budowanie

Wymagania: Sloeber w `D:\Sloeber443`, PowerShell (Windows 11).

```powershell
.\build.ps1              # build przyrostowy + HEX/EEP + rozmiar
.\build.ps1 -Clean       # pełny rebuild
.\build.ps1 -Upload       # build + wgranie na Arduino (CH340, Old Bootloader 57600)
```

Po buildzie skrypt wypisuje zajętość pamięci (szczegóły niżej).

## Pamięć — jak czytać `avr-size`

```
Program:   28308 bytes (86.4% Full)
Data:        629 bytes (30.7% Full)
```

Procenty liczone są **do całej pamięci mikrokontrolera**, a nie do obszaru
pozostałego po bootloaderze:

| Pamięć | Rozmiar | Co pokazuje `avr-size` |
|---|---|---|
| Flash | 32 768 B (32 kB) | `Program` = `.text` + `.data` (+ `.bootloader`) |
| SRAM | 2 048 B (2 kB) | `Data` = `.data` + `.bss` + `.noinit` |

**Ten projekt nie używa bootloadera** (wgrywanie ISP przez programator
Pololu / STK500v2), więc do dyspozycji jest całe 32 kB: obecnie wolne
**~4,4 kB** flasha. Gdyby ktoś wgrywał przez bootloader Arduino, od 32 768 B
trzeba odjąć jego rozmiar (optiboot 512 B, stary ATmegaBOOT 2 048 B) — wtedy
`avr-size` podałby zbyt optymistyczny procent (86% zamiast ~92%).

Krytyczny jest **SRAM**, nie flash: przy 629 B zajętych na stos zostaje
~1 419 B. Przekroczenie 75% (1 536 B) = natychmiastowa optymalizacja
(szczegóły i sposoby oszczędzania w `AGENTS.md`).

Ekran startowy pokazuje wersję (górna linia) i datę wersji (dolna linia) —
`FW_VERSION` / `FW_DATE` w `ATU_500.ino`.

## Wgrywanie

`build.ps1 -Upload` sam wykrywa port CH340. Ręcznie:

```powershell
avrdude -C "D:/Sloeber443/arduinoPlugin/packages/arduino/tools/avrdude/6.3.0-arduino17/etc/avrdude.conf" `
  -v -patmega328p -carduino -P COM14 -b 57600 -D -Uflash:w:Release/ATU_500.hex:i
```

`-D` jest istotne — bez niego avrdude kasuje EEPROM z zapisanymi strojeniami.

W tej płytce **nie ma bootloadera** — podstawowa droga to ISP przez
programator (Pololu USB AVR Programmer v2.1, `-c stk500v2`, port
*Programming Port*): Sloeber → **Program** albo `avrdude` z terminala.
Przy ISP **nie wolno używać `-D`** (szczegóły w `AGENTS.md`).

## Historia wersji

Opis zmian wersji znajduje się w nagłówku `ATU_500.ino` (sekcja „Historia zmian”).
Stan repo: 2.0 WIP (przebudowa trybu AUTO).
