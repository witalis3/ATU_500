# AGENTS.md — ATU_500

Kontekst projektu dla asystenta AI (OpenCode). Czytaj ten plik przed każdą zmianą w kodzie.

## Czym jest projekt

Automatyczna skrzynka antenowa (ATU) 500 W na **Arduino Nano**, inspirowana ATU-100 N7DDC
oraz algorytmem strojenia K6JCA. Kod w C++ pod AVR, budowany przez **Sloeber** (Eclipse CDT).

- **Płytka:** klon Arduino Nano, ATmega328P, 16 MHz, 5 V
- **Bootloader:** Old Bootloader → `avrdude` wymaga `-b 57600`
- **Konwerter USB:** CH340, port z `.sproject`: `COM14` (sprawdź aktualny)
- **Programator:** Atmel STK500
- **Sloeber:** `D:\Sloeber443`, Arduino AVR core `1.8.6`

**Stan:** 2.0 WIP — przebudowa trybu AUTO (patrz `git log`, wpis wersji w nagłówku `.ino` kończy się na 1.9).

## Struktura plików

| Plik | Rola |
|---|---|
| `ATU_500.ino` | Główny szkic: UI/LCD, przyciski, pomiar mocy i SWR, mostek sprzętowy dla algorytmu, tryb AUTO, EEPROM |
| `ATU_500.h` | Piny, stałe czasowe, deklaracje funkcji publicznych z `.ino` |
| `atu_tune.cpp/.h` | Algorytm strojenia K6JCA, niezależny od Arduino (komunikacja przez strukturę `atu_hw_t`) |
| `atu_eeprom.cpp/.h` | Zapis/odczyt ustawień i banków w EEPROM |
| `Release/` | Katalog budowania Sloebera (makefile, obiekty, `.elf`, `.hex`) — **nie commitowany** |
| `build.ps1` | Build / `-Clean` / `-Upload` z terminala (odtwarza HEX/EEP i podaje `avr-size`) |
| `docs/notatki-deepseek.txt` | Archiwum notatek z sesji DeepSeek (zastąpione przez ten plik) |

Biblioteki: `LiquidCrystal_I2C` (LCD 16x2, I2C 0x27), `Adafruit_MCP23X08` (ekspandery MCP, magistrala I2C),
`Bounce2` (debounce przycisków), `FreqCounter` (pomiar częstotliwości).

## Zasady pisania kodu (ATmega328P — tylko 2048 B SRAM)

1. **Oszczędzaj SRAM:**
   - Nigdy nie używaj klasy `String`. Używaj `char[]` + `snprintf()`.
   - Stałe napisy w `Serial.print()`/LCD opakowuj w `F("...")`.
   - Duże tablice stałych → `PROGMEM` (+ `pgm_read_*`).
2. **Sloeber / C++:**
   - Każdy `.cpp` zaczyna się od `#include "Arduino.h"`.
   - Prototypy funkcji przed użyciem albo w pliku `.h`.
   - Funkcje `static` w `.ino` bywają problematyczne przy łączeniu — patrz komentarz w `ATU_500.h` (`update_leds`).
3. **Nie modyfikuj ręcznie** `.cproject` / `.project` / `.sproject`, chyba że dodajesz nowe pliki źródłowe.
   Nowe biblioteki dodawaj w Sloeberze: *Arduino → Add a library to the selected project*.
4. **Historia wersji:** po zmianach funkcjonalnych dopisz wpis w nagłówku `ATU_500.ino`
   (sekcja „Historia zmian”, format `1.9 (RRRR-MM-DD)` + lista zmian).

## Budowanie (terminal, bez GUI Sloebera)

Używaj gotowego skryptu:

```powershell
.\build.ps1              # build przyrostowy + HEX/EEP + rozmiar
.\build.ps1 -Clean       # pełny rebuild od zera
.\build.ps1 -Upload       # build + wgranie (auto-detekcja CH340)
.\build.ps1 -Upload -Port COM5
```

**Krytyczne dla tego projektu (sprawdzone empirycznie):**

1. **Nigdy nie dodawaj `D:\Sloeber443\arduinoPlugin\tools\make` do PATH.**
   Sloeber trzyma tam własny `sh.exe`; jeśli `make` go znajdzie, potraktuje backslashe
   w ścieżkach (`.\core\core\main.cpp.o`) jako znaki ucieczki i build padnie z błędami typu
   `.corecoremain.cpp.o: No such file or directory`. `make.exe` wywołuj **pełną ścieżką**,
   a PATH ogranicz do `avr-gcc\bin` + `avrdude\bin` + systemu.
2. **Nie używaj `make ... -B`** (wymuszony rebuild). Wygenerowany makefile wchodzi wtedy
   w reguły wbudowane i próbuje kompilować `new.cpp` hostowym `g++`. Do pełnego rebuildu
   służy `build.ps1 -Clean`, które usuwa obiekty i `arduino.ar`.
3. **`make clean` nie działa** — reguła używa `rm -f`, którego nie ma w cmd.exe.
4. W projekcie **brakuje `makefile.defs`/`makefile.init`** (Sloeber generuje je w GUI),
   dlatego samo `make` tworzy tylko `.elf`, bez `.hex`. Reguły objcopy (HEX/EEP)
   odtwarza `build.ps1`.

Ręcznie (gdy trzeba):

```powershell
$env:PATH = "D:\Sloeber443\arduinoPlugin\packages\arduino\tools\avr-gcc\7.3.0-atmel3.6.1-arduino7\bin;" +
            "D:\Sloeber443\arduinoPlugin\packages\arduino\tools\avrdude\6.3.0-arduino17\bin;" +
            "C:\Windows\System32;C:\Windows"
& "D:\Sloeber443\arduinoPlugin\tools\make\make.exe" -C Release all
avr-size -C --mcu=atmega328p Release/ATU_500.elf
```

### Aktualny stan pamięci (build z 2026-11-11)

```
Program:   26318 B (80.3% Full)
Data:        601 B (29.3% Full)   <-- było 1649 B (80.5%) przed optymalizacją
```

Zapas na stos: ~1450 B. Wcześniejsze restarty (przy 80.5%) były najprawdopodobniej
przepełnieniem stosu — po optymalizacji ten powód powinien zniknąć.

**Skąd wzięła się oszczędność (nie powtarzaj tych błędów):**
- `BAND_BINS[]`, `CAP_PF[]`, `IND_NH[]` → `PROGMEM` + `pgm_read_*` (−162 B).
- Wszystkie literały w `Serial.print/println` i `lcd.print` → `F("...")` (−~890 B).
  `LiquidCrystal_I2C` dziedziczy po `Print`, więc **`lcd.print(F("..."))` działa**.
- Bufory I2C (`Wire`/TWI) dalej mają 32 B × 5 = 160 B. Zmniejszenie wymaga
  `-DBUFFER_LENGTH=16 -DTWI_BUFFER_LENGTH=16` w **globalnych** flagach kompilatora
  (`.cproject`), bo `Wire.cpp`/`twi.c` to osobne jednostki kompilacji — `#define`
  w szkicu ich nie obejmuje. Nie zrobiono: zysk 80 B nie był wart ryzyka.

Progi alarmowe: `Data` > 75% (1536 B) traktuj jako powód do natychmiastowej optymalizacji.

## Wgrywanie na Arduino Nano (Windows 11, PowerShell)

Najpierw wykryj port:

```powershell
Get-CimInstance Win32_SerialPort | Select-Object DeviceID, Description
```

Następnie (Old Bootloader = `57600`, `-D` = pomiń kasowanie EEPROM, żeby nie tracić zapisanych strojeń):

```powershell
avrdude -C "D:/Sloeber443/arduinoPlugin/packages/arduino/tools/avrdude/6.3.0-arduino17/etc/avrdude.conf" `
  -v -patmega328p -carduino -P COM14 -b 57600 -D `
  -Uflash:w:Release/ATU_500.hex:i
```

**Ważne:** przy wgrywaniu przez bootloader (`-c arduino`) `-D` nadal jest wskazane
(tyle, że i tak EEPROM chroni `EESAVE`, więc `-D` to już tylko druga linia obrony).
Przy **ISP/STK500v2 `-D` jest błędem** — patrz sekcja Sloeber niżej.

## Wgrywanie ze Sloebera (programator Pololu USB AVR Programmer v2.1)

Sprzęt: Pololu v2.1 wystawia **dwa** porty COM:

| Port | Opis | Do czego |
|---|---|---|
| `COM14` | Pololu ... **Programming Port** | ISP przez programator (STK500v2) |
| `COM15` | Pololu ... TTL Serial Port | zwykły UART do TX/RX płytki |

Uwaga: numeracja portów zmienia się — sprawdzaj przez
`Get-CimInstance Win32_SerialPort`, bo `COM14` bywał wcześniej portem CH340 Nano.

**Dwie różne akcje w Sloeberze** (to najczęstsza pułapka):

- **„Upload Sketch"** (żółta strzałka na głównym pasku) → `-c{upload.protocol}`,
  czyli dla Nano `-c arduino` (bootloader po serialu). Na porcie programatora
  kończy się to `avrdude: programmer is not responding`.
- **„Sloeber → Program"** (menu Sloeber, ewentualnie strzałka w górę na pasku
  „Sloeber Extra tools") → `-c{protocol} {program.extra_params}` i **tego używać**
  przy programatorze ISP.

Konfiguracja (jednorazowa):

1. Plik `D:\Sloeber443\arduinoPlugin\packages\arduino\hardware\avr\1.8.6\externalprogrammers.txt`
   (czytany obok `programmers.txt`) definiuje programator `pololu_stk500v2`:
   `protocol=stk500v2`, `program.extra_params=-P{serial.port} -b115200`.
   **Bez `-D`** — patrz niżej. Po zmianie tego pliku zrestartuj Sloebera.
2. Projekt → Properties → Arduino → **Upload protocol** = `Pololu USB AVR Programmer (STK500v2)`,
   **Port** = `COM14` (Programming Port).
3. Wgrywanie: menu **Sloeber → Program**.

**Uwaga: Sloeber czyta `*.sloeber.txt`, nie `*.txt`.**

Sloeber kopiuje `programmers.txt`, `externalprogrammers.txt`, `boards.txt`, `platform.txt`
do `programmers.sloeber.txt`, `externalprogrammers.sloeber.txt`, `boards.sloeber.txt`,
`platform.sloeber.txt` (klasa `WorkAround.MakeProgrammersSloeberTXT`) i **te kopie**
są źródłem ustawień. W kopii `{serial.port}` zamieniane jest na `${serial.port}`.
Efekt: edycja samego `*.txt` bywa ignorowana (stara definicja z `-D` żyła dalej
i trafiała do komendy mimo poprawionego pliku źródłowego).
Poprawiaj **oba** pliki — źródłowy i `.sloeber.txt`.

**Dlaczego bez `-D` przy ISP (sprawdzone empirycznie):**

`-D` wstrzymuje *chip erase*. Przy bootloaderze Arduino to działa, bo bootloader
sam kasuje strony przed zapisem. Przy ISP (STK500v2) nikt tego nie robi, a flash
da się programować tylko z 1→0 — strony wymagające 0→1 zostają stare. Objaw:

```
Warning: flash verification mismatch
  device 0x02 != input 0x03 at addr 0x0003
```

(w kośći siedział stary wsad). Bez `-D`: `25732 bytes of flash verified`.

**EEPROM chroni sprzętowo `EESAVE`, nie `-D`:**

- `hfuse = 0xD6` → bit3 EESAVE = 0 = **zapis EEPROM podczas chip erase zablokowany**.
- Test: `avrdude -e` (chip erase) → odczyt EEPROM → **0 różnych bajtów**.
- `lfuse = 0xFF`, `lock = 0xFF`.

Zapasowo: przed każdym ryzykownym wgraniem można zrobić kopię
`-U eeprom:r:Release\eeprom_backup.eep:i` i przywrócić `-U eeprom:w:...:i`
(format Intel HEX — `:i`, nie `:r`; plik `.bin` nie zadziała z `:i`).

Sprawdzone z terminala (avrdude 8.1, podmieniony w Sloeberze; stary config
zachowany jako `etc/avrdude_org.conf`):

```powershell
avrdude -C ".../etc/avrdude.conf" -c stk500v2 -p atmega328p -P COM14 -b 115200 `
  -U signature:r:-:h        # 0x1E 0x95 0x0F = ATmega328P (test, nic nie zapisuje)
```

`-b` nie ma znaczenia dla portu Programming (USB CDC), działa 57600 i 115200.

## Git

- Repo w katalogu projektu. Historia: `git log --oneline -15`.
- Commity po polsku, opisowo, z numerem wersji (np. `1.9 poprawiony factor freq`).
- `Release/`, `core/`, `libraries/`, `.settings/` są w `.gitignore` — nie commituj artefaktów budowania.

## Zasady współpracy z asystentem

- Odpowiadaj po polsku.
- Przed refaktorem większego fragmentu najpierw pokaż plan.
- Zmieniaj kod minimalnie i w stylu otoczenia: komentarze po polsku;
  `ATU_500.ino` używa **tabów**, pliki `.cpp`/`.h` — 4 spacji. Nie mieszaj stylu w obrębie funkcji.
- Zawsze po zmianach: `.\build.ps1` i podaj wynik `avr-size`.
- Nie zgaduj zachowania sprzętu — jeśli logika zależy od kalibracji (CAP_PF, IND_NH, FREQ_CAL_FACTOR), zapytaj użytkownika.
