# ATU_500

Automatyczna skrzynka antenowa 500 W na Arduino Nano (ATmega328P, 16 MHz),
inspirowana ATU-100 N7DDC oraz algorytmem strojenia K6JCA.

## Funkcje

- Strojenie automatyczne (algorytm K6JCA) — `atu_tune.cpp`
- Pamięć ustawień w EEPROM: banki i biny częstotliwości — `atu_eeprom.cpp`
- Tryb AUTO: detekcja TX, sprawdzanie SWR, ochrona PA (tłumik 6 dB)
- Panel: LCD 16x2 (I2C), 4 przyciski, diody LED SWR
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

Po buildzie skrypt wypisuje zajętość pamięci. **Uwaga na SRAM** — obecnie ~80%,
każda nowa zmienna globalna może przepełnić stos (szczegóły w `AGENTS.md`).

## Wgrywanie

`build.ps1 -Upload` sam wykrywa port CH340. Ręcznie:

```powershell
avrdude -C "D:/Sloeber443/arduinoPlugin/packages/arduino/tools/avrdude/6.3.0-arduino17/etc/avrdude.conf" `
  -v -patmega328p -carduino -P COM14 -b 57600 -D -Uflash:w:Release/ATU_500.hex:i
```

`-D` jest istotne — bez niego avrdude kasuje EEPROM z zapisanymi strojeniami.

## Historia wersji

Opis zmian wersji znajduje się w nagłówku `ATU_500.ino` (sekcja „Historia zmian”).
Stan repo: 2.0 WIP (przebudowa trybu AUTO).
