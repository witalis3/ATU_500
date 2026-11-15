# ATU_500

Automatyczna skrzynka antenowa 500 W na **ATmega328P** (16 MHz, 5 V) — goła
kość wlutowana w PCB sterownika (bez modułu Arduino Nano i bez konwertera USB,
bez bootloadera). Inspirowana ATU-100 N7DDC oraz algorytmem strojenia K6JCA.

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
| `build.sh` | Kompilacja / czyszczenie / wgrywanie z terminala (Linux/WSL) |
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
./build.sh --upload        # build + wgranie ISP (auto-detekcja portu Pololu)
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
Program:   28430 bytes (86.8% Full)
Data:        724 bytes (35.4% Full)
```

Procenty liczone są **do całej pamięci mikrokontrolera**, a nie do obszaru
pozostałego po bootloaderze:

| Pamięć | Rozmiar | Co pokazuje `avr-size` |
|---|---|---|
| Flash | 32 768 B (32 kB) | `Program` = `.text` + `.data` (+ `.bootloader`) |
| SRAM | 2 048 B (2 kB) | `Data` = `.data` + `.bss` + `.noinit` |

**Ten projekt nie używa bootloadera** (wgrywanie ISP przez programator
Pololu / STK500v2), więc do dyspozycji jest całe 32 kB: obecnie wolne
**~4,3 kB** flasha. Gdyby ktoś wgrywał przez bootloader Arduino, od 32 768 B
trzeba odjąć jego rozmiar (optiboot 512 B, stary ATmegaBOOT 2 048 B) — wtedy
`avr-size` podałby zbyt optymistyczny procent (86% zamiast ~92%).

Krytyczny jest **SRAM**, nie flash: przy 724 B zajętych na stos zostaje
~1 324 B. Przekroczenie 75% (1 536 B) = natychmiastowa optymalizacja
(szczegóły i sposoby oszczędzania w `AGENTS.md`).

Ekran startowy pokazuje wersję (górna linia) i datę wersji (dolna linia) —
`FW_VERSION` / `FW_DATE` w `ATU_500.ino`.

## Wgrywanie

**W kości nie ma bootloadera** — wgrywanie wyłącznie **ISP** przez programator
Pololu USB AVR Programmer v2.1 (*Programming Port*, `-c stk500v2`).

```bash
./build.sh --upload                 # auto-detekcja /dev/atu-isp (udev) lub /dev/ttyACM*
./build.sh --upload -p /dev/atu-isp
```

W WSL programator trzeba najpierw przypiąć z Windows (`usbipd-win`):

```powershell
usbipd list
usbipd bind --busid 6-4             # raz na port fizyczny, PowerShell jako admin
usbipd attach --wsl --busid 6-4     # Programming Port
```

Stałe nazwy i uprawnienia daje reguła udev (instalacja raz, `sudo`):

```bash
sudo cp tools/99-atu500-pololu.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger --action=add --subsystem-match=tty
ls -l /dev/atu-isp /dev/atu-ttl     # MODE=0666 — bez grupy dialout i bez chmod
```

`trigger` odświeża już podłączony programator; `usbipd detach/attach`
potrzebny dopiero po restarcie WSL.

**Bez `-D`** — przy ISP wymagany jest *chip erase* (flash programuje się tylko
z 1→0). EEPROM chroni sprzętowo `EESAVE` (hfuse `0xD6`), więc zapisane
strojenia przeżywają wgranie. Ręcznie:

```bash
avrdude -C ~/.arduino15/packages/arduino/tools/avrdude/6.3.0-arduino17/etc/avrdude.conf \
  -p atmega328p -c stk500v2 -P /dev/atu-isp -b 115200 \
  -U flash:w:build/ATU_500.hex:i
```

## Podgląd EEPROM

```bash
avrdude -c stk500v2 -p atmega328p -P /dev/atu-isp -b 115200 \
  -U eeprom:r:dumps/eeprom_2026-11-15.eep:i
python3 tools/eep_dump.py dumps/eeprom_2026-11-15.eep -o dumps/raport.txt
```

## Historia wersji

Opis zmian wersji znajduje się w nagłówku `ATU_500.ino` (sekcja „Historia zmian”).
Stan repo: 2.0 WIP (przebudowa trybu AUTO).
