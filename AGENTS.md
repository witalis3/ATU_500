# AGENTS.md — ATU_500

Kontekst projektu dla asystenta AI (OpenCode). Czytaj ten plik przed każdą zmianą w kodzie.

## Czym jest projekt

Automatyczna skrzynka antenowa (ATU) 500 W na **ATmega328P** — goła kość
**wlutowana bezpośrednio w PCB sterownika** (nie ma modułu Arduino Nano ani
konwertera USB). Inspirowana ATU-100 N7DDC oraz algorytmem strojenia K6JCA.
Kod w C++ pod AVR, budowany przez **Sloeber** (Eclipse CDT).

- **Procesor:** ATmega328P, 16 MHz, 5 V — na PCB, bez modułu Nano
- **Bootloader:** **brak** — programowanie **wyłącznie ISP**; nie ma portu
  serial/CH340 do wgrywania przez bootloader
- **Programator:** Pololu USB AVR Programmer v2.1 — **Programming Port**,
  obecnie `COM14` (numeracja może się zmienić, sprawdzaj)
- **Sloeber:** `D:\Sloeber443`, Arduino AVR core `1.8.6` (płytka wybrana
  w projekcie = Arduino Nano tylko dla F_CPU 16 MHz i wariantu pinów;
  **„Upload Sketch" nie jest używane** — patrz sekcja o wgrywaniu)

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
| `Release/` | Katalog budowania Sloebera (makefile, obiekty, `.elf`, `.hex`) — **nie commitowany** |
| `build.ps1` | Build / `-Clean` / `-Upload` (ISP przez Pololu) z terminala — odtwarza HEX/EEP, podaje `avr-size` |
| `tools/eep_dump.py` | Analiza zrzutu EEPROM (binarny lub Intel HEX) → raport: banki = sloty anten, `last_bin`, `last_bank`, `bootcount`, walidacja |
| `docs/notatki-deepseek.txt` | Archiwum notatek z sesji DeepSeek (zastąpione przez ten plik) |

Biblioteki: `LiquidCrystal_I2C` (LCD 16x2, I2C 0x27), `Adafruit_MCP23X08` (ekspandery MCP, magistrala I2C),
`Bounce2` (debounce przycisków). `FreqCounter` — **nieużywana**: pomiar
częstotliwości jest zrobiony w `ATU_500.ino` (Timer1 = licznik T1, Timer2 OVF =
brama 10,24 ms). Biblioteka została w projekcie Sloebera; można ją usunąć
(*Arduino → Remove library from selected project*) — jej `TIMER2_COMPA` nie
jest włączane, więc nie koliduje.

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
.\build.ps1 -Upload      # build + wgranie ISP (auto-detekcja Programming Port Pololu)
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

### Aktualny stan pamięci (build z 2026-11-13)

```
Program:   28438 B (86.8% Full)   <-- 28026 B przed własnym licznikiem freq (2.0 WIP cd.4)
Data:        629 B (30.7% Full)   <-- było 1649 B (80.5%) przed optymalizacją
```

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

**Wiarygodny jest tylko `.\build.ps1 -Clean`.** Buildy przyrostowe z LTO
potrafią podać zawyżony rozmiar `Data` (np. 637 B zamiast 629 B) — różnica
to pozostałości po poprzedniej wersji w `Release\`.

Zapas na stos: ~1419 B (2048 − 629). Wcześniejsze restarty (przy 80.5%) były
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
  (`.cproject`), bo `Wire.cpp`/`twi.c` to osobne jednostki kompilacji — `#define`
  w szkicu ich nie obejmuje. Nie zrobiono: zysk 80 B nie był wart ryzyka.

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

```powershell
# zrzut z chipa (ISP) — nazywaj inaczej niż artefakt budowania!
avrdude -c stk500v2 -p atmega328p -P COM14 -b 115200 -U eeprom:r:eeprom_2026-11-12.eep:i
python tools\eep_dump.py eeprom_2026-11-12.eep -o raport.txt
```

**`build.ps1` nadpisuje `Release\ATU_500.eep`** (objcopy z `.elf`, pusty
obraz) — nie trzymaj tam zrzutów z chipa. Zrzuty trzymaj w katalogu projektu
pod datą (`eeprom_YYYY-MM-DD.eep`).

Skrypt sam wykrywa format (binarny / Intel HEX) i waliduje `last_bin`
(dozwolony też bin Band Data `101+pasmo`) oraz to, czy `last_bank`
wskazuje istniejący wpis. Wpisy ze starym bitem 7 w Ls są wypisane
w sekcji `UWAGA`.

## Wgrywanie (tylko ISP — programator Pololu, STK500v2)

**W kości nie ma bootloadera**, więc nie ma wgrywania po serialu: ani
`-c arduino`, ani „Upload Sketch" w Sloeberze nie zadziała. Jedyna droga to
**ISP przez programator Pololu**.

Najprościej:

```powershell
.\build.ps1 -Upload              # auto-detekcja portu Programming Pololu
.\build.ps1 -Upload -Port COM5   # ręcznie, gdy auto-detekcja zawiedzie
```

Ręcznie (to samo, co robi skrypt):

```powershell
Get-CimInstance Win32_SerialPort | Select-Object DeviceID, Description   # wykryj port

avrdude -C "D:/Sloeber443/arduinoPlugin/packages/arduino/tools/avrdude/6.3.0-arduino17/etc/avrdude.conf" `
  -p atmega328p -c stk500v2 -P COM14 -b 115200 `
  -U flash:w:Release/ATU_500.hex:i
```

**Bez `-D`** — `-D` wstrzymuje *chip erase*, a przy ISP (STK500v2) nikt nie
kasuje stron przed zapisem. Flash da się programować tylko z 1→0, więc strony
wymagające 0→1 zostają stare. Objaw:

```
Warning: flash verification mismatch
  device 0x02 != input 0x03 at addr 0x0003
```

(w kości siedział stary wsad). Bez `-D`: `28438 bytes of flash verified`.

**EEPROM chroni sprzętowo `EESAVE`, nie `-D`:**

- `hfuse = 0xD6` → bit3 EESAVE = 0 = **zapis EEPROM podczas chip erase zablokowany**.
- Test: `avrdude -e` (chip erase) → odczyt EEPROM → **0 różnych bajtów**.
- `lfuse = 0xFF`, `lock = 0xFF`.

Zapasowo: przed każdym ryzykownym wgraniem można zrobić kopię
`-U eeprom:r:Release\eeprom_backup.eep:i` i przywrócić `-U eeprom:w:...:i`
(format Intel HEX — `:i`, nie `:r`; plik `.bin` nie zadziała z `:i`).

### Porty programatora Pololu v2.1

Pololu v2.1 wystawia **dwa** porty COM:

| Port | Opis | Do czego |
|---|---|---|
| `COM14` | Pololu ... **Programming Port** | ISP przez programator (STK500v2) |
| `COM15` | Pololu ... TTL Serial Port | zwykły UART do TX/RX płytki |

Numeracja portów zmienia się — sprawdzaj przez
`Get-CimInstance Win32_SerialPort`.

### Wgrywanie ze Sloebera

**Tylko menu „Sloeber → Program"** (ewentualnie strzałka w górę na pasku
„Sloeber Extra tools") → `-c{protocol} {program.extra_params}`.

**„Upload Sketch"** (żółta strzałka na głównym pasku) → `-c{upload.protocol}`,
czyli dla wybranej płytki `-c arduino` (bootloader po serialu) — w tej kości
nie ma bootloadera, więc skończy się to `avrdude: programmer is not responding`.

Konfiguracja (jednorazowa):

1. Plik `D:\Sloeber443\arduinoPlugin\packages\arduino\hardware\avr\1.8.6\externalprogrammers.txt`
   (czytany obok `programmers.txt`) definiuje programator `pololu_stk500v2`:
   `protocol=stk500v2`, `program.extra_params=-P{serial.port} -b115200`.
   **Bez `-D`** — patrz sekcja „Wgrywanie" wyżej. Po zmianie tego pliku zrestartuj Sloebera.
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

**Dlaczego bez `-D` przy ISP** — patrz wyżej (w sekcji „Wgrywanie").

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

## OpenCode / model AI — wznowienie pracy i kopia sesji

Projekt jest rozwijany w **OpenCode Desktop** (nie ma CLI `opencode` w PATH).
Konto OpenCode **nie jest potrzebne** — używany jest darmowy model
`opencode/deepseek-v4.1-flash-free` (free tier działa w kliencie bez logowania).

### Gdzie leży historia (stan z 2026-11-11)

| Co | Gdzie |
|---|---|
| Sesje i wiadomości | `%USERPROFILE%\.local\share\opencode\opencode.db` (SQLite) |
| Logi | `%USERPROFILE%\.local\share\opencode\log\` |
| Obrazy/preview | `%USERPROFILE%\AppData\Roaming\ai.opencode.desktop\` |
| Konfiguracja CLI (theme, keybindy) | `%USERPROFILE%\.config\opencode\cli.json` |

Wszystko jest **lokalne** — brak konta = brak synchronizacji z chmurą.
Sesja jest przypisana do katalogu projektu (tabela `project_directory`), a model
jest tylko **jednym polem** w rekordzie sesji (`session_v2.model`), więc zmiana
modelu nie kasuje historii.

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
4. `.\build.ps1` weryfikuje, że drzewo się kompiluje.

Dlatego **po każdej większej zmianie aktualizuj ten plik i nagłówek wersji
w `ATU_500.ino`** — to one są „pamięcią projektu", niezależną od modelu.

### Sesje: nazywanie i rytm pracy

**Nowa sesja** (przycisk „+" / `command.session.new`) = ten sam katalog projektu,
ale **pusty kontekst rozmowy**. Model nie pamięta wcześniejszych ustaleń, dopóki
nie wczyta `AGENTS.md`, `git log` i plików źródłowych. Stara sesja zostaje
nietknięta — nic nie jest usuwane.

**Powrót do sesji**: polecenie „Search sessions" (`command.session.search`).
Z terminala (CLI nie ma w PATH, wołaj pełną ścieżką):

```powershell
$cli = "C:\Users\witol\AppData\Local\Programs\ai.opencode.desktop\resources\opencode-cli.exe"
& $cli session list                     # sesje w tym projekcie
& $cli session export ses_... > ses.json
& $cli session import ses.json
```

**Nazywanie**: polecenie „Rename session" (`command.session.rename`).
Domyślne tytuły (`New session - 2026-11-11T...`) generuje tani model i bywają
bez sensu — warto zmienić na coś w stylu
`ATU_500 2.0 WIP — AUTO, Band Data, Pololu ISP`.
Programowo: `PATCH /api/session/<id>` z `{"title": "..."}`; z PowerShella 5.1
cytowanie JSON-a do natywnego exe jest zawodne — wygodniej w GUI.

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

Baza jest zablokowana, gdy aplikacja działa — **najpierw zamknij OpenCode**.
Kopiuj wszystkie trzy pliki (`-wal`/`-shm` zawierają najnowsze wiadomości):

```powershell
$src = "$env:USERPROFILE\.local\share\opencode"
$dst = "D:\backup\opencode-2026-11-11"
New-Item -ItemType Directory -Force -Path $dst | Out-Null
Copy-Item "$src\opencode.db","$src\opencode.db-wal","$src\opencode.db-shm" $dst -Force
```

Odtworzenie: skopiuj pliki z powrotem na tę samą ścieżkę przy zamkniętej aplikacji.

### Sprawdzenie, czy jesteś zalogowany

Bez konta tabele `account`, `account_state`, `control_account` i `credential`
w `opencode.db` są **puste** (0 wierszy). Stan na 2026-11-11: brak konta, brak
zapisanych kluczy API, brak `auth.json`. Jeśli kiedykolwiek pojawi się
`%USERPROFILE%\.config\opencode\auth.json` — to znaczy, że podłączono dostawcę
przez `/connect`.

> `%USERPROFILE%\.config\opencode\service.json` zawiera `password` — to hasło
> **lokalnej usługi** OpenCode (chroni API na `127.0.0.1` przed innymi procesami),
> nie dane konta. Nie wysyłaj tego pliku nigdzie.
