# AGENTS.md — ATU_500

Kontekst projektu dla asystenta AI (OpenCode). Czytaj ten plik przed każdą zmianą w kodzie.

## Czym jest projekt

Automatyczna skrzynka antenowa (ATU) 500 W na **ATmega328P** — goła kość
**wlutowana bezpośrednio w PCB sterownika** (nie ma modułu Arduino Nano ani
konwertera USB). Inspirowana ATU-100 N7DDC oraz algorytmem strojenia K6JCA.
Kod w C++ pod AVR, budowany **`arduino-cli` + `avr-gcc`** na Linuksie (WSL
Ubuntu), rdzeń `arduino:avr@1.8.6` — ten sam kompilator (7.3.0-atmel3.6.1),
którego używał Sloeber, więc rozmiary `avr-size` są porównywalne z historią.

- **Procesor:** ATmega328P, 16 MHz, 5 V — na PCB, bez modułu Nano
- **Bootloader:** **brak** — programowanie **wyłącznie ISP**; nie ma portu
  serial/CH340 do wgrywania przez bootloader
- **Programator:** Pololu USB AVR Programmer v2.1 — **Programming Port**;
  w WSL jako `/dev/atu-isp` (reguła udev), po `usbipd attach` z Windows
  (patrz sekcja o wgrywaniu)
- **Środowisko:** WSL2 Ubuntu 26.04, projekt na ext4 (`~/projekty/ATU_500`),
  `arduino-cli` 1.6.0 w `~/.local/bin`, rdzeń w `~/.arduino15`,
  biblioteki w `~/Arduino/libraries`. Sloeber 4.4.3 (**Windows**) jest
  używany **tylko do oglądania** kodu przez `U:` — buduje wyłącznie
  `./build.sh` (patrz sekcja „Sloeber")

**Stan:** 2.0 WIP — przebudowa trybu AUTO: **bank = slot anteny** (0..2),
zapamiętywanie banku per pasmo w EEPROM, automatyczne szukanie innej anteny
przy SWR ≥ 3.0 (patrz `git log` i nagłówek `ATU_500.ino`, wpis `2.0 WIP cd.`).

## Struktura plików

| Plik | Rola |
|---|---|
| `ATU_500.ino` | Główny szkic: UI/LCD, przyciski, pomiar mocy i SWR, mostek sprzętowy dla algorytmu, tryb AUTO, EEPROM |
| `ATU_500.h` | Piny, stałe czasowe, deklaracje funkcji publicznych z `.ino` |
| `atu_tune.cpp/.h` | Algorytm strojenia K6JCA, niezależny od Arduino (komunikacja przez strukturę `atu_hw_t`) |
| `atu_eeprom.cpp/.h` | Zapis/odczyt ustawień i banków w EEPROM |
| `build/` | Katalog budowania `arduino-cli` (obiekty, `.elf`, `.hex`, `.eep`) — **nie commitowany** |
| `Release/` | Katalog budowania **Sloebera** (Windows, przez `U:`); nieużywany przez `build.sh` — nie commitowany |
| `build.sh` | Build / `--clean` / `--upload` (ISP przez Pololu) z terminala — odtwarza HEX/EEP, podaje `avr-size` |
| `tools/eep_dump.py` | Analiza zrzutu EEPROM (binarny lub Intel HEX) → raport: banki = sloty anten, `last_bin`, `last_bank`, `bootcount`, walidacja |
| `dumps/` | Zrzuty EEPROM/flasha z chipa (`eeprom_YYYY-MM-DD.*`, raporty `eep_dump.py`) — **poza katalogiem build**, bo `--clean` je kasuje; katalog nie jest commitowany |

Biblioteki: `LiquidCrystal_I2C` (LCD 16x2, I2C 0x27), `Adafruit_MCP23X08` (ekspandery MCP, magistrala I2C),
`Bounce2` (debounce przycisków). Instalacja (raz, wersje sprawdzone 2026-11-15):

```bash
arduino-cli lib install "LiquidCrystal I2C" Bounce2 "Adafruit MCP23017 Arduino Library"
# LiquidCrystal I2C 1.1.2, Bounce2 2.71.0, Adafruit MCP23017 2.3.2, Adafruit BusIO 1.17.4
```

Zależności core: `Wire`, `SPI`, `EEPROM`. `FreqCounter` — **nieużywana**: pomiar
częstotliwości jest zrobiony w `ATU_500.ino` (Timer1 = licznik T1, Timer2 OVF =
brama 10,24 ms). Nie dodawać jej ponownie (kolizja `TIMER2_COMPA`).

## Zasady pisania kodu (ATmega328P — tylko 2048 B SRAM)

1. **Oszczędzaj SRAM:**
   - Nigdy nie używaj klasy `String`. Używaj `char[]` + `snprintf()`.
   - Stałe napisy w `Serial.print()`/LCD opakowuj w `F("...")`.
   - Duże tablice stałych → `PROGMEM` (+ `pgm_read_*`).
2. **AVR-GCC / C++:**
   - Każdy `.cpp` zaczyna się od `#include "Arduino.h"`.
   - W szkicu `.ino` **`#include <Arduino.h>` musi być na początku**, przed
     stałymi używającymi `uint16_t` itp. — `arduino-cli` nie dokleja nagłówka
     na początek pliku (Sloeber doklejał do `sloeber.ino.cpp`, więc błąd był
     niewidoczny do 2026-11-15).
   - Prototypy funkcji przed użyciem albo w pliku `.h`.
   - Funkcje `static` w `.ino` bywają problematyczne przy łączeniu — patrz komentarz w `ATU_500.h` (`update_leds`).
3. **Konfiguracja budowania:** build bierze **wszystkie** `.ino`/`.cpp`/`.h`
   z katalogu szkicu, więc nowy plik źródłowy wystarczy dodać do katalogu.
   `.cproject` / `.project` / `.sproject` / `.settings/` to konfiguracja
   Sloebera (używany **tylko do oglądania** kodu, patrz niżej) — nie buduj
   przez niego i nie poprawiaj ich ręcznie.
   Nowe biblioteki: `arduino-cli lib install "<nazwa>"` (i dopisz wersję wyżej).
4. **Historia wersji:** po zmianach funkcjonalnych dopisz wpis w nagłówku `ATU_500.ino`
   (sekcja „Historia zmian”, format `1.9 (RRRR-MM-DD)` + lista zmian).

## Budowanie (terminal, WSL/Linux)

Używaj gotowego skryptu:

```bash
./build.sh                 # build przyrostowy + HEX/EEP + rozmiar
./build.sh --clean         # pełny rebuild od zera (rm -rf build)
./build.sh --upload        # build + wgranie ISP (auto-detekcja Programming Port Pololu)
./build.sh --upload -p /dev/atu-isp
```

Instalacja toolchainu (jednorazowo, bez `sudo` — wszystko w katalogu domowym):

```bash
curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | sh   # ~/.local/bin
arduino-cli core install arduino:avr@1.8.6
arduino-cli lib install "LiquidCrystal I2C" Bounce2 "Adafruit MCP23017 Arduino Library"
```

**Dlaczego `arduino:avr@1.8.6`, a nie `gcc-avr` z apt:** rdzeń 1.8.6 ciągnie
`avr-gcc 7.3.0-atmel3.6.1` — dokładnie ten sam, którym budował Sloeber. Dzięki
temu rozmiary z historii projektu (28438 B / 629 B) są porównywalne. `gcc-avr`
z Ubuntu to 14.2.0 — inny kompilator, inne rozmiary, traci się odniesienie.

Ręcznie (gdy trzeba):

```bash
arduino-cli compile --fqbn arduino:avr:nano:cpu=atmega328 --warnings none \
    --build-path build .
avr-objcopy -O ihex -R .eeprom build/ATU_500.ino.elf build/ATU_500.hex
```

`--warnings none` = odpowiednik `-w`, którego używał Sloeber (kod ma dużo
rzutowań `(float)`, ostrzeżenia tylko szumią). `--build-path build` trzyma
artefakty poza `.gitignore`-owanym katalogiem domowym. **`Release/` jest
zarezerwowany dla Sloebera** — `build.sh` go nie dotyka.

### Aktualny stan pamięci (build z 2026-11-15, `arduino-cli` 1.6.0)

```
Program:   28430 B (86.8% Full)   <-- 28438 B w Sloeberze (różnica 8 B = inny wrapper .ino)
Data:        724 B (35.4% Full)   <-- 629 B w Sloeberze! +95 B = nowsze wersje bibliotek
```

**Uwaga: `Data` wzrosło o 95 B względem Sloebera.** Program jest praktycznie
identyczny (−8 B), więc to nie kod, a **biblioteki**: w Sloeberze pochodziły
z `C:\Users\witol\Documents\Arduino\libraries` (nieznane wersje), teraz są
z indexu Arduino — `Bounce2 2.71` (3 obiekty `Bounce` po 24 B) i Adafruit
MCP23017 2.3.2 są więksi od poprzedników. To nie regres kodu: nie ruszaj
`BAND_BINS`/`CAP_PF`/`IND_NH` „w ramach rekompensaty".

**Procenty `avr-size` liczone są do CAŁEJ pamięci kostki** i w tym projekcie
są **rzeczywistym** zużyciem, bo **nie ma bootloadera** (całe flash jest
aplikacji):

- `Program` → `.text + .data` w odniesieniu do **32 768 B** flasha,
- `Data` → `.data + .bss + .noinit` w odniesieniu do **2 048 B** SRAM.

Obecnie wolne **~4,3 kB** flasha. Gdyby kiedyś wkładać kość z bootloaderem
Arduino, od 32 768 B trzeba odjąć 512 B (optiboot) lub 2 048 B (stary
ATmegaBOOT); `avr-size` nadal liczyłby procent od 32 768 B, czyli
**zawyżałby zapas** (86% zamiast ~92%).

Nagłówek LCD przy starcie: górna linia = `FW_VERSION`, dolna = `FW_DATE`
(definicje w `ATU_500.ino`, aktualizować razem z „Historią zmian").

**Górna linia LCD ma dokładnie 16 znaków** (`show_pwr()`) i nie wolno jej
przekroczyć: `PWR=` (4) + moc **zawsze 4 znaki** (`print_power_w`: `0.00`,
`12.3`, ` 100`) + `W` (kolumna 8) + znacznik bypassu (`_` albo spacja) +
pole 6 znaków (Ls/Cp w trybie 0, częstotliwość w trybie 1 — kolumny 10..15).
Nie dodawać spacji przed polem — 17. znak nie mieści się na ekranie i ginie
ostatnia litera jednostki („pF" → „p", „uH" → „u"), a przy mocy ≥ 100 W
(3 cyfry) całe pole przesuwa się o kolumnę.

**Wiarygodny jest tylko `./build.sh --clean`.** Buildy przyrostowe z LTO
potrafią podać zawyżony rozmiar `Data` (w Sloeberze np. 637 B zamiast 629 B) —
różnica to pozostałości po poprzedniej wersji w `build/`.

Zapas na stos: ~1324 B (2048 − 724). Wcześniejsze restarty (przy 80.5%) były
najprawdopodobniej przepełnieniem stosu — po optymalizacji ten powód powinien
zniknąć. Wzrost flash o ~1,3 kB w 2.0 WIP cd. to głównie napisy `DEBUG`
(auto-check / auto-search). Histereza binów + hold TX to +410 B, własny
licznik częstotliwości +320 B.

**Skąd wzięła się oszczędność (nie powtarzaj tych błędów):**
- `BAND_BINS[]`, `CAP_PF[]`, `IND_NH[]` → `PROGMEM` + `pgm_read_*` (−162 B).
- Wszystkie literały w `Serial.print/println` i `lcd.print` → `F("...")` (−~890 B).
  `LiquidCrystal_I2C` dziedziczy po `Print`, więc **`lcd.print(F("..."))` działa**.
- Bufory I2C (`Wire`/TWI) dalej mają 32 B × 5 = 160 B. Zmniejszenie wymaga
  `-DBUFFER_LENGTH=16 -DTWI_BUFFER_LENGTH=16` w **globalnych** flagach kompilatora
  (`arduino-cli compile --build-property "compiler.cpp.extra_flags=..."`), bo
  `Wire.cpp`/`twi.c` to osobne jednostki kompilacji — `#define` w szkicu ich nie
  obejmuje. Nie zrobiono: zysk 80 B nie był wart ryzyka.

Progi alarmowe: `Data` > 75% (1536 B) traktuj jako powód do natychmiastowej optymalizacji.

## EEPROM i banki (2.0)

**Bank = slot anteny** (0, 1, 2), a nie historia FIFO. Trzy anteny mogą mieć
zapamiętane własne ustawienia Ls/Cp/config w tym samym binie. Pełne strojenie
**nie przesuwa** banków — pisze do slotu pustego, potem najgorszego zmierzonego,
potem do slotu bieżącej anteny (`applied_bank`), a dopiero na końcu do 0.

Mapa EEPROM (`atu_eeprom.h`):

| Adresy | Rozmiar | Zawartość |
|---|---|---|
| `0..1007` | 1008 B | 112 binów × 3 banki × 3 B (cfg/Ls/Cp); adres = `bin*9 + bank*3` |
| `1008..1018` | 11 B | `last_bin` per pasmo (`BAND_160..BAND_6`), `0xFF` = brak |
| `1019..1020` | 2 B | `bootcount` (uint16) |
| `1021..1023` | 3 B | `last_bank` per pasmo — 2 bity/pasmo, `3` = brak (`eeprom_get_last_bank`) |

Biny `0..100` to biny częstotliwościowe, `101..111` to biny Band Data
(`bin_band()` mapuje je wprost na pasmo). Wszystkie zapisy idą przez
`EEPROM.update()` — zmiana wartości tylko przy różnicy.

**Uwaga sprzętowa: Ls bit 7.** Na pozycji 7 przekaźnika Ls **nie ma cewki**
— jest kawałek drutu (zwora), więc ten bit musi być zawsze 0:
- `max_ls = 0x7F` dla 160/80/60 m (wcześniej 0xFF — algorytm przeszukiwał
  martwe kombinacje, ~2× krótsze strojenie na dole),
- maska `ls &= 0x7F` w `set_relays()` — stare wpisy z bitem 7 nie zamkną
  tego przekaźnika (również gałąź `L_invert`: `~ls & 0x7F`),
- `eeprom_bin_read()` i `eeprom_bin_write()` normalizują bit 7 do 0,
- `compute_ls_nh()` (LCD) i `ls_to_nh()` w `tools/eep_dump.py` liczą
  indukcyjność tylko z bitów 0..6 (już wcześniej).

**Wybór banku przy wczytaniu** (`load_bin_bank()`):
1. bank zapamiętany w RAM dla tego binu (ostatnio zaakceptowany przy TX),
2. `last_bank` pasma z EEPROM (przetrwa restart),
3. pierwszy ważny bank (0→1→2).

**Zapamiętywanie** (`remember_bank(bin, bank)`): RAM per bin + EEPROM
`last_bank`/`last_bin` per pasmo. Wywoływane tylko po akceptacji SWR
(TUNE, auto-load, auto-search, BYPASS).

**Auto-szukanie przy SWR ≥ 3.0** (stałe w `ATU_500.ino`):
- ochrona PA (`tune_request(true)` + „Strojenie!") działa natychmiast,
- próba innych banków dopiero po `AUTO_SEARCH_MIN_TX_MS` (400 ms) ciągłej
  nośnej — krótkie elementy CW nie są blokowane; czas liczony od początku
  **ciągłej** nośnej (`rf_since_ms`) i tylko przy obecnym RF, więc przerwa
  w SSB nie odpala szukania,
- nie częściej niż co `AUTO_BANK_SEARCH_COOLDOWN_MS` (10 000 ms);
  `last_bank_search_ms == 0` omija cooldown przy pierwszej próbie,
- pomiar w auto-searchu używa `measure_swr_for(..., require_power=false)` —
  bez czekania na ≥10 W (inaczej ATU zawisłoby po zdjęciu nośnej);
  `abort_requested()` poza TUNE zwraca `adc_fwd < 50`.

**Histereza wyboru binu** (`freq_to_bin_ex(freq, cur_bin)`, `BIN_HYST_HZ` = 5 kHz):
pomiar częstotliwości ma LSB 800 Hz (bramka 10 ms × dzielnik 8), a w SSB
dochodzi modulacja — przy granicy binu wynik skakał tam i z powrotem
(40 m: 7.145 MHz → bin 32 ↔ 33, klepanie przekaźnikami co zdanie).
Reguła: przejście w górę idzie wg tabeli nominalnej (`BAND_BINS`), a powrót
w dół dopiero, gdy częstotliwość spadnie o `BIN_HYST_HZ` poniżej dolnej
granicy binu, który jest na przekaźnikach (`applied_bin`). `applied_bin`
jest więc **odniesieniem histerezy** — nie zeruj go bez powodu (np. po BYPASS
przestaje działać, co jest OK). `current_band`/Band Data bez zmian.

**Histereza czasowa detekcji TX** (`TX_STOP_HOLD_MS` = 500 ms): TX startuje
natychmiast przy pierwszym RF, ale kończy się dopiero po 500 ms ciszy.
Wcześniej każda przerwa między sylabami dawała `TX stop`/`TX start`,
a to resetowało `auto_load_done` i klikało `TUNE_REQUEST` (drugie źródło
przełączeń przy nadawaniu SSB). Uwaga: tłumik 6 dB gaśnie teraz do 500 ms
po ostatnim RF — bez znaczenia, bo w tym czasie nie ma nośnej.

**Pomiar częstotliwości** (`freq_update(rf_now)`): Timer1 (16 bit) liczy impulsy
T1 = D5 za zewnętrznym dzielnikiem /8, a Timer2 (przerwanie przepełnienia,
preskaler 64 → 1,024 ms) odmierza bramę 10,24 ms (`FREQ_GATE_TICKS`).
Zasady, które wynikają z błędów z 2026-11-12:

- brama startuje **tylko przy obecnej nośnej** — wcześniej startowała w ciszy
  i gdy SSB zaczynał się w środku bramy, wynik był zaniżony o brakujący
  ułamek (2% = 150 kHz → bin 27 zamiast 32),
- wynik jest ważny, gdy nośna jest na starcie **i** na końcu bramy,
- mediana 3 próbek (`FREQ_SAMPLES`), które muszą wypaść w tym samym binie
  albo w dwóch sąsiednich — próg jest **binowy**, nie w Hz (biny mają
  15 kHz na 60 m i 56 kHz na 10 m), więc jitter kilku kHz nie blokuje
  pomiaru, a "urwana" brama (kilka % błędu = 1..5 binów) jest odrzucana;
  przy QSY trzeba ~3 bramek (~66 ms), zanim bin się zmieni,
- LSB = `FREQ_DIVIDER / gate` = **800 Hz**. Skracanie bramki **pogarsza**
  rozdzielczość (1 ms → 8 kHz), wydłużanie poprawia (20 ms → 400 Hz).
- **nie używać biblioteki `FreqCounter`**: jej `start()` wyłącza Timer0, przez
  co `millis()` traci ~9 ms na każde 22 ms (timeouty biegły ~2x za wolno),
  a brama startowała niezależnie od RF. Własny ISR używa `TIMER2_OVF_vect`,
  bo `TIMER2_COMPA_vect` należał do biblioteki — kolizja wektorów kończy
  build błędem. Biblioteka jest **usunięta z projektu** (2026-11-12);
  nie dodawać jej ponownie.
- **preskaler Timer2 64 to SAMO `1<<CS22` (bity 100)**. `CS22|CS21` (110) to
  preskaler **256** → przepełnienie co 4,096 ms, brama 40,96 ms i pomiar
  **4x za duży** (objaw z 2026-11-12: 7,024 MHz → 28,087 MHz, czyli bin 61
  z 10 m; auto-load wybierał biny z niewłaściwego pasma).

**Kalibracja częstotliwości** (`FREQ_CAL_FACTOR` = **0.999841**) — jeden mnożnik
skali: `f = raw × FREQ_DIVIDER / brama × FREQ_CAL_FACTOR`. Ponieważ brama jest
podstawiona do wzoru, **zmiana długości bramy nie wymaga rekalibracji**
(starsza wersja: brama 10,000 ms → teraz 10,240 ms, ta sama stała). Stała
kompensuje kryształ ATmegi (~500 ppm, brama liczona z jego 16 MHz) i ew. błąd
dzielnika — nie tor RF. Wartość 0.999841 dopasowana przez użytkownika
(2026-11-12) na nośnej 7.024 MHz — zgadza się ze wskazaniem radia.

Jak sprawdzić: przycisk MODE przełącza górną linię LCD na częstotliwość
(`print_freq_mhz`, rozdzielczość 1 kHz). Nadać nośną o znanej częstotliwości
(CW/FT8, np. 7.074 MHz wg wskazania radia) i porównać. Rekalibracja: ustawić
`FREQ_CAL_FACTOR = 1.0`, odczytać zmierzone M, wpisać `F_znane / M`.

Dokładność bezwzględna mało tu jednak waży: bin ma 15…56 kHz, a histereza
dodaje 5 kHz, więc błąd rzędu 0,05% (3,5 kHz na 40 m) jest bez znaczenia —
istotne jest tylko, żeby przy granicy binu pomiar nie „drgał" (od tego jest
mediana + histereza).

Podgląd zawartości EEPROM (w tym banków i `last_bank`):

```bash
# zrzut z chipa (ISP) — nazywaj inaczej niż artefakt budowania!
avrdude -c stk500v2 -p atmega328p -P /dev/atu-isp -b 115200 \
  -U eeprom:r:dumps/eeprom_2026-11-15.eep:i
python3 tools/eep_dump.py dumps/eeprom_2026-11-15.eep -o dumps/raport.txt
```

(`avrdude` z rdzenia: `~/.arduino15/packages/arduino/tools/avrdude/6.3.0-arduino17/bin/avrdude`
+ `-C .../etc/avrdude.conf`; albo systemowy z `sudo apt install avrdude`.)

**Build nadpisuje `build/ATU_500.eep`** (objcopy z `.elf`, pusty obraz) —
nie trzymaj tam zrzutów z chipa. Zrzuty trzymaj w `dumps/` pod datą
(`eeprom_YYYY-MM-DD.eep`) i nie polegaj na `build/`, bo `--clean` go kasuje.

Skrypt sam wykrywa format (binarny / Intel HEX) i waliduje `last_bin`
(dozwolony też bin Band Data `101+pasmo`) oraz to, czy `last_bank`
wskazuje istniejący wpis. Wpisy ze starym bitem 7 w Ls są wypisane
w sekcji `UWAGA`. Działa na `python3` z Ubuntu (sprawdzone: 3.14).

## Wgrywanie (tylko ISP — programator Pololu, STK500v2)

**W kości nie ma bootloadera**, więc nie ma wgrywania po serialu: `-c arduino`
(bootloader) nie zadziała. Jedyna droga to **ISP przez programator Pololu**.

Najprościej:

```bash
./build.sh --upload                 # build + wgranie, /dev/atu-isp (udev) lub /dev/ttyACM*
./build.sh --upload -p /dev/atu-isp # ręcznie, gdy auto-detekcja zawiedzie
```

Ręcznie (to samo, co robi skrypt):

```bash
ls -l /dev/atu-isp                  # stała nazwa z reguły udev (albo /dev/ttyACM*)
avrdude -C ~/.arduino15/packages/arduino/tools/avrdude/6.3.0-arduino17/etc/avrdude.conf \
  -p atmega328p -c stk500v2 -P /dev/atu-isp -b 115200 \
  -U flash:w:build/ATU_500.hex:i
```

**Bez `-D`** — `-D` wstrzymuje *chip erase*, a przy ISP (STK500v2) nikt nie
kasuje stron przed zapisem. Flash da się programować tylko z 1→0, więc strony
wymagające 0→1 zostają stare. Objaw:

```
Warning: flash verification mismatch
  device 0x02 != input 0x03 at addr 0x0003
```

(w kości siedział stary wsad). Bez `-D`: `28430 bytes of flash verified`.

**EEPROM chroni sprzętowo `EESAVE`, nie `-D`:**

- `hfuse = 0xD6` → bit3 EESAVE = 0 = **zapis EEPROM podczas chip erase zablokowany**.
- Test: `avrdude -e` (chip erase) → odczyt EEPROM → **0 różnych bajtów**.
- `lfuse = 0xFF`, `hfuse = 0xD6`, `efuse = 0xFD`.
- `lock = 0x3F` (odczyt 2026-11-15 przez STK500v2; wcześniej notowano `0xFF`).
  Znaczące są bity 2..0 (LB2..LB0) = `111` = **brak blokady odczytu/zapisu**
  flasha i EEPROM; wyższe bity (BLB) nie mają znaczenia, bo bootloadera nie ma.
  `0x3F` zamiast `0xFF` to najpewniej nieodczytywane bity 7..6 — nie zmienia
  zachowania (weryfikacja flasha i zapis EEPROM działają).

Zapasowo: przed każdym ryzykownym wgraniem można zrobić kopię
`-U eeprom:r:dumps/eeprom_backup.eep:i` i przywrócić `-U eeprom:w:...:i`
(format Intel HEX — `:i`, nie `:r`; plik `.bin` nie zadziała z `:i`).

### Porty programatora Pololu v2.1 (WSL)

Pololu v2.1 wystawia **dwa** interfejsy USB CDC. W Windows mają osobne porty
COM (`Programming Port` = COM14, `TTL Serial Port` = COM15), w WSL **żadnego**
nie widać, dopóki nie przypniesz go przez `usbipd-win`:

```powershell
usbipd list                                   # BUSID programatora (obecnie 6-4, 1ffb:00bb)
usbipd bind --busid 6-4                       # raz na dany port fizyczny — WYMAGA ADMINA
usbipd attach --wsl --busid 6-4               # Programming Port = ISP (admin niepotrzebny)
```

| Interfejs | W WSL | Stała nazwa (udev) | Do czego |
|---|---|---|---|
| Pololu ... **Programming Port** | `/dev/ttyACM0` | **`/dev/atu-isp`** | ISP przez programator (STK500v2) |
| Pololu ... TTL Serial Port | `/dev/ttyACM1` | **`/dev/atu-ttl`** | zwykły UART do TX/RX płytki (`Serial`, monitor) |

**Reguła udev — stałe nazwy i uprawnienia** (`tools/99-atu500-pololu.rules`).
Instalacja raz, wymaga `sudo` (agent nie ma), potem odłączenie/przypięcie USB:

```bash
sudo cp tools/99-atu500-pololu.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger --action=add --subsystem-match=tty   # albo usbipd detach/attach
ls -l /dev/atu-isp /dev/atu-ttl     # MODE=0666 -> działa też sesja agenta bez dialout
```

Reguła dopasowuje `ATTRS{idVendor}=="1ffb"`, `idProduct=="00bb"` i numer
interfejsu z **`ENV{ID_USB_INTERFACE_NUM}`** (`01` / `03`) — bez tego oba
interfejsy mają identyczny `ID_MODEL`, a numeracja `ttyACM*` zależy od
kolejności przypinania.

**Pułapka (2026-11-15): `ATTRS{bInterfaceNumber}` NIE działa.** udev wymaga,
żeby **wszystkie** `ATTRS{...}` z jednej reguły pasowały do **tego samego**
urządzenia nadrzędnego: `bInterfaceNumber` jest na węźle interfejsu
(`1-1:1.1`), a `idVendor`/`idProduct` na węźle urządzenia (`1-1`) — żaden
wspólny przodek nie ma obu i reguła po cichu nie pasuje. Objaw:
`udevadm test -v /sys/class/tty/ttyACM0` pokazuje
`ATTRS{bInterfaceNumber}=="01": Cannot read sysfs attribute` na poziomie `1-1`.
Dlatego numer interfejsu bierzemy z `ENV{ID_USB_INTERFACE_NUM}` (ustawia go
wbudowany `usb_id` w `60-serial.rules`, a nasz plik `99-*` idzie później).

`MODE=0666` jest celowe: usługa OpenCode startuje z WSL przed `usermod`
i nie ma grupy `dialout`; alternatywa to `MODE=0660` + praca po `su - $USER`.

**Stan 2026-11-15: działa** — po `reload-rules` + `trigger --action=add
--subsystem-match=tty` powstają `atu-isp -> ttyACM0` i `atu-ttl -> ttyACM1`
(oba `crw-rw-rw-`), bez `chmod` i bez odpinalnia USB. `./build.sh --upload`
samo wybiera `/dev/atu-isp` i zapisuje `28430 bytes of flash verified`,
EEPROM nietknięty (banki + `last_bank` bez zmian). Sam `trigger` wystarcza —
`usbipd detach/attach` potrzebny tylko po restarcie WSL.

Sprawdzone 2026-11-15 (usbipd-win 5.3.0):

- `usbipd.exe` leży w `C:\Program Files\usbipd-win\` i jest w **maszynowym**
  PATH — po instalacji **otwórz nowe okno PowerShell**, bo stare ma PATH
  z pamięci (`usbipd : The term 'usbipd' is not recognized`). Awaryjnie:
  pełna ścieżka `& "C:\Program Files\usbipd-win\usbipd.exe" list`.
- `bind` bez podniesionych uprawnień kończy się `error: Access denied; this
  operation requires administrator privileges` — uruchom PowerShell jako
  administrator. `attach` admina nie wymaga.
- Jeśli `bind` ostrzega `Unknown USB filter 'hhdusbh64' may be incompatible`,
  użyj `usbipd bind --busid 6-4 --force`.
- BUSID zależy od **fizycznego portu USB** (przepięcie do innego gniazda =
  nowy BUSID, ale `bind` zostaje przy starym porcie).
- Po `attach` urządzenie znika z Windows — do `avrdude.exe`/Sloebera po stronie
  Windows trzeba je najpierw `usbipd detach`.
- Uprawnienia: **nic nie trzeba robić** — reguła udev ustawia `MODE=0666`,
  więc `avrdude` działa także z sesji agenta (usługa OpenCode startuje z WSL
  przed `usermod` i nie ma grupy `dialout`). Wcześniejsze obejścia
  (`usermod -aG dialout`, `su - $USER`, `chmod a+rw`) są już zbędne;
  `sg`/`newgrp` w Ubuntu 26.04 zresztą nie istnieją.
- Numeracja `ttyACM*` zależy od kolejności przypinania, a w WSL `udev` daje
  **ten sam** `ID_MODEL` dla obu interfejsów, więc rozpoznajemy po numerze
  interfejsu USB: **Programming Port = para 0/1** (niższy numer),
  TTL Serial = para 2/3. Sprawdzone: `ttyACM0` → `bInterfaceNumber=01`,
  `ttyACM1` → `03`. `build.sh` bierze najpierw `/dev/atu-isp` (jeśli reguła
  jest zainstalowana), a bez niej najniższy numer; `-p` pozwala wymusić.
- `-b` nie ma znaczenia dla portu Programming (USB CDC), działa 57600 i 115200.

**Stan 2026-11-15: działa** — `usbipd bind` (admin, `--force` przy ostrzeżeniu
o `hhdusbh64`) → `usbipd attach --wsl --busid 6-4` → `./build.sh --upload`
zapisało `28430 bytes of flash verified`, EEPROM przeżył (EESAVE).

- **Płytka musi być zasilona** (`Vtarget` ≈ 5.0 V). Bez zasilania programator
  odpowiada (`Firmware Version 2.10`), ale podaje `Vtarget : 1.2 V`, a `avrdude`
  kończy `stk500v2_command(): command failed` / `initialization failed, rc=-1`
  — to nie błąd portu ani uprawnień. Szybki test: `-U flash:v:build/ATU_500.hex:i`
  (nic nie zapisuje) i `-v` w celu odczytu `Vtarget`.
- Zrzut EEPROM po wgraniu 2026-11-15 (`dumps/eeprom_2026-11-15_po_wgraniu.*`)
  potwierdził, że banki i `last_bank` przetrwały zapis flasha.

- `attach` **nie przeżywa** restartu WSL/Windows — po `wsl --shutdown` trzeba
  `usbipd attach` ponownie (BUSID 6-4 dla tego samego gniazda USB).
- Sesja agenta (usługa OpenCode) startuje przy starcie WSL i **nie ma** grupy
  `dialout`, ale dzięki `MODE=0666` z reguły udev `avrdude` działa z niej bez
  przeszkód (sprawdzone: wgranie i weryfikacja z agenta 2026-11-15).
  Bez reguły udev objaw to `Permission denied` na `/dev/ttyACM0`; wtedy
  wgrywaj w swojej powłoce (`su - $USER`) albo doraźnie
  `sudo chmod a+rw /dev/ttyACM0` (wraca po odłączeniu USB).
- Podgląd `Serial` (115200) idzie przez drugi interfejs,
  `/dev/atu-ttl` (`/dev/ttyACM1`, TTL Serial); ISP go nie zajmuje:
  `stty -F /dev/atu-ttl 115200 raw -echo && cat /dev/atu-ttl`.

Sprawdzenie łączności (nic nie zapisuje):

```bash
avrdude -C ~/.arduino15/packages/arduino/tools/avrdude/6.3.0-arduino17/etc/avrdude.conf \
  -c stk500v2 -p atmega328p -P /dev/atu-isp -b 115200 -U signature:r:-:h
# 0x1E 0x95 0x0F = ATmega328P
```

Awaryjnie (gdy `usbipd` nie działa): `avrdude.exe` z Windows przez interop —
`/mnt/c/...avrdude.exe -P COM14`; wtedy działa numeracja COM z Windows.

## Sloeber (Windows) — tylko do oglądania kodu

Build, wgrywanie i testy robimy z WSL (`./build.sh`). Sloeber 4.4.3
(`D:\Sloeber443\sloeber-ide.exe`, Eclipse 4.30) zostaje jako **przeglądarka
kodu i podglądarka zmian** — nie jest źródłem prawdy o tym, czy projekt się
kompiluje.

| Element | Wartość |
|---|---|
| Workspace | `C:\Users\witol\Documents\sloeber_ubuntu` (projekt ATU_500 już dodany) |
| Lokalizacja projektu | `U:\home\witek\projekty\ATU_500` |
| Mapowanie `U:` | `\\wsl.localhost\Ubuntu` (Plan 9, `net use` w Windows) |

Zasady, żeby Sloeber nie psuł repo:

- **Nie budować w Sloeberze**: `Project → Build Automatically` **wyłączone**.
  Auto-build zapisuje swoje artefakty do `Release/` (stąd osobny katalog dla
  `arduino-cli` — `build/`) i generuje `Release/makefile` ze ścieżkami
  `D:\Sloeber443\...` oraz `C:\Users\witol\Documents\Arduino\libraries`.
- Sloeber przy otwarciu/zapisie potrafi przepisać `.cproject` / `.sproject`
  (dopisuje swoje ścieżki bibliotek). Jeśli po sesji w Sloeberze `git status`
  pokaże te pliki zmienione, a nie było zamiaru ich zmieniać:
  `git checkout -- .cproject .sproject`.
- Edycja plików **tylko z Linuksa** (OpenCode/edytor w WSL). Edycja przez
  `U:`/`\\wsl$\...` psuje uprawnienia, wydajność i końcówki linii
  (`.gitattributes` trzyma `eol=crlf`, ale zapis z Windowsa omija gita).
- Zrzuty z chipa i `Release/` **nie są commitowane** (`.gitignore`).

### Fałszywe błędy CDT: „Method 'print' could not be resolved"

Objaw: po otwarciu projektu Sloeber pokazuje **~200 błędów**, praktycznie
wszystkie na `.print` / `.println` (`lcd.print(buf);` itd.), mimo że
`./build.sh` kompiluje bez ostrzeżeń. To **nie jest błąd kodu**.

Przyczyna: `Print.h` z core zaczyna się od `#include <inttypes.h>` i
`#include <stdio.h>`. W Sloeberze nigdy nie budujemy, więc `Release/` i
`makefile` nie istnieją, a jedyny provider ustawień języka
(`Arduino Compiler Settings`, `${COMMAND} -E -P -v -dD ...`) nie ma skąd
wziąć komendy kompilatora. Bez ścieżek wbudowanych avr-gcc te nagłówki nie
są znajdowane, klasa `Print` nie powstaje w indeksie, a `Print` jest bazą
dla `LiquidCrystal_I2C` **oraz** `Stream → HardwareSerial` — stąd błąd przy
każdym `lcd.print()` i `Serial.print()`.

Rozwiązanie (szczegóły w `tools/sloeber/README.md`): `.settings/language.settings.xml`
ma trzy `entry kind="includePath"` do katalogów avr-gcc 7.3.0 z pakietu
Sloebera, makra (`F_CPU`, `ARDUINO`, `ARDUINO_ARCH_AVR`, `ARDUINO_AVR_NANO`,
`__AVR_ATmega328P__`, `__IN_ECLIPSE__`) oraz provider z **literalną** ścieżką
`avr-g++.exe` zamiast `${COMMAND}` (działa bez builda). `.settings/` jest
w `.gitignore` i Sloeber potrafi ten plik przepisać — źródło prawdy leży
w repo, przywracanie:

```bash
cp tools/sloeber/language.settings.xml .settings/language.settings.xml   # przy zamkniętym Sloeberze
```

Po podmianie: `Project → C/C++ Index → Rebuild`. Kontrola: `Properties →
C/C++ General → Preprocessor Include Paths → Entries` pokazuje trzy ścieżki
avr-gcc, `Problems` (filtr C/C++) jest pusty, `F3` na `lcd.print` prowadzi
do `Print.h`. Jeśli zmieni się wersja toolchainu w Sloeberze, podmień
`7.3.0-atmel3.6.1-arduino7` w tym pliku.

**Druga przyczyna (ta większa): zindeksowany `build/`.** CDT indeksuje
**wszystko** w katalogu projektu, a `build/` zawiera kopie źródeł
(`build/sketch/ATU_500.ino.cpp`, `build/sketch/sloeber.ino.cpp`, biblioteki,
core). Każdy symbol istnieje więc w indeksie dwa razy i CDT zgłasza
`multiple definition of 'sample_fwd_ref(...)'`, `... 'mode_b'`,
`... '__vector_9'` itd. (w pliku markerów Eclipse było 58 takich), a w ślad
za tym lawina `Field ... could not be resolved` / `Invalid arguments ...`
— bo name lookup po zdublowanych definicjach przestaje działać. Objaw
diagnostyczny w `<workspace>/.metadata/.log`:

```
Indexed 'ATU_500' (44 sources, 114 headers) ... 0 unresolved inclusions;
24 syntax errors; 117 unresolved names (0,44%)
```

`0 unresolved inclusions` = ścieżki z `tools/sloeber/language.settings.xml`
działają; problem jest w zdublowanych źródłach.

Rozwiązanie: w `.cproject` (`sourceEntries`) jest wykluczenie
`build|Release|Debug|dumps|...` — dzięki temu indeks widzi tylko prawdziwe
źródła. Sloeber potrafi ten wpis zgubić przy przepisaniu `.cproject`; wtedy
przywróć go `git checkout -- .cproject` i przeindeksuj
(`Project → C/C++ Index → Rebuild`). Uwaga: `../build` nadal jest katalogiem
budowania `arduino-cli` — wykluczenie dotyczy tylko indeksu i nie zmienia
`build.sh`.

Trwałe rozwiązanie alternatywne: trzymać artefakty poza projektem
(`arduino-cli --build-path ~/.cache/atu500`) — wtedy Eclipse nie ma czego
dublować. Nie zrobione, bo `build/` jest częścią obecnej konwersji projektu
(`build.sh`, historia rozmiarów).

Zostaną jeszcze **ostrzeżenia Codan** w rodzaju `Unused static function
'correction'` / `Unused declaration of variable 'max_for_start'` — to nie są
błędy kompilacji (funkcje `static` w `.ino` bywają używane tylko zależnie od
`#ifdef DEBUG`). Można je wyciszyć: `Properties → C/C++ General → Code
Analysis → Use project settings` i odznaczyć *Unused static function* /
*Unused declaration*.

**Trzecia przyczyna: `.ino` parsowany bez prototypów.** CDT indeksuje
`ATU_500.ino` jako **osobny plik**, bez prototypów, które `arduino-cli`
dokleja do `build/sketch/ATU_500.ino.cpp`. Tak samo zachowa się `avr-g++`
uruchomiony na samym `.ino`:

```bash
avr-g++ -fsyntax-only -std=gnu++11 -mmcu=atmega328p -x c++ ATU_500.ino \
  -I.../cores/arduino -I.../variants/eightanaloginputs ...
# ATU_500.ino:1468: error: 'tune_request' was not declared in this scope
# ATU_500.ino:1419: error: 'measure_power_w' was not declared in this scope
```

Dlatego w `.ino` (za deklaracjami `Bounce`, ~linia 234) stoją trzy
prototypy:

```cpp
static inline void tune_request(bool active);
static float measure_power_w(void);
static void update_leds(float swr, bool has_rf);
```

Dla kompilacji są zbędne (rozmiar bez zmian: 28430 B), ale dzięki nim
samodzielny parse jest czysty i indeks nie generuje kaskady
„could not be resolved". Jeśli dojdzie funkcja używana przed definicją —
dopisz prototyp w tym samym miejscu.

**`update_leds` nie ma prawa być w nagłówku.** Jako `static` w `ATU_500.h`
dawał w indekserze `call of overloaded 'update_leds(float, bool)' is
ambiguous` (CDT widzi wtedy dwie deklaracje: z nagłówka i wygenerowaną
w `sloeber.ino.cpp`). Wcześniejsza próba `void update_leds(...)` bez
`static` kończyła się błędem linkowania, bo `.ino` ma definicję `static`.
Rozwiązanie: deklaracja tylko w `.ino` (blok prototypów wyżej), w nagłówku
komentarz — funkcja jest wewnętrzna dla szkicu i nic poza nim jej nie używa.

**Markery `multiple definition of ...` są ze starego builda Sloebera.**
Gdy Sloeber budował, `make` kompilował także kopie źródeł z `build/` i
wywalał `multiple definition of 'sample_fwd_ref(...)'`, `'mode_b'`,
`'__vector_9'` (razem z `make: *** [makefile:129: ATU_500.elf] Error 1`).
Takie markery nie mają przypisanego zasobu (są z konsoli), nie znikają po
przeindeksowaniu i trzeba je usunąć ręcznie: w `Problems` `Ctrl+A` →
prawy klik → `Delete`. Nie budować w Sloeberze (`build/` jest już
wykluczony z `sourceEntries`, więc teoretycznie nie wrócą).

## Git

- Repo w katalogu projektu. Historia: `git log --oneline -15`.
- Commity po polsku, opisowo, z numerem wersji (np. `1.9 poprawiony factor freq`).
- `build/`, `Release/`, `core/`, `libraries/`, `.settings/`, `.local/`, `dumps/`
  są w `.gitignore` — nie commituj artefaktów budowania ani zrzutów z chipa.
- **Końcówki linii:** `.gitattributes` ustawia `eol=crlf` dla całego tekstu,
  żeby pliki otwierały się poprawnie w Notatniku/Sloeberze na Windows;
  wyjątkiem są skrypty — `*.sh` **musi** mieć `eol=lf` (inaczej
  `bad interpreter: /bin/bash^M`). Nie dodawaj `*.sh` bez tego wyjątku.
- **Edytuj pliki tylko z Linuksa** (edytor/OpenCode w WSL). Edycja przez
  `\\wsl$\...` z Windows psuje uprawnienia i wydajność; przeniesienie projektu
  na `/mnt/c` dodatkowo rozjeżdża końcówki linii.

## Zasady współpracy z asystentem

- Odpowiadaj po polsku.
- Przed refaktorem większego fragmentu najpierw pokaż plan.
- Zmieniaj kod minimalnie i w stylu otoczenia: komentarze po polsku;
  `ATU_500.ino` używa **tabów**, pliki `.cpp`/`.h` — 4 spacji. Nie mieszaj stylu w obrębie funkcji.
- Zawsze po zmianach: `./build.sh` i podaj wynik `avr-size`.
- Nie zgaduj zachowania sprzętu — jeśli logika zależy od kalibracji (CAP_PF, IND_NH, FREQ_CAL_FACTOR), zapytaj użytkownika.

## OpenCode / model AI — wznowienie pracy i kopia sesji

Projekt jest rozwijany w **OpenCode TUI** (terminal, w WSL Ubuntu razem
z projektem). Binarka: `~/.opencode/bin/opencode` (v2.3.0, jest w `PATH`).
Konto OpenCode **nie jest potrzebne** — używany jest darmowy model
`opencode/deepseek-v4.1-flash-free` (free tier działa bez logowania).

### Gdzie leży historia (stan z 2026-11-15)

| Co | Gdzie |
|---|---|
| Sesje i wiadomości | `~/.local/share/opencode/opencode.db` (SQLite) |
| Logi | `~/.local/share/opencode/log/` (np. `opencode.log`) |
| Snapshoty/tool-output | `~/.local/share/opencode/{snapshot,tool-output,shell}/` |
| Konfiguracja sesji/modeli/MCP | `~/.config/opencode/opencode.json(c)` |
| Ustawienia TUI (theme, keybindy) | `~/.config/opencode/cli.json` |
| Stan usługi (hasło lokalnego API) | `~/.config/opencode/service.json` |

Ścieżki zawsze można potwierdzić: `opencode debug paths` (`data`, `config`,
`cache`, `state`, `db`, `log`). Wszystko jest **lokalne** — brak konta = brak
synchronizacji z chmurą. Sesja jest przypisana do katalogu projektu (tabela
`project_directory`), a model jest tylko **jednym polem** w rekordzie sesji
(`session_v2.model`), więc zmiana modelu nie kasuje historii.

**Historia z OpenCode Desktop (Windows) nie przeniosła się sama** — stara baza
(4 sesje z 10–13.11) leży w `~/backup/opencode-2026-11-13/opencode.db`.
Przeniesienie: zamknij TUI (`opencode service stop`), odłóż bieżącą bazę,
wstaw starą, uruchom `opencode session list`, w razie potrzeby
`opencode session export <id> > ses.json`, potem przywróć bieżącą bazę i
`opencode session import ses.json`. Prościej: zostaw ją jako archiwum —
`git log` i ten plik wystarczają do odtworzenia stanu.

### Gdy model zniknie z katalogu

Darmowe modele są „free for a limited time". Po usunięciu z katalogu:
sesja nadal się otwiera i historię można czytać, ale wysłanie wiadomości kończy
się `Model unavailable`. Wystarczy **wybrać inny model w tej samej sesji**
(selektor modelu / `/models`) — wybór dotyczy tylko bieżącej sesji, nie zmienia
konfiguracji, a cały kontekst rozmowy zostaje.

Kolejność wyboru następcy:

1. **Inny model free** — bez konta. Zero-retention mają: `glm-5.3-flash-free`,
   `minimax-m3.1-flash-free`, `mimo-v2.6-flash-free`, `nemotron-3.5-lightning-free`.
   **Unikać przy kodzie:** `iceman-free`, `inkling-2-small-free` (dane do treningu).
2. **Konto Console** (<https://opencode.ai/console>, rejestracja darmowa) —
   modele płatne pay-as-you-go (np. `deepseek-v4.1-flash` = $0.30/$1.20 za 1M
   tokenów) albo subskrypcja **Go** $10/mies. Alternatywa bez logowania:
   zmienna `OPENCODE_API_KEY` z kluczem Console.
3. **Własny klucz dostawcy** przez `/connect` (DeepSeek, OpenRouter, Gemini…) —
   wtedy katalog OpenCode przestaje mieć znaczenie.
4. **Model lokalny** — Ollama / LM Studio / vLLM są wykrywane automatycznie
   (`ollama/...`, `lmstudio/...`, `vllm/...`); offline, bez limitów.

### Najgorszy scenariusz: nowa sesja, inny model, zero historii

Projekt i tak jest odtwarzalny, bo stan trzyma repo:

1. Otwórz katalog `ATU_500` w OpenCode (nowa sesja).
2. Asystent czyta **ten plik** — piny, progi, procedury budowania/wgrywania,
   aktualne `avr-size`, zasady SRAM.
3. `git log --oneline -15` pokazuje stan i drogę dojścia (`d116ecd` = 2.0 WIP:
   szybkie AUTO, pamięć per-pasmowa).
4. `./build.sh` weryfikuje, że drzewo się kompiluje.

Dlatego **po każdej większej zmianie aktualizuj ten plik i nagłówek wersji
w `ATU_500.ino`** — to one są „pamięcią projektu", niezależną od modelu.

### Sesje: nazywanie i rytm pracy

**Nowa sesja** (przycisk „+" / `command.session.new`) = ten sam katalog projektu,
ale **pusty kontekst rozmowy**. Model nie pamięta wcześniejszych ustaleń, dopóki
nie wczyta `AGENTS.md`, `git log` i plików źródłowych. Stara sesja zostaje
nietknięta — nic nie jest usuwane.

**Powrót do sesji**: polecenie „Search sessions" w TUI, albo z terminala:

```bash
opencode session list                  # sesje w tym projekcie (bieżący katalog)
opencode session export ses_... > ses.json
opencode session import ses.json
```

**Nazywanie**: polecenie „Rename session". Domyślne tytuły
(`New session - 2026-11-11T...`) generuje tani model i bywają bez sensu —
warto zmienić na coś w stylu `ATU_500 2.0 WIP — AUTO, Band Data, Pololu ISP`.
Programowo: `opencode api patch /api/session/<id> --data '{"title":"..."}'`.

**Rytm pracy (dla szybkości):**

1. Jedna sesja = jedno zadanie (np. „160 m — nowe banki", potem osobno
   „dwie anteny — wybór banku").
2. Na koniec zadania: commit + krótki wpis w tym pliku i w nagłówku `ATU_500.ino`.
3. Logi z Serial wklejać **chudo** — tylko `TX start`, `Auto-load`, `Auto-check`;
   nie 200 linii `ADC: fwd_raw=0` (to kB kontekstu przy każdej wiadomości).

| | Nowa sesja | Kompaktowanie (automatyczne) |
|---|---|---|
| Historia | zostaje w starej sesji, nie jest wysyłana | streszczana przy limicie kontekstu |
| Straty | brak | streszczenie jest **stratne** (`keep.tokens` = 15k) |
| Kiedy | nowy temat / etap | sesja robi się za długa |

Sesja jest przypisana do **katalogu** (`session_v2.directory`). Przeniesienie
folderu projektu zostawia sesję przy starej ścieżce — służy do tego
`/api/session/{id}/move`, ale prościej nie przenosić.

### Kopia zapasowa sesji

Baza jest zablokowana, gdy działa usługa w tle — **najpierw zatrzymaj OpenCode**
(`opencode service stop` albo zamknij TUI i sprawdź `opencode service status`).
Kopiuj wszystkie trzy pliki (`-wal`/`-shm` zawierają najnowsze wiadomości):

```bash
src="$HOME/.local/share/opencode"
dst="$HOME/backup/opencode-$(date +%F)"
mkdir -p "$dst"
cp "$src"/opencode.db* "$dst"/
```

Odtworzenie: skopiuj pliki z powrotem na tę samą ścieżkę przy zatrzymanej usłudze.
Bezpieczniejsza kopia pojedynczego pliku (bez zamykania): `sqlite3 opencode.db ".backup /ścieżka/kopia.db"`
— ale i tak lepiej zatrzymać usługę, żeby nie kopiować w trakcie zapisu.

### Sprawdzenie, czy jesteś zalogowany

Bez konta tabele `account`, `account_state`, `control_account` i `credential`
w `opencode.db` są **puste** (0 wierszy). Stan na 2026-11-15: brak konta, brak
zapisanych kluczy API, brak `~/.config/opencode/auth.json`. Jeśli kiedykolwiek
pojawi się `auth.json` — to znaczy, że podłączono dostawcę przez `/connect`.

Weryfikacja bez zaglądania do bazy: `opencode auth list` (dostawcy/klucze)
i `opencode models` (co widzi katalog). Logi: `~/.local/share/opencode/log/opencode.log`
— filtruj `role=cli` (klient/TUI) i `role=server` (sesje, narzędzia).

> `~/.config/opencode/service.json` zawiera `password` — to hasło
> **lokalnej usługi** OpenCode (chroni API na `127.0.0.1` przed innymi procesami),
> nie dane konta. Nie wysyłaj tego pliku nigdzie.
