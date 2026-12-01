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
- **Programator:** Pololu USB AVR Programmer v2.1 (STK500v2) — wspólny z innymi
  urządzeniami; **wgrywanie z Windows przez AVRDUDESS**, na porcie COM
  **Programming Port**. Porty Pololu w Ubuntu są wyłączone, więc
  `/dev/atu-isp` (udev + `usbipd`) to tylko **wariant awaryjny**
  (patrz sekcja o wgrywaniu)
- **Środowisko:** WSL2 Ubuntu 26.04, projekt na ext4 (`~/projekty/ATU_500`),
  `arduino-cli` 1.6.0 w `~/.local/bin`, rdzeń w `~/.arduino15`,
  biblioteki w `~/Arduino/libraries`. Sloeber 4.4.3 (**Windows**) jest
  używany **tylko do oglądania** kodu przez `U:` — buduje wyłącznie
  `./build.sh` (patrz sekcja „Sloeber")

**Stan:** 2.0 WIP — przebudowa trybu AUTO: **bank = slot anteny** (0..2),
zapamiętywanie banku per pasmo w EEPROM, automatyczne szukanie innej anteny
przy SWR ≥ 3.0 (patrz `git log` i nagłówek `ATU_500.ino`, wpis `2.0 WIP cd.`).
**Cewki:** pełna obsada Ind1..Ind8 — brakująca L8 = 8,8 µH wlutowana
2026-11-16, więc bit 7 Ls jest realny (szczegóły w sekcji „EEPROM i banki”).
**Czasy przekaźników:** od cd.16 `ATU_SETTLE_MS = 12` ms (zmierzone RM85,
LA1010 — szczegóły w sekcji „Czas pełnego strojenia”).

## Struktura plików

| Plik | Rola |
|---|---|
| `ATU_500.ino` | Główny szkic: UI/LCD, przyciski, pomiar mocy i SWR, mostek sprzętowy dla algorytmu, tryb AUTO, EEPROM |
| `ATU_500.h` | Piny, stałe czasowe, deklaracje funkcji publicznych z `.ino` |
| `atu_tune.cpp/.h` | Algorytm strojenia K6JCA, niezależny od Arduino (komunikacja przez strukturę `atu_hw_t`) |
| `atu_eeprom.cpp/.h` | Zapis/odczyt ustawień i banków w EEPROM |
| `build/` | Katalog budowania `arduino-cli` (obiekty, `.elf`, `.hex`, `.eep`) — **nie commitowany** |
| `Release/` | Katalog budowania **Sloebera** (Windows, przez `U:`); nieużywany przez `build.sh` — nie commitowany |
| `build.sh` | Build / `--clean` / opcjonalny `--upload` (ISP z WSL — wariant awaryjny; na co dzień AVRDUDESS w Windows) — odtwarza HEX/EEP, podaje `avr-size` |
| `tools/eep_dump.py` | Analiza zrzutu EEPROM (binarny lub Intel HEX) → raport: banki = sloty anten, `last_bin`, `last_bank`, `bootcount`, walidacja |
| `tools/relays_time_tests/` | Szkic testowy (Arduino IDE): przełącza wybrany przekaźnik lub grupę (`TEST_RELAY_MASK`) 10 Hz do pomiaru czasów oscyloskopem/LA1010 |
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
./build.sh --upload        # opcjonalnie: build + wgranie ISP z WSL (Pololu przypięty)
./build.sh --upload -p /dev/atu-isp
```

Na co dzień wystarcza sam `./build.sh` — wgrywanie idzie z Windows przez
AVRDUDESS (sekcja „Wgrywanie”).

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

### Aktualny stan pamięci (build z 2026-11-28, `arduino-cli` 1.6.0, cd.18)

```
Program:   30112 B (91.9% Full)   <-- cd.18 (DEBUG); cd.17: 29812 B,
Data:        783 B (38.2% Full)       cd.16: 29808 B, cd.14: 29788 B
```

**Uwaga: `Data` wzrosło o 99 B względem Sloebera.** Program jest praktycznie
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

Obecnie wolne **~2,6 kB** flasha. Gdyby kiedyś wkładać kość z bootloaderem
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

**Komunikaty tylko w drugiej linii (2.0 WIP cd.8).** „Strojenie!" oraz
„Zwieksz moc"/„Zmniejsz moc" trafiły na dolną linię 16-znakową, a górna
zawsze pokazuje `PWR=` — operator widzi bieżącą moc, także gdy ATU czeka
na właściwy poziom mocy (`power_ok()`) albo ostrzega o SWR ≥ 3.0
(`show_pwr()` z `need_tune_warning` zamiast SWR). Tam, gdzie linia miała
stary, dłuższy tekst (np. Ls/Cp), dopisuj spacje do 16 znaków — LCD nie
czyści kolumn sam. Górna linia w `power_ok()` jest odświeżana **tylko przy
zmianie wartości i max co `POWER_LCD_REFRESH_MS` (250 ms)** — rysowanie
16 znaków po I2C co 50 ms spowalniało strojenie i powodowało miganie cyfr.

**Wiarygodny jest tylko `./build.sh --clean`.** Buildy przyrostowe z LTO
potrafią podać zawyżony rozmiar `Data` (w Sloeberze np. 637 B zamiast 629 B) —
różnica to pozostałości po poprzedniej wersji w `build/`.

Zapas na stos: ~1269 B (2048 − 779). Wcześniejsze restarty (przy 80.5%) były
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

**Stan banków po cd.13 (2026-11-16, 80 m):**
- **3.525 MHz (bin 11):** pełne strojenie (długie TUNE) zapisało wynik do
  **banku 1** — to jest właściwy wpis dla tej częstotliwości; `load_bin_bank()`
  trafia w niego przez `last_bank` pasma i RAM per bin.
- **bin 11 bank 0** (`Ls=132 Cp=100 cfg=0`, w zrzucie z 16.11 dawał SWR ≈ 48)
  to stary wpis po innym ustawieniu anteny. Zostaje nieużywany — nie kasować
  ręcznie; nadpisze go dopiero strojenie przy wszystkich trzech slotach
  zajętych (slot = najgorszy zmierzony).
- bin 11 bank 2 jest pusty, więc przed strojeniem LCD pokazywał `#11b-`
  (cd.13 pokazuje bank tylko dla binu stojącego na przekaźnikach).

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

**Pełna obsada cewek (od 2026-11-16).** Wlutowana brakująca **L8 = 8,8 µH**
(bit 7 Ls), więc wszystkie 8 bitów Ls są realne — koniec obejść z cd.2:
- `IND_NH[8] = { 50, 100, 220, 450, 1000, 2200, 4400, 8800 }`, razem
  **17,22 µH**; `compute_ls_nh()` (LCD) i `ls_to_nh()` w
  `tools/eep_dump.py` sumują 8 bitów,
- brak maski `0x7F` w `set_relays()` (również w gałęzi `L_invert`:
  `~ls` bez maski) oraz w `eeprom_bin_read()`/`eeprom_bin_write()` —
  bit 7 jest zapisywany i odczytywany normalnie,
- `max_ls = 0xFF` na 160/80/60 m (wcześniej 0x7F **tylko** dlatego, że
  bit 7 nie miał cewki). Na 40 m i wyżej `max_ls` nadal ≤ 0x7F — 8,8 µH
  jest tam nieprzydatne, a skan zgrubny byłby ~2× dłuższy,
- LCD: pole indukcyjności nadal ma 6 znaków. Do 9,99 µH dwie cyfry po
  kropce („8.42uH"), od 10 µH jedna („17.2uH") — inaczej 17,22 µH dałoby
  7 znaków i ostatnie „H" wypadłoby poza ekran.
- stare wpisy EEPROM (z cd.2..cd.8) mają bit 7 = 0, więc są ważne bez
  migracji; L8 włączy się dopiero po nowym strojeniu na 160/80/60 m.

**Wybór banku przy wczytaniu** (`load_bin_bank()`):
1. bank zapamiętany w RAM dla tego binu (ostatnio zaakceptowany przy TX),
2. `last_bank` pasma z EEPROM (przetrwa restart),
3. pierwszy ważny bank (0→1→2).

**Zapamiętywanie** (`remember_bank(bin, bank)`): RAM per bin + EEPROM
`last_bank`/`last_bin` per pasmo. Wywoływane tylko po akceptacji SWR
(TUNE, auto-load, auto-search, BYPASS).

**Auto-check nie psuje dobrego dopasowania (2.0 WIP cd.13).** Kolejność
w auto-checku (`ATU_500.ino`, blok po `AUTO_SWR_CHECK_DELAY_MS`):

1. Jeśli bieżące przekaźniki dają **SWR < 1,5**, auto-load jest **pomijany**,
   a stan jest „adoptowany" dla zmierzonego binu: `applied_bin = bin`,
   `applied_bank = -1` (bank nieznany → `-` na LCD). Bez wpisu w EEPROM.
   Powód: po QSY o jeden bin poprzednia konfiguracja często nadal pasuje
   (3.510 → 3.525 MHz: SWR 1,27 → 1,09), a bezwarunkowe wczytanie banku
   nowego binu podmieniało dobry punkt na gorszy (SWR 1,1 → 43).
2. Dopiero przy złym SWR (`>= 1,5`, w tym nieoznaczonym) wczytywany jest
   `load_bin_bank(bin)` — auto-load ma **leczyć** zły stan, nie „poprawiać"
   dobry.
3. Dobra SWR zdejmuje ochronę PA natychmiast, ale **nie kończy**
   `auto_load_done`, dopóki nie ma pomiaru częstotliwości (pierwsze ~70 ms
   TX). Wcześniej akceptacja wypadała przy `freq_fresh == false`, więc
   `applied_bin` zostawał z poprzedniego binu i LCD pokazywał parę
   „bin z częstotliwości + bank z innego binu" (np. `#11b2`, mimo że bin 11
   bank 2 jest pusty).

**LCD tryb 1 (`show_pwr()`):** bank jest pokazywany **tylko wtedy, gdy
dotyczy tego samego binu** (`bin == applied_bin`), inaczej `-`. To ten sam
defekt co wyżej — mieszanie binu z częstotliwości i `applied_bank` dawało
`#11b2` dla binu, który banku 2 nie ma. Od cd.17, gdy nie ma świeżego
pomiaru częstotliwości (`current_freq_hz == 0`: RX po starcie, początek TX,
TUNE), bin jest brany z `applied_bin`, więc znany bank jest widoczny mimo
braku RF; sama częstotliwość nadal wymaga nośnej (3 bramki ≈ 66 ms).

**Reset ustawień (2.0 WIP cd.14).** Przycisk **RESET na A0**: gdy Ls/Cp są
niezerowe, naciśnięcie zeruje oba (wszystkie cewki i kondensatory OFF,
`Ls=0 Cp=0`); gdy już jest 0/0, kolejne naciśnięcia przełączają config
**LsCp ↔ CpLs** bez ruszania Ls/Cp. Config widać na LCD w trybie 0:
indukcyjność w górnej linii = LsCp, pojemność w górnej linii = CpLs
(dolna linia pokazuje wtedy drugą wielkość). Przycisk działa poza TUNE
i poza BYPASS; nie zapisuje EEPROM, a `applied_bin`/`applied_bank` są
zerowane, więc AUTO ocenia stan od nowa przy następnym TX.

**Przerwane TUNE przywraca dopasowanie (cd.13).** `ATU_ABORTED` nie jest
obsługiwany przez `atu_tune()` (przekaźniki stoją w środku skanu), więc
`.ino` zapamiętuje `ind/cap/SW` przed strojeniem (`pre_ls/pre_cp/pre_cfg`)
i po statusie różnym od `ATU_OK` wystawia je z powrotem. Wcześniej
`ind/cap` zostawały 0/0, a `update_rel()` co 22 ms otwierał wszystkie
L i C — po aborcie SWR skakał powyżej 10 mimo wcześniejszego dopasowania.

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

Diagnostyka (od cd.18, pod `DEBUG`): w trakcie TX co 250 ms leci
`FREQ brama: raw=... rf=... n=...` (z `f=...`, gdy brama dała impulsy),
a przy nowym wyniku `FREQ: ...`; `FREQ: timeout bramy` oznacza, że Timer2
nie domknął bramki. **`raw = 0` przy `rf=1` = brak impulsów na T1 (D5)** —
sprawdzać dzielnik/doprowadzenie, nie firmware. `raw > 0`, ale brak
`FREQ: ...` = wynik odrzucany przez filtr (3 próbki z różnych rejonów
pasma). Na LCD `  --- ` znaczy po prostu `current_freq_hz == 0`.
Potwierdzone 2026-11-28: wysunięta złączka T1 dawała `raw=0`, LCD `  --- `
i bank z Band Data `#102b0`; po wsunięciu złączki `#10b2` i `3.511 MHz`
(bin 10 = 3.510 MHz, błąd 1 kHz).

Dokładność bezwzględna mało tu jednak waży: bin ma 15…56 kHz, a histereza
dodaje 5 kHz, więc błąd rzędu 0,05% (3,5 kHz na 40 m) jest bez znaczenia —
istotne jest tylko, żeby przy granicy binu pomiar nie „drgał" (od tego jest
mediana + histereza).

Podgląd zawartości EEPROM (w tym banków i `last_bank`):

- **AVRDUDESS (Windows) — podstawowa droga:** pamięć **EEPROM** → *Read* →
  plik `dumps/eeprom_YYYY-MM-DD.eep` (format Intel HEX).
- **avrdude w WSL — tylko wariant awaryjny** (gdy Pololu jest przypięty):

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
wskazuje istniejący wpis. Działa na `python3` z Ubuntu (sprawdzone: 3.14).

## Czas pełnego strojenia (2.0 WIP cd.12)

Pełne strojenie to pipeline'y z `atu_tune.cpp`; każdy to skan zgrubny +
square + 4 przeszukiwania prostokątne. Kolejność i bramki:

1. **ory LsCp** — zawsze (to jest oryginał K6JCA),
2. **ory CpLs** — tylko gdy etap 1 jest **w pobliżu optimum**: słabszy niż
   `ATU_RL_DONE`, ale nie gorszy niż `ATU_RL_WARM_MIN` (600 = SWR 3).
   W głębokim dołku druga topologia prawie nigdy nie wygrywa, a kosztuje
   50–60 pomiarów,
3. **2D LsCp** — gdy wynik nadal słabszy niż `ATU_RL_DONE` (bezpiecznik na
   „false peak”; K6JCA radzi sobie z tym samymi prostokątami),
4. **2D CpLs** — tylko gdy 2D LsCp nie osiągnął progu (ta sama zasada co
   dla etapu 2).

**`ATU_RL_DONE = 1400` = 14 dB = SWR 1,5.** Metryka `rl` to `rl_db * 100`,
więc: 1000 = 10 dB (SWR 1,9), 1400 = SWR 1,5, 2500 = 25 dB (SWR 1,12).
Do cd.9 flaga `done` w `atu_tune()` **nigdy nie była ustawiana**, więc etap 3
chodził zawsze (dwa pełne skany 2D) — to była główna strata czasu.

### Strojenie wymuszone (długie TUNE, cd.15)

`atu_tune(p, start, force, hw)` — `force == true` (długie przytrzymanie TUNE,
`force_tune_flag` w `.ino`; banki są wtedy pomijane):

- **etap 2 (ory CpLs) chodzi ZAWSZE** — bez bramki `ATU_RL_DONE`/`WARM_MIN`,
  a wygrywa lepszy wynik. Powód (3566 kHz, 2026-11-18): krótkie TUNE kończyło
  na LsCp z SWR ~1,5, choć w CpLs da się zejść poniżej 1,1,
- **fallback 2D bramkowany `ATU_RL_BEST = 2500` (SWR ~1,12)** zamiast
  `ATU_RL_DONE`: 2D LsCp, a potem 2D CpLs chodzą dopóki najlepszy wynik jest
  poniżej tego progu (koszt w najgorszym razie ~400 pomiarów / ~12 s),
- `start` („na ciepło”) jest **ignorowany** — wymuszone strojenie zawsze
  startuje od 0,0.

Krótkie TUNE działa dokładnie jak w cd.12 (te same bramki: 1,5 / SWR 3).

Pierwszy test na sprzęcie (3566 kHz / 80 m, 2026-11-18, długie TUNE):

```
TUNE etap 1: LsCp ory rl=1460, 111 pom.    <- SWR 1,46
TUNE etap 2: CpLs ory rl=72,   160 pom.    <- SWR 24, fałszywy szczyt
TUNE etap 3: LsCp 2D  rl=1509, 102 pom.    <- SWR 1,43
TUNE etap 4: CpLs 2D  rl=4176, 130 pom.    <- SWR 1,02, zwycięzca
TUNE czas: 16.4 s (16490 ms), 503 pomiarow, rl=4176, pelne, OK
```

Etap 2 pokazuje, dlaczego **nie wolno** bramkować 2D CpLs wynikiem ory CpLs:
skan ory w tej topologii trafił w fałszywy szczyt (SWR 24), a 2D w tej samej
topologii znalazł SWR 1,02. Koszt 16,4 s (32,8 ms/punkt) jest jednorazowy —
bank zapisany przez to strojenie (bin 13, bank 2) sprawia, że następne
krótkie TUNE trafia w niego jednym pomiarem.

### Start „na ciepło” (P3a, cd.11)

`atu_tune(p, start, force, hw)` — `start == NULL` = zimny start od 0,0 (oryginał).
`ATU_500.ino` podaje jako `start` najlepszy zapisany bank binu (ten sam,
który `try_stored_banks()` zmierzył przed decyzją o pełnym strojeniu;
przy `force_tune_flag` nie ma banków → zimny start, a `force = true`
i tak ignoruje `start`). Start jest brany
**tylko** przez etap o zgodnym `config`:

- zapisany punkt daje `rl >= ATU_RL_DONE` → koniec strojenia **po jednym
  pomiarze** (tryb `trafiony`; w praktyce margines na różnicę pomiaru
  12 ms vs mediana 5× w `measure_swr_for`),
- `rl >= ATU_RL_WARM_MIN` (600 = 6 dB ≈ SWR 3) → optimum jest blisko:
  square+rect startują z zapisanego punktu, **bez skanu zgrubnego**
  (tryb `cieply`) — na 160/80/60 m to ~256 punktów mniej,
- gorszy punkt → antena się zmieniła, pełny skan zgrubny jak w oryginale.

Kompromis: przy trafieniu „na ciepło” strojenie może zatrzymać się na
SWR ~1,45 tam, gdzie zimny skan znalazłby 1,1. Dlatego **długie
przytrzymanie TUNE (wymuszenie pełnego strojenia) daje zimny start** —
to jest droga ucieczki, gdy wynik na ciepło jest niezadowalający.

### Log per etap (od cd.11)

Pod `DEBUG`/`CZAS_STROJENIA`, przed linią „TUNE czas”. Realny przebieg
(160 m, obciążenie zmienione między strojeniami, cd.11):

```
TUNE etap 1: LsCp ory rl=367, 97 pom.
TUNE etap 2: CpLs ory rl=424, 57 pom.
TUNE etap 3: LsCp 2D rl=2033, 144 pom.
TUNE etap 4: CpLs 2D rl=441, 102 pom.
TUNE czas: 10.5 s (10557 ms), 400 pomiarow, rl=2033, pelne, OK
```

Tryby: `ory` (pełny skan zgrubny), `cieply` (start z banku),
`trafiony` (bank wystarczył — 1 pomiar), `2D` (fallback). Co z tego wynika:
skan ory trafił w fałszywy szczyt (SWR 4,8 i 4,2), a **2D znalazł 2033
(SWR 1,21)** — dlatego bezpiecznik zostaje. Etap 4 nie wniósł nic, stąd
bramka w cd.12. Źródło danych to `atu_stage_count()`/`atu_stage_get()` —
tablica **statyczna w `atu_tune.cpp`** (33 B SRAM), a nie pole
w `atu_result_t`, bo powiększanie struktury zwracanej przez wartość
kosztowało flash na kopie przy każdym `return`. `ATU_STAGE_MAX = 4`.

**Koszt jednego punktu** (80 m, `DEBUG` on, I2C 100 kHz) to nie tylko
`ATU_SETTLE_MS = 12` — razem ~31 ms: 12 ms delay + 3,5 ms ADC + ~5 ms log
`set_relays` + ~3,5 ms log `power_ok` + ~6 ms odrys LCD w `power_ok()`.
Dlatego:
- `DEBUG_TUNE` (domyślnie OFF) włącza log per punkt; pod `DEBUG` zostają
  tylko podsumowania (bin/bank/czas),
- `power_ok()` **nie ma** już flagi `first` — bez tego rysował górną linię
  LCD przy każdym punkcie strojenia,
- druga porcja `sample_fwd_ref()` w `atu_measure()` idzie tylko gdy pierwsza
  próbka miała `fwd < 50` (czyli gdy `power_ok()` czekał na moc).

**Pomiar z cd.10 (160 m, bez P3a):** 423 pomiary, 11,1 s → **26,4 ms/punkt**
(czyli po P1 zostaje praktycznie sam `ATU_SETTLE_MS`, wtedy jeszcze 22 ms).
Z tego ~256 punktów to skan zgrubny — od pełnej obsady cewek siatka na
160/80/60 m ma 16×16 (`max_ls` 0x7F→0xFF), wcześniej 8×16.

### Czas ustalania przekaźników (P2, cd.16)

`ATU_SETTLE_MS = 12` (wcześniej 22). Czasy RM85 zmierzone 2026-11-28
analizatorem Kingst LA1010, **do ustabilizowania po odbiciach**, na
przekaźniku C1. Wszystkie cewki mają Zenerę 27 V na pinie 9 ULN2803 (plus
diody wewnątrz ULN2803), SW — transil 27 V:

| Styk / przypadek | Załączenie cewki | Wyłączenie cewki |
|---|---|---|
| NC (cewki L; zwiera induktor) | 2,90 ms | **7,90 ms** (max 8,08) |
| NO (kondensatory C) | 4,99 ms | 3,22 ms |

Najdłuższe istotne okno to NC zwierający cewkę przy wyłączaniu — do 8,08 ms
induktor zostaje w torze. 12 ms daje ~4 ms zapasu na rozrzut egzemplarzy
i jednoczesne przełączanie kilku cewek (zapad 5 V).

**Potwierdzone na sprzęcie (3510 kHz, 2026-11-28, to samo obciążenie):**

| Wersja | Czas/pomiar | 2 etapy | 4 etapy | `rl` (SWR) |
|---|---|---|---|---|
| cd.15 (22 ms) | 26,5 ms | 5,4–5,6 s / 204–213 pom. | 10,5 s / 397 pom. | 4000–4829 (1,02–1,008) |
| cd.16 (12 ms) | 15,9 ms | 3,4 s / 212 pom. | 6,4–6,8 s / 404–429 pom. | 4234–4823 (1,015–1,008) |

Różnica **10,6 ms/pomiar** to dokładnie oczekiwane skrócenie 22→12 ms
(pozostałe ~0,6 ms to rozrzut), a pełne 4-etapowe strojenie jest ~3,8 s
krótsze. `rl` bez pogorszenia — wszystkie wyniki odpowiadają SWR ≤ 1,02.
Liczba pomiarów zależy od ścieżki strojenia (2 vs 4 etapy), nie od settle,
dlatego czas trzeba porównywać **na pomiar**, a nie wprost przez `TUNE czas`.

**12 ms zostaje wartością domyślną.** 10 ms dałoby tylko 1,9 ms zapasu nad
zmierzonym maksimum 8,08 ms — zbyt mało przy rozrzucie egzemplarzy i
jednoczesnym przełączaniu kilku cewek.

**PA użytkownika nie ma ALC** — czas ustalania to wyłącznie przekaźniki,
więc nie ma „ukrytego” składnika po stronie nadajnika. `ATU_SETTLE_MS` jest
zdefiniowane raz w `atu_tune.h` i używane zarówno przez algorytm, jak i przez
`.ino`: auto-load (`delay(ATU_SETTLE_MS)` po wczytaniu banku) oraz
`measure_swr_for()` (pierwszy pomiar po przełączeniu). Wcześniej stały tam
30 ms i 50 ms — po pomiarach sprowadzone do tej samej wartości.

**Log podsumowania** (pod `DEBUG`/`CZAS_STROJENIA`): `TUNE czas: X.Y s (Z ms),
N pomiarow, rl=M, pelne, OK` — `N` i `M` tylko po pełnym strojeniu (`M` w tej
samej skali co `ATU_RL_DONE`). Pozostałe pomysły: P3b (grubszy krok zgrubny
Ls na 160/80/60 m) i `Wire.setClock(400000)`; zejście `ATU_SETTLE_MS`
do 10 ms odrzucone (zbyt mały zapas nad 8,08 ms).

## Wgrywanie (tylko ISP — głównie AVRDUDESS w Windows)

**W kości nie ma bootloadera**, więc nie ma wgrywania po serialu (`-c arduino`
nie zadziała) — jedyna droga to **ISP**. Programator Pololu USB AVR Programmer
v2.1 (STK500v2) jest wspólny z innymi urządzeniami, a jego porty w Ubuntu są
**wyłączone** (nie ma `/dev/atu-isp`), więc **na co dzień wgrywamy z Windows
przez AVRDUDESS**. Build zostaje w WSL.

### Podstawowa droga: AVRDUDESS (Windows)

1. **Build w WSL:** `./build.sh` → `build/ATU_500.hex` (flash) oraz
   `build/ATU_500.eep` (obraz EEPROM z `.elf`, zwykle pusty — to nie zrzut
   z chipa).
2. **AVRDUDESS:**
   - **MCU:** `ATmega328P`,
   - **Programmer:** `STK500` / `STK500v2` (`-c stk500v2`), **Port:** COM
     **Programming Port** programatora Pololu (w Windows COM14; numer zależy
     od gniazda USB — sprawdź w Menedżerze urządzeń),
   - **Flash:** plik `build/ATU_500.hex`, format **Intel HEX**, operacja
     *Write*,
   - **„Disable flash erase”: WYŁĄCZONE** (chip erase ma działać).
3. Wynik: `28430 bytes of flash verified` (rozmiar z aktualnego builda).

**Dlaczego bez „Disable flash erase”:** przy ISP (STK500v2) nikt nie kasuje
stron przed zapisem, a flash programuje się tylko z 1→0. Ze wstrzymanym
*chip erase* strony wymagające 0→1 zostają stare i kończy się to:

```
Warning: flash verification mismatch
  device 0x02 != input 0x03 at addr 0x0003
```

**EEPROM w AVRDUDESS:** wybierz pamięć **EEPROM** i operację *Read* — plik
zrzutu zapisz do `dumps/eeprom_YYYY-MM-DD.eep` (format Intel HEX, analiza
`tools/eep_dump.py`); *Write* z takiego pliku przywraca banki. **Build
nadpisuje `build/ATU_500.eep`** pustym obrazem z `.elf`, a `--clean` kasuje
cały `build/` — dlatego zrzuty leżą w `dumps/`.

**Bezpieczniki i lock (bez zmian — nie ruszać przy wgrywaniu flasha):**

- `hfuse = 0xD6` → bit3 EESAVE = 0 = **zapis EEPROM podczas chip erase zablokowany**.
- Test: `avrdude -e` (chip erase) → odczyt EEPROM → **0 różnych bajtów**.
- `lfuse = 0xFF`, `hfuse = 0xD6`, `efuse = 0xFD`.
- `lock = 0x3F` (odczyt 2026-11-15 przez STK500v2; wcześniej notowano `0xFF`).
  Znaczące są bity 2..0 (LB2..LB0) = `111` = **brak blokady odczytu/zapisu**
  flasha i EEPROM; wyższe bity (BLB) nie mają znaczenia, bo bootloadera nie ma.
  `0x3F` zamiast `0xFF` to najpewniej nieodczytywane bity 7..6 — nie zmienia
  zachowania (weryfikacja flasha i zapis EEPROM działają).

Kopia zapasowa EEPROM: *Read* w AVRDUDESS (albo
`-U eeprom:r:dumps/eeprom_backup.eep:i` w WSL) i przywrócenie *Write*
(`-U eeprom:w:...:i`; format Intel HEX — `:i`, plik `.bin` nie zadziała z `:i`).

### Wariant awaryjny: ISP z WSL (`./build.sh --upload`) — nieużywany na co dzień

Funkcja zostaje w `build.sh`, ale wymaga przypięcia programatora do WSL przez
`usbipd-win` (PowerShell jako administrator dla `bind`, zwykły dla `attach`)
oraz reguły udev `tools/99-atu500-pololu.rules` (stałe nazwy `/dev/atu-isp` =
Programming Port i `/dev/atu-ttl` = UART płytki, `MODE=0666`, więc działa też
sesja agenta bez grupy `dialout`):

```bash
./build.sh --upload                  # build + ISP, jeśli /dev/atu-isp istnieje
./build.sh --upload -p /dev/ttyACM0  # ręcznie wybrany port
```

Ręcznie to samo (bez `-D` — przy ISP chip erase jest konieczny):

```bash
avrdude -C ~/.arduino15/packages/arduino/tools/avrdude/6.3.0-arduino17/etc/avrdude.conf \
  -p atmega328p -c stk500v2 -P /dev/atu-isp -b 115200 \
  -U flash:w:build/ATU_500.hex:i
```

Co warto wiedzieć, gdy sięgasz po ten wariant:

- **Płytka musi być zasilona** (`Vtarget` ≈ 5.0 V). Bez zasilania programator
  odpowiada (`Firmware Version 2.10`), ale podaje `Vtarget : 1.2 V`, a `avrdude`
  kończy `stk500v2_command(): command failed` / `initialization failed, rc=-1`
  — to nie błąd portu ani uprawnień. Test bez zapisu:
  `-U flash:v:build/ATU_500.hex:i` albo `-U signature:r:-:h` (`0x1E 0x95 0x0F`
  = ATmega328P).
- `usbipd attach` **nie przeżywa** restartu WSL/Windows, a BUSID zależy od
  fizycznego gniazda USB (dla obecnego portu 6-4, `1ffb:00bb`). Po `attach`
  urządzenie znika z Windows — do AVRDUDESS trzeba je najpierw `usbipd detach`.
- Numeracja `ttyACM*` zależy od kolejności przypinania, a WSL daje ten sam
  `ID_MODEL` dla obu interfejsów — Programming Port to para 0/1 (niższy numer).
  Dlatego reguła udev rozpoznaje interfejs po `ENV{ID_USB_INTERFACE_NUM}`, a
  **nie** po `ATTRS{bInterfaceNumber}` (pułapka opisana w pliku reguły).
  `build.sh` bierze najpierw `/dev/atu-isp`, bez reguły najniższy numer `ttyACM*`;
  `-p` wymusza port, a `-b` nie ma znaczenia (USB CDC).
- Podgląd `Serial` (115200) idzie drugim interfejsem, `/dev/atu-ttl`:
  `stty -F /dev/atu-ttl 115200 raw -echo && cat /dev/atu-ttl`.
- Ten wariant zapisuje ten sam HEX bez `-D`; EEPROM nadal chroni EESAVE
  (sprawdzone 2026-11-15: wgranie + zrzut — banki i `last_bank` bez zmian).

## Sloeber (Windows) — tylko do oglądania kodu

Build i testy robimy z WSL (`./build.sh`), a wgrywanie z Windows
(AVRDUDESS — patrz sekcja o wgrywaniu). Sloeber 4.4.3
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
3. Logi z Serial wklejać **chudo** — tylko `TX start`, `Auto-load`, `Auto-check`,
   `TUNE czas`; nie 200 linii `ADC: fwd_raw=0` (to kB kontekstu przy każdej
   wiadomości).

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
