/*
 *  ATU_500.ino
 *
 *  Created on: 9 sty 2021
 *      Author: witek
 *      ATU-500
 *      inspiracje z ATU-100 N7DDC
 *      oraz algorytm K6JCA
 *
 *  Historia zmian:
 *    1.2 (2026-09-25)
 *        - algorytm strojenia przeniesiony do atu_tune.cpp / atu_tune.h
 *    1.3 (2026-10-02)
 *        - TUNE jako start/stop strojenia
 *        - EEPROM: zapamiętywanie ustawień per pasmo
 *        - odtworzenie ustawień po starcie na podstawie Band Data
 *    1.4 (2026-10-02)
 *        - pinMode(SW_PIN, OUTPUT) w setup()
 *        - SW startuje jako 0xFF
 *        - set_sw() z wczesnym return
 *        - diagnostyka Serial pod #ifdef DEBUG
 *    1.5 (2026-10-03)
 *        - zimny start strojenia (ind=cap=SW=0 przed atu_tune())
 *        - czas strojenia w sekundach w logu
 *    1.6 (2026-10-05)
 *        - nowa kalibracja ADC: correction() zamiast DIODE_LUT[]
 *        - ADC_VREF_MV jako parametr
 *        - K_MULT = 24 (transformator) + K_DIVIDER = 3 (dzielnik 3:1)
 *        - show_pwr() wyświetla PWR (W) i SWR na LCD
 *        - DEBUG: #define DEBUG na górze (zakomentuj, żeby wyłączyć)
 *    1.7 (2026-10-05)
 *        - FWD_PIN=A7, REF_PIN=A6 (poprawka — piny były zamienione)
 *        - × K_DIVIDER w obliczeniu mocy (poprzednio brakowało)
 *        - readADC_Filtered przed sample_fwd_ref (kolejność deklaracji)
 *        - DEBUG włączony na stałe dla diagnostyki
 *    1.8	(2026-10-05)
 *    	  - Banki i FIFO w EEPROM
 *    	  - strojenie pod warunkiem odpowiedniej mocy
 *    	  - wyświetlanie Cp i Ls oraz wskaźnika dla Bypass
 *    	  - obsługa diod LED czerwonej i zielonej
 *    	  - ustawiany config 0 (u mnie jest 1)
 *   1.9 (2026-11-03)
 *   	- implementacja pomiaru częstotliwości: podział pasm na biny (przedziały) i pamiętanie wyniku strojenia dla danego binu w trzech bankach
 *   	- automatyczne wczytywanie ustawień z binu dla zmierzonej częstotliwości
 *   2.0 WIP (2026-11-10)
 *   	- AUTO na TX: auto-check SWR, wybór banku, progi ochronne 1.5 / 3.0
 *   	- RAM: 1649 B -> 595 B (PROGMEM + F()), usunięta diagnostyka wolnego SRAM
 *   	- przywrócone wczytywanie ustawień po zmianie pasma (Band Data -> last_bin)
 *   	- brak tłumienia (TUNE_REQUEST) pierwszej transmisji po zmianie pasma,
 *   	  gdy konfiguracja została wczytana z EEPROM; szybka ocena SWR bez
 *   	  czekania na pomiar częstotliwości
 *   2.0 WIP cd. (2026-11-11)
 *   	- auto-check pomija nieoznaczony pomiar SWR (fwd < 50) zamiast
 *   	  uznawać go za zły SWR — koniec zapętlenia ochrony np. na 6 MHz
 *   	- SWR 1.5-3.0 poza binami akceptowany bez tłumienia; ochrona PA
 *   	  dopiero od SWR >= 3.0 i natychmiast, bez czekania na szukanie
 *   	- powrót szybkiego ładowania banku 0 z pomiaru częstotliwości
 *   	  (jak auto_load_bin z 1.9, flaga applied_bin = "już ustawione")
 *   	- szukanie banków (~0.5 s) tylko po AUTO_SEARCH_MIN_TX_MS = 400 ms
 *   	  ciągłej nośnej — nie blokuje kluczowania CW
 *   	- TUNE_REQUEST na starcie TX tylko gdy stan przekaźników nieznany
 *   	  (koniec dławienia 6 dB na każdym elemencie, "ochrona: poprzedni SWR")
 *   	- Band Data: wybór binu najpierw z ostatniego pomiaru częstotliwości
 *   	  zrobionego W TYM paśmie (tablica RAM), potem last_bin z EEPROM,
 *   	  na końcu pierwszy zapisany bin pasma — mniej przełączeń po QSY
 *   2.0 WIP cd. (2026-11-12)
 *   	- bank = slot anteny (0..2), nie kolejka FIFO. Ostatnio zmierzony
 *   	  bank jest pamiętany per bin (RAM) i per pasmo (EEPROM 1021..1023),
 *   	  więc powrót na pasmo wczytuje właściwy bank, a nie zawsze bank 0
 *   	- pełne strojenie zapisuje do slotu pustego/najgorszego — nie kasuje
 *   	  konfiguracji innej anteny (koniec przesuwania FIFO)
 *   	- SWR >= 3.0: ochrona PA natychmiast, a po AUTO_SEARCH_MIN_TX_MS
 *   	  ciągłej nośnej automatyczna próba pozostałych banków (zmiana
 *   	  anteny objawia się właśnie skokiem SWR); max raz na 10 s
 *   2.0 WIP cd.2 (2026-11-12)
 *   	- Ls bit 7 = przekaźnik BEZ cewki (kawałek drutu). Zawsze wyłączony:
 *   	  max_ls = 0x7F na 160/80/60 m (mniej przeszukiwania), maska w
 *   	  set_relays() i przy odczycie EEPROM (stare wpisy z bitem 7 są
 *   	  bezpieczne — pomiar jak dla bitu wyzerowanego)
 *   2.0 WIP cd.3 (2026-11-12)
 *   	- histereza wyboru binu (BIN_HYST_HZ = 5 kHz): przejście w górę
 *   	  wg tabeli nominalnej, powrót w dół dopiero po spadku poniżej
 *   	  granicy — koniec klepania przekaźnikami bin 32 <-> 33 przy
 *   	  granicy 7.145 MHz na 40 m (szum pomiaru ±800 Hz w SSB)
 *   	- detekcja TX z histerezą czasową (TX_STOP_HOLD_MS = 500 ms):
 *   	  przerwy między sylabami nie kończą sesji TX (koniec resetu
 *   	  auto-check i TUNE_REQUEST co zdanie)
 *   	- AUTO_SEARCH_MIN_TX_MS liczony od początku ciągłej nośnej i tylko
 *   	  przy obecnym RF — szukanie banków nie startuje w przerwie SSB
 *   2.0 WIP cd.4 (2026-11-12)
 *   	- własny licznik częstotliwości (Timer1 jako licznik T1 + Timer2 OVF
 *   	  jako brama 10,24 ms) zamiast biblioteki FreqCounter. Biblioteka
 *   	  wyłączała Timer0 na czas bramy, więc millis() tracił ~9 ms na
 *   	  każde 22 ms i wszystkie timeouty biegły ~2x za wolno
 *   	- brama startuje TYLKO przy obecnej nośnej (wcześniej startowała
 *   	  w ciszy, a SSB zaczynający się w środku bramy dawał zaniżenie
 *   	  o kilka % — stąd bin 27 zamiast 32)
 *   	- wynik ważny tylko gdy nośna jest na starcie i końcu bramy;
 *   	  mediana 3 próbek, które muszą wypaść w tym samym binie lub
 *   	  w dwóch sąsiednich (próg "binowy", nie w Hz — biny mają 15..56 kHz)
 *   2.0 WIP cd.5 (2026-11-12)
 *   	- poprawiony preskaler Timer2 w liczniku freq: ma być SAMO CS22
 *   	  (100 = /64 → 1,024 ms). CS22|CS21 (110) to /256 → brama 40,96 ms
 *   	  i pomiar 4x za duży (7,024 MHz pokazywało 28,087 MHz = bin 61
 *   	  z 10 m, więc auto-load wybierał złe biny)
 *   	- current_freq_hz zerowane na starcie TX i przy zmianie pasma —
 *   	  LCD nie pokazuje już "zamarzniętej" częstotliwości z poprzedniego
 *   	  nadawania, zanim nie ma świeżego pomiaru
 *   	- ekran startowy: górna linia = wersja (FW_VERSION), dolna = data
 *   	  wersji (FW_DATE), zamiast "ATU-500"; 1,5 s zamiast 0,5 s
 *   	- FREQ_CAL_FACTOR skalibrowany na 0.999841 (nośna 7.024 MHz zgodna
 *   	  ze wskazaniem radia); auto-load binu działa raz na nadawanie
 *   2.0 WIP cd.6 (2026-11-13)
 *   	- górna linia LCD (show_pwr): pole mocy zawsze 4 znaki
 *   	  ("0.00", "12.3", " 100") przez print_power_w(); wcześniej
 *   	  4-znakowa moc + spacja po znaczniku bypassu dawały 17 znaków
 *   	  na 16-kolumnową linię — w RX (moc 0.00) gubiła się ostatnia
 *   	  litera pola ("pF" → "p", "uH" → "u"), a przy mocy >= 100 W
 *   	  (3 znaki) całe pole przesuwało się o kolumnę. Usunięta
 *   	  dodatkowa spacja po znaczniku bypassu: "W" stoi teraz zawsze
 *   	  w kolumnie 8, pole Ls/Cp/freq w kolumnach 10..15
 *   2.0 WIP cd.7 (2026-11-15)
 *   	- build przeniesiony z Sloebera (Windows) na arduino-cli w WSL Ubuntu:
 *   	  ./build.sh, rdzeń arduino:avr@1.8.6 (ten sam avr-gcc 7.3.0)
 *   	- #include <Arduino.h> przeniesione na początek szkicu — arduino-cli
 *   	  nie dokleja nagłówka, więc uint16_t w CAP_PF/IND_NH nie był znany
 *   	- rozmiary po zmianie toolchainu: Program 28430 B (−8 B),
 *   	  Data 724 B (+95 B — nowsze wersje Bounce2/MCP23017, nie kod)
 *   2.0 WIP cd.8 (2026-11-16)
 *   	- komunikaty "Strojenie!", "Zwieksz moc" i "Zmniejsz moc"
 *   	  przeniesione do drugiej linii LCD — górna linia zawsze pokazuje
 *   	  bieżącą moc (PWR=), także podczas oczekiwania na właściwy poziom
 *   	  mocy i przy ostrzeżeniu o złym SWR
 *   	- podczas oczekiwania na moc (power_ok) górna linia odświeżana
 *   	  tylko przy zmianie wartości i max co POWER_LCD_REFRESH_MS
 *   	  (250 ms) — wcześniej cała linia szła po I2C co 50 ms, cyfry
 *   	  migały, a strojenie było wolniejsze
 *   	- przywrócony pomiar czasu strojenia w logu:
 *   	  "TUNE czas: X.Y s (Z ms), bank z EEPROM" albo
 *   	  "... , pelne, OK / NO_MATCH / ABORTED / POWER_TOO_HIGH"
 *   	  pod DEBUG lub CZAS_STROJENIA
 *   2.0 WIP cd.9 (2026-11-16)
 *   	- pełna obsada cewek: wlutowana brakująca L8 = 8,8 uH (bit 7 Ls).
 *   	  IND_NH[8] = {..., 8800}, compute_ls_nh() sumuje 8 bitów,
 *   	  z set_relays() i z EEPROM zniknęła maska 0x7F — bit 7 jest
 *   	  teraz normalnie zapisywany i odczytywany
 *   	- max_ls = 0xFF na 160/80/60 m (0x7F było tam tylko dlatego,
 *   	  że bit 7 nie miał cewki); 40 m i wyżej bez zmian — 8,8 uH
 *   	  jest tam nieprzydatne, a tylko wydłużałoby skan zgrubny
 *   	- LCD: indukcyjność od 10 uH drukowana jako "17.2uH" — jedna
 *   	  cyfra po kropce, żeby pole nadal miało 6 znaków (kolumny 10..15)
 *   2.0 WIP cd.10 (2026-11-16)
 *   	- optymalizacja czasu pełnego strojenia (wynik bez zmian):
 *   	  fallback 2D w atu_tune() tylko gdy wynik jest słabszy niż
 *   	  SWR 1,5 (ATU_RL_DONE = 1400 = 14 dB). Wcześniej flaga `done`
 *   	  nigdy nie była ustawiana, więc skan 2D chodził ZAWSZE i to
 *   	  w obu konfiguracjach — główna strata czasu pełnego strojenia
 *   	- ta sama bramka obejmuje drugą konfigurację (ory CpLs);
 *   	  usunięte martwe ATU_RL_SKIP_2D / ATU_RL_SKIP_SECOND /
 *   	  ATU_RL_GOOD i błędne komentarze progów (metryka to rl_db*100)
 *   	- power_ok(): usunięta lokalna flaga `first`, która wymuszała
 *   	  rysowanie górnej linii LCD przy KAŻDYM punkcie strojenia
 *   	  (~6 ms po I2C 100 kHz); throttling działa teraz naprawdę
 *   	- log per punkt (set_relays, power_ok) wydzielony do DEBUG_TUNE
 *   	  (domyślnie OFF) — to ~8 ms na punkt; pod DEBUG zostają
 *   	  tylko podsumowania
 *   	- atu_measure(): druga porcja sample_fwd_ref() tylko gdy pierwsza
 *   	  próbka miała fwd < 50 (power_ok czekał na moc); wcześniej
 *   	  32 analogRead na punkt szły zawsze
 *   	- "TUNE czas" podaje też liczbę pomiarów i rl zwycięzcy
 *   2.0 WIP cd.11 (2026-11-16)
 *   	- P3a: start "na ciepło" — pełne strojenie zaczyna od najlepszego
 *   	  zapisanego banku binu (try_stored_banks), a nie od 0,0. Jeden
 *   	  pomiar zamiast skanu zgrubnego; jeśli zapisany punkt daje już
 *   	  SWR <= 1,5, strojenie kończy się po tym jednym pomiarze, a gdy
 *   	  jest lepszy niż SWR 3 (ATU_RL_WARM_MIN), square+rect dociągają
 *   	  wynik bez 256-punktowej siatki zgrubnej
 *   	- atu_tune(p, start, hw): nowy parametr start (NULL = zimny start
 *   	  jak w oryginale K6JCA); start brany jest tylko dla etapu
 *   	  o zgodnej konfiguracji LsCp/CpLs
 *   	- log per etap: "TUNE etap N: LsCp ory/cieply/trafiony/2D rl=X,
 *   	  Y pom." — widać, ile kosztuje skan zgrubny, a ile square+rect
 *   	- atu_stage_count()/atu_stage_get(): przebieg strojenia w
 *   	  statycznej tablicy w atu_tune.cpp (33 B SRAM) — tylko do logu,
 *   	  algorytm tego nie czyta; nie w atu_result_t, bo powiększanie
 *   	  struktury zwracanej przez wartość kosztowało flash
 *   2.0 WIP cd.12 (2026-11-16)
 *   	- bramki etapów 2 i 4 na podstawie pomiaru z cd.11 (160 m:
 *   	  400 pomiarów, 10,5 s; ory 367/424, zwycięzca 2D LsCp 2033):
 *   	- etap 2 (ory CpLs) tylko gdy etap 1 >= ATU_RL_WARM_MIN (600) —
 *   	  w głębokim dołku druga topologia prawie nigdy nie wygrywa,
 *   	  a kosztowała 57 pomiarów (~1,5 s)
 *   	- etap 4 (2D CpLs) tylko gdy 2D LsCp < ATU_RL_DONE — ta sama
 *   	  zasada co dla etapu 2; kosztował 102 pomiary (~2,7 s) i dał
 *   	  rl=441 przy 2033 z 2D LsCp
 *   	- razem w tym przebiegu ~4 s mniej, zwycięzca bez zmian
 *   2.0 WIP cd.13 (2026-11-16)
 *   	- auto-check nie podmienia dobrego dopasowania na wpis z EEPROM:
 *   	  gdy bieżące przekaźniki dają SWR < 1.5, auto-load jest pomijany,
 *   	  a stan "adoptowany" dla zmierzonego binu (applied_bin = bin,
 *   	  applied_bank = -1, bez wpisu w EEPROM). Objaw z 2026-11-16:
 *   	  3.510 MHz -> bin 10 bank 2 (SWR 1,27), po QSY na 3.525 MHz
 *   	  (bin 11) nadal SWR 1,09, ale następne nadawanie ładowało
 *   	  bank 0 binu 11 (SWR 48) i SWR skakał 1,1 -> 43
 *   	- dobra SWR nie kończy auto-checku, dopóki nie ma pomiaru
 *   	  częstotliwości (pierwsze ~70 ms TX) — wcześniej akceptował
 *   	  pomiar z nieaktualnym applied_bin, więc stan przekaźników nie
 *   	  był przypisany do właściwego binu
 *   	- LCD tryb 1: bank pokazywany tylko gdy dotyczy tego samego binu
 *   	  co numer (koniec "#11b2" dla binu 11 z bankiem z binu 10)
 *   	- przerwane TUNE (ATU_ABORTED) przywraca dopasowanie sprzed
 *   	  naciśnięcia TUNE; wcześniej ind/cap zostawały 0/0, update_rel()
 *   	  otwierał wszystkie L i C, a SWR po aborcie skakał > 10
 *   2.0 WIP cd.14 (2026-11-17)
 *   	- nowy przycisk RESET (A0): pierwsze naciśnięcie zeruje ustawienia
 *   	  (wszystkie cewki i kondensatory OFF, Ls=0 Cp=0), a kolejne
 *   	  przełączają config LsCp <-> CpLs bez ruszania Ls/Cp
 *   	- config widać na LCD (tryb 0): indukcyjność w górnej linii =
 *   	  LsCp, pojemność w górnej linii = CpLs — bez zmian w show_pwr()
 *   	- przycisk działa poza TUNE i poza BYPASS; po resecie
 *   	  applied_bin/applied_bank = -1, bo stan nie pochodzi z EEPROM
 *   2.0 WIP cd.15 (2026-11-18)
 *   	- strojenie wymuszone (długie TUNE) próbuje OBU konfiguracji:
 *   	  etap ory LsCp i ory CpLs chodzą zawsze (bez bramki SWR 1,5),
 *   	  a wygrywa lepszy wynik. Powód: 3566 kHz dawało się zestroić
 *   	  dopiero w CpLs, a krótkie TUNE kończyło na LsCp
 *   	- fallback 2D przy wymuszonym strojeniu bramkowany progiem
 *   	  ATU_RL_BEST = 2500 (SWR ~1,1) zamiast ATU_RL_DONE (1,5) —
 *   	  oba skany 2D chodzą, dopóki najlepszy wynik jest słabszy
 *   	- atu_tune(p, start, force, hw): nowy parametr force; przy
 *   	  force = true start "na ciepło" jest ignorowany (pełny skan)
 *   	- krótkie TUNE bez zmian (ta sama szybka ścieżka co w cd.12)
 *   	- test 2026-11-18, 3566 kHz: LsCp 1,46 (rl 1460) vs CpLs 2D
 *   	  1,02 (rl 4176), 503 pomiary / 16,4 s, wynik w bin 13 bank 2
 *   2.0 WIP cd.16 (2026-11-28)
 *   	- ATU_SETTLE_MS 22 -> 12 ms po pomiarach RM85 (LA1010, 2026-11-28).
 *   	  Wszystkie cewki mają Zenerę 27 V na pinie 9 ULN2803 (plus diody
 *   	  wewnątrz ULN2803), SW — transil 27 V, więc czasy są skrócone.
 *   	  Najdłuższe istotne zdarzenie: 8,08 ms (NC zwiera cewkę przy
 *   	  WYŁĄCZANIU; dla C/NO najdłuższe jest załączenie = 5,1 ms).
 *   	  Czasy mierzone do ustabilizowania po odbiciach, więc 12 ms daje
 *   	  ~4 ms zapasu. Pełne strojenie ~10 ms krótsze na punkt (~5 s / 500)
 *   	- tools/relays_time_tests: tryb TEST_RELAY_MASK do przełączania
 *   	  kilku przekaźników naraz (test zapadu 5 V i czasów przy zmianie
 *   	  całego portu, jak w set_relays())
 *   	- ATU_SETTLE_MS przeniesione do atu_tune.h — jedna wartość dla
 *   	  algorytmu i .ino. Auto-load: delay(30) -> ATU_SETTLE_MS,
 *   	  measure_swr_for: delay(50) -> ATU_SETTLE_MS. Szukanie banków
 *   	  ~40 ms krótsze na bank, auto-load ~18 ms
 *   	- test 2026-11-28, 3510 kHz (to samo obciążenie): cd.15 26,5
 *   	  ms/pomiar vs cd.16 15,9 ms/pomiar; pełne 4-etapowe 10,5 s ->
 *   	  6,4-6,8 s, 2-etapowe 5,4-5,6 s -> 3,4 s. rl bez pogorszenia
 *   	  (SWR 1,008-1,02). 12 ms zostaje — 10 ms odrzucone (za mały zapas)
 *   2.0 WIP cd.17 (2026-11-28)
 *   	- LCD tryb 1: gdy nie ma świeżego pomiaru częstotliwości
 *   	  (current_freq_hz == 0 — RX po starcie, początek TX, TUNE),
 *   	  bin do wyświetlenia bierze applied_bin zamiast freq_to_bin(0).
 *   	  Wcześniej po TUNE (pomiar freq wstrzymany przez tune_flag)
 *   	  LCD pokazywał "  ----" mimo znanego banku; teraz np. "#13b2"
 *   	  (slot '-' gdy bank nieznany). Sama częstotliwość nadal wymaga
 *   	  nośnej (3 bramki ~66 ms), bez RF jest "  --- "
 *   2.0 WIP cd.18 (2026-11-28)
 *   	- diagnostyka pomiaru częstotliwości pod DEBUG: co 250 ms
 *   	  "FREQ brama: raw=... rf=... n=..." (raw z bramki, obecność
 *   	  nośnej, liczba próbek filtra) oraz "FREQ: ..." przy nowym
 *   	  wyniku; timeout bramy też jest logowany. Pozwala odróżnić brak
 *   	  impulsów T1 (raw=0) od odrzucenia przez filtr/bin (raw>0).
 *   	  LCD bez zmian: "  --- " = current_freq_hz == 0 (brak pomiaru)
 */

/* Arduino.h MUSI być przed stałymi poniżej: bez niego uint16_t nie jest
 * znany. Sloeber doklejał #include <Arduino.h> na początek sloeber.ino.cpp,
 * arduino-cli tego nie robi (2026-11-15, przejście na WSL/Linux). */
#include <Arduino.h>

#define DEBUG
#define CZAS_STROJENIA
/* Per-punktowy log strojenia (set_relays, power_ok). Włączany osobno, bo
 * przy pełnym strojeniu to kilka kB na sekundę po Serial 115200 — każde
 * wywołanie set_relays/power_ok to ~8 ms, czyli ~20% czasu pomiaru.
 * Pod samym DEBUG zostają tylko podsumowania (bin, bank, czas, wynik). */
/* #define DEBUG_TUNE */
/* Próg akceptacji SWR przy automatycznym wyborze banku. Jeśli żaden
 * zapisany bank nie daje SWR <= tej wartości, uruchamiane jest pełne
 * strojenie. 1.5 = ~14 dB RL. */
#define ATU_BANK_ACCEPT_SWR  1.5f
/* Długie przytrzymanie TUNE (> 1 s) = wymuś pełne strojenie, pomiń banki. */
#define TUNE_LONGPRESS_MS  1000
/* Pojemności i indukcyjności poszczególnych przekaźników.
 * PROGMEM: dane stałe trzymamy w Flash, nie w RAM (oszczędność 30 B). */
static const uint16_t CAP_PF[8] PROGMEM = { 10, 22, 44, 94, 200, 440, 940, 1820 };
/* Pełna obsada cewek (Ind1..Ind8): L8 = 8,8 uH wlutowana 2026-11-16.
 * Razem 17,22 uH. */
static const uint16_t IND_NH[8] PROGMEM = { 50, 100, 220, 450, 1000, 2200, 4400, 8800 };
/* Progi mocy na linii (W) podczas strojenia.
 * Poniżej MIN — ATU czeka, wyświetla "Zwieksz moc" (druga linia LCD).
 * Powyżej MAX — ATU czeka, wyświetla "Zmniejsz moc" (druga linia LCD),
 * a górna linia pokazuje bieżącą moc. */
#define ATU_TUNE_POWER_MIN_W    10.0f
#define ATU_TUNE_POWER_MAX_W  250.0f
/* Minimalny odstęp odświeżania mocy na LCD podczas oczekiwania na
 * właściwy poziom (ms). Pętla power_ok() chodzi co 50 ms, a wypisanie
 * górnej linii po I2C zajmuje kilka ms — bez tego ograniczenia cyfry
 * mocy migały i strojenie było wolniejsze. */
#define POWER_LCD_REFRESH_MS    500
/* Czas wygaszenia podświetlenia LCD po ustaniu aktywności (ms). */
#define LCD_BACKLIGHT_TIMEOUT_MS  10000UL
/* Wersja firmware i data wersji — pokazywane na LCD przy starcie:
 * górna linia = FW_VERSION, dolna = FW_DATE. Utrzymywać zgodnie
 * z ostatnim wpisem w "Historii zmian" na górze tego pliku. */
#define FW_VERSION  "2.0 WIP cd.18"
#define FW_DATE     "2026-11-28"
/* Pomiar częstotliwości — Timer1 liczy impulsy T1 (D5) za dzielnikiem /8,
 * bramę odmierza Timer2 (przerwanie przepełnienia). Kalibracja z testów:
 * poprawka 0.999841 (dopasowana na 7.024 MHz, zgodna ze wskazaniem radia). */
#define FREQ_GATE_TICKS    10	/* brama = 10 × 1,024 ms = 10,24 ms */
#define FREQ_GATE_US       10240UL	/* dokładna długość bramy [µs] */
#define FREQ_DIVIDER       8
/* Poprawka kalibracyjna. Wynik = raw × FREQ_DIVIDER / brama × ta stała,
 * więc dla danej bramy jest to po prostu mnożnik skali — zmiana bramy
 * (np. 10,24 ms zamiast 10 ms) NIE wymaga rekalibracji, bo brama jest
 * podstawiona we wzorze.
 * Rekalibracja (gdy LCD w trybie "freq" nie zgadza się ze wskazaniem
 * radia): wgrać FREQ_CAL_FACTOR = 1.0, nadać nośną o znanej F (np. CW/FT8
 * na 7.074000 MHz), odczytać zmierzone M i ustawić F/M. */
#define FREQ_CAL_FACTOR    0.999841f
/* Mediana z 3 pomiarów — pojedynczy "urwany" wynik (nośna pojawiła się
 * w środku bramy) dawał zaniżenie o kilka % = biny 27 zamiast 32. */
#define FREQ_SAMPLES       3

/* SWR powyżej tej wartości → PA wymaga ochrony (tłumik 6 dB). */
#define AUTO_SWR_PROTECT_THRESHOLD  3.0f

/* SWR powyżej tej wartości → warto poszukać lepszego banku w binie. */
#define AUTO_SWR_SEARCH_THRESHOLD   1.5f

/* Czas od TX start do sprawdzenia SWR — musi wystarczyć na stabilizację
 * ADC i pierwszy pomiar freq. */
#define AUTO_SWR_CHECK_DELAY_MS  40	// 1 tick pomiaru (22 ms) + zapas

/* Minimalny czas ciągłej nośnej, po którym auto-check może uruchomić
 * szukanie banków (try_stored_banks: do 3 banków × (settle + 5 próbek) —
 * ~3 × 80 ms). Krótkie elementy CW nie mogą płacić takiej blokady —
 * szukanie odpala się dopiero przy dłuższej nośnej (SSB, FT8, TUNE). */
#define AUTO_SEARCH_MIN_TX_MS  400

/* Odstęp między automatycznymi próbami innych banków przy SWR >= 3.0.
 * Zapobiega cyklicznemu przełączaniu przekaźników, gdy żadna antena
 * nie ma zapisanego dopasowania (np. przerwa w antenie). */
#define AUTO_BANK_SEARCH_COOLDOWN_MS  10000UL

/* Histereza wyboru binu na osi częstotliwości [Hz]. Przejście w górę
 * (do wyższego binu) idzie wg tabeli BAND_BINS, a powrót w dół dopiero
 * po spadku częstotliwości o BIN_HYST_HZ poniżej granicy binu. Bez tego
 * szum pomiaru (LSB = 800 Hz przy bramce 10 ms, w SSB dochodzi modulacja)
 * przy granicy 7.145 MHz klepał przekaźnikami: bin 32 <-> 33. */
#define BIN_HYST_HZ  5000UL

/* Czas bez RF, po którym uznajemy, że nadawanie się skończyło (ms).
 * W SSB przerwy między sylabami dają fwd ≈ 0. Bez tej zwłoki każde
 * zdanie startowało nową sesję TX: reset auto-check, TUNE_REQUEST OFF/ON
 * i ponowne wczytywanie binu (dodatkowe źródło przełączeń). */
#define TX_STOP_HOLD_MS  500

#define MODE_BUTTON_PIN   A3   // przełączanie trybu wyświetlania LCD button4, prawy górny

//#define SERIAL_RX_BUFFER_SIZE 16
#include "ATU_500.h"

#include <EEPROM.h>
#include <math.h>
#include <string.h>

#include "LiquidCrystal_I2C.h"
LiquidCrystal_I2C lcd(0x27, 16, 2);

#include <Adafruit_MCP23X08.h>
Adafruit_MCP23X08 mcp_c;
Adafruit_MCP23X08 mcp_l;

#include "Bounce2.h"
Bounce tune_b = Bounce();
Bounce bypass_b = Bounce();
bool bypass_flag = false; /* true = wszystkie przekaźniki OFF */
Bounce mode_b = Bounce();	// przycisk zmiany wyświetlania
Bounce reset_b = Bounce();	// reset Ls=0/Cp=0 + przełączanie config

/* Prototypy funkcji używanych w tym pliku przed ich definicją.
 * arduino-cli generuje je sam do build/sketch/ATU_500.ino.cpp, więc dla
 * kompilacji są zbędne — ale Sloeber/C DT parsuje sam plik .ino i bez nich
 * raportuje "'tune_request' was not declared in this scope" oraz kaskadę
 * fałszywych błędów w indeksie. Definicje są niżej w tym samym pliku
 * (tune_request, measure_power_w, update_leds, print_power_w). */
static inline void tune_request(bool active);
static float measure_power_w(void);
static void update_leds(float swr, bool has_rf);
static void print_power_w(float p_w);

/* =========================================================================
 *  Pomiar częstotliwości — własny licznik, bez biblioteki FreqCounter.
 *
 *  Timer1 (16 bit) liczy impulsy na T1 = D5 (za zewnętrznym dzielnikiem /8),
 *  Timer2 (przerwanie przepełnienia, preskaler 64 → 1,024 ms) odmierza bramę.
 *
 *  Dlaczego nie FreqCounter:
 *   1) `start()` wyłącza przerwanie Timer0 na czas bramy, więc millis()
 *      traci ~9 ms na każde 22 ms — wszystkie timeouty (TX_STOP_HOLD_MS,
 *      AUTO_SEARCH_MIN_TX_MS, cooldown, delay()) biegły ~2x za wolno.
 *   2) Brama startowała niezależnie od obecności nośnej. Gdy SSB zaczynał
 *      się w środku bramy, wynik był zaniżony o brakujący ułamek —
 *      obserwowane w logu 2% (6.99 MHz zamiast 7.145 MHz = bin 27).
 *
 *  Tutaj: bramę uruchamiamy TYLKO przy obecnym RF, wymagamy RF także na
 *  końcu bramy, a wynik przechodzi przez medianę 3 próbek.
 *  Biblioteka FreqCounter jest usunięta z projektu (2026-11-12) — jej
 *  TIMER2_COMPA kolidowałby z naszym ISR (TIMER2_OVF).
 * ========================================================================= */
static uint32_t current_freq_hz = 0; /* Hz, 0 = brak sygnału */
static bool freq_measure_active = false;
static unsigned long freq_measure_start = 0;

#include <avr/interrupt.h>

static volatile uint16_t fc_count;   /* TCNT1 na koniec bramy */
static volatile uint8_t  fc_mlt;     /* przepełnienia Timer1 w bramie */
static volatile uint8_t  fc_ticks;   /* ticki bramy (1,024 ms) */
static volatile bool     fc_ready;

static uint32_t freq_samples[FREQ_SAMPLES];
static uint8_t  freq_sample_n;

ISR(TIMER2_OVF_vect)
{
	/* Sprawdzenie przepełnienia Timer1 musi być co ~1 ms: przy 6 m
	 * (52 MHz / 8 = 6,5 MHz) 16-bit licznik przepełnia się co ~10 ms. */
	if (TIFR1 & (1 << TOV1)) {
		fc_mlt++;
		TIFR1 = (1 << TOV1);	/* flagę kasuje się wpisaniem 1 */
	}
	if (++fc_ticks >= FREQ_GATE_TICKS) {
		TCCR1B &= (uint8_t) ~0x07;	/* stop licznika T1 */
		fc_count = TCNT1;
		if (TIFR1 & (1 << TOV1)) {	/* przepełnienie tuż przed stopem */
			fc_mlt++;
			TIFR1 = (1 << TOV1);
		}
		TIMSK2 &= (uint8_t) ~(1 << TOIE2);
		fc_ready = true;
	}
}

static uint8_t display_mode = 0; /* 0 = główny (L/C), 1 = częstotliwość */
/* Nowa logika automatycznego ładowania binu przy nadawaniu. */
static bool tx_active = false; /* czy nadawanie trwa */
/* Bin, którego bank 0 jest aktualnie ustawiony na przekaźnikach.
 * -1 = nieznany. Pozwala pominąć przełączanie, gdy nic się nie zmieniło
 * (dawny auto_load_bin z 1.9: "juz ustawione, pomijam"). */
static int  applied_bin             = -1;
/* Bank (slot anteny) aktualnie ustawiony na przekaźnikach dla applied_bin.
 * -1 = nieznany. Pamiętany bank pozwala po QSY wrócić do konfiguracji
 * tej samej anteny, a nie do banku 0 (inna antena). */
static int8_t applied_bank          = -1;
/* Czas ostatniej automatycznej próby innych banków przy SWR >= 3.0. */
static unsigned long last_bank_search_ms = 0;
static bool band_changed_since_tx  = true;   /* pierwszy TX po starcie = traktuj jak zmianę */
static bool band_config_loaded     = false;  /* czy po zmianie pasma wczytano ustawienia z EEPROM */
static bool freq_fresh = false; /* czy freq zmierzona od początku TX */
static bool auto_load_done = false; /* czy próbowaliśmy auto-load w tej sesji TX */
static unsigned long tx_start_ms = 0;
/* Histereza czasowa detekcji TX (TX_STOP_HOLD_MS):
 *   tx_last_rf_ms — ostatni tick pomiaru z RF >= TX_DETECT_MIN_W,
 *   rf_since_ms   — początek bieżącej ciągłej nośnej (dla AUTO_SEARCH_MIN_TX_MS),
 *   rf_present    — czy poprzedni tick miał RF. */
static unsigned long tx_last_rf_ms = 0;
static unsigned long rf_since_ms   = 0;
static bool rf_present = false;

static bool need_tune_warning = false; /* "Strojenie!" w drugiej linii LCD */

/* last_bank_per_bin: 2 bity na bin. 3 = nieznany, 0/1/2 = numer banku.
 * 112 binów × 2 bity = 224 bity = 28 bajtów. */
static uint8_t last_bank_bits[(TOTAL_BINS * 2 + 7) / 8];   /* 28 B */

/* bin_searched_ok: 1 bit na bin.
 * 112 binów × 1 bit = 112 bitów = 14 bajtów. */
static uint8_t bin_searched_bits[(TOTAL_BINS + 7) / 8];    /* 14 B */

/* Dostęp do last_bank (0..2 lub 3 = nieznany). */
static inline uint8_t get_last_bank(uint8_t bin)
{
    return (last_bank_bits[bin >> 2] >> ((bin & 3) * 2)) & 0x03;
}

static inline void set_last_bank(uint8_t bin, uint8_t val)
{
    uint8_t sh = (bin & 3) * 2;
    last_bank_bits[bin >> 2] =
        (last_bank_bits[bin >> 2] & ~(0x03 << sh)) | ((val & 0x03) << sh);
}

/* Dostęp do bin_searched_ok. */
static inline bool get_searched(uint8_t bin)
{
    return (bin_searched_bits[bin >> 3] >> (bin & 7)) & 0x01;
}

static inline void set_searched(uint8_t bin)
{
    bin_searched_bits[bin >> 3] |= (1 << (bin & 7));
}

/* =========================================================================
 *  Biny częstotliwościowe (per K6JCA).
 *  Każde pasmo podzielone na przedziały (biny); każdy bin ma własny
 *  wpis FIFO 3-bankowy w EEPROM.
 *
 *  start_hz — dolna granica pierwszego binu [Hz]
 *  size_hz  — szerokość binu [Hz]
 *  count    — liczba binów w tym paśmie
 *  base     — indeks pierwszego binu w tablicy globalnej (0..TOTAL_BINS-1)
 * ========================================================================= */

typedef struct {
	uint32_t start_hz;
	uint32_t size_hz;
	uint16_t count;
	uint16_t base;
} band_bins_t;

static const band_bins_t BAND_BINS[] PROGMEM = { { 1800000UL, 20000UL, 10, 0 }, /* 160m: 1.800–2.000 MHz */
{ 3500000UL, 20000UL, 16, 10 }, /*  80m: 3.500–3.820 MHz */
{ 5351500UL, 15000UL, 1, 26 }, /*  60m: 5.3515–5.3665 MHz */
{ 6995000UL, 25000UL, 9, 27 }, /*  40m: 6.995–7.220 MHz */
{ 10095000UL, 30000UL, 2, 36 }, /*  30m: 10.095–10.155 MHz */
{ 13955000UL, 50000UL, 7, 38 }, /*  20m: 13.955–14.305 MHz */
{ 18063000UL, 34000UL, 4, 45 }, /*  17m: 18.063–18.199 MHz */
{ 20995000UL, 50000UL, 9, 49 }, /*  15m: 20.995–21.445 MHz */
{ 24885000UL, 55000UL, 2, 58 }, /*  12m: 24.885–24.995 MHz */
{ 27995000UL, 56000UL, 31, 60 }, /*  10m: 27.995–29.731 MHz */
{ 49995000UL, 200000UL, 10, 91 }, /*   6m: 49.995–51.995 MHz */
};
#define BAND_BINS_N   (sizeof(BAND_BINS) / sizeof(BAND_BINS[0]))

/* Fallback bin per Band Data (bez pomiaru freq / pomiar się nie udał).
 *   BAND_160 (0) → 101
 *   BAND_80  (1) → 102
 *   ...
 *   BAND_6  (10) → 111
 */
int band_to_bin(uint8_t band_code) {
	if (band_code > 10)
		return -1; /* > BAND_6 */
	return TOTAL_FREQ_BINS + band_code;
}

/* Znajdź pierwszy freq bin w obrębie pasma (indeks w BAND_BINS[])
 * który ma zapisany bank 0.
 * Zwraca indeks globalny binu (0..TOTAL_FREQ_BINS-1) lub -1. */
static int band_first_stored_freq_bin(uint8_t band_idx) {
	if (band_idx >= BAND_BINS_N)
		return -1;

	const band_bins_t *b = &BAND_BINS[band_idx];
	uint16_t count = pgm_read_word(&b->count);
	uint16_t base = pgm_read_word(&b->base);
	for (uint16_t k = 0; k < count; k++) {
		uint16_t bin_global = base + k;
		atu_point_t p;
		if (eeprom_bin_read((uint8_t) bin_global, 0, &p)
				|| eeprom_bin_read((uint8_t) bin_global, 1, &p)
				|| eeprom_bin_read((uint8_t) bin_global, 2, &p)) {
			return bin_global;
		}
	}
	return -1;
}

/* Mapowanie częstotliwości [Hz] → globalny indeks binu.
 * cur_bin >= 0 włącza histerezę (Schmitt na osi częstotliwości):
 *   - przejście w górę (wyższy bin) idzie wg tabeli nominalnej,
 *   - powrót w dół dopiero, gdy częstotliwość spadnie o BIN_HYST_HZ
 *     poniżej dolnej granicy binu cur_bin.
 * Bez tego szum pomiaru przy granicy binu (np. 7.145 MHz na 40 m)
 * klepał przekaźnikami 32 <-> 33.
 * Zwraca -1, gdy częstotliwość poza wszystkimi pasmami. */
static int freq_to_bin_ex(uint32_t freq_hz, int cur_bin) {
	if (freq_hz == 0)
		return -1;

	for (uint8_t i = 0; i < BAND_BINS_N; i++) {
		const band_bins_t *b = &BAND_BINS[i];
		uint32_t start_hz = pgm_read_dword(&b->start_hz);
		uint32_t size_hz = pgm_read_dword(&b->size_hz);
		uint16_t count = pgm_read_word(&b->count);
		uint16_t base = pgm_read_word(&b->base);
		uint32_t band_end = start_hz + size_hz * count;
		if (freq_hz >= start_hz && freq_hz < band_end) {
			uint32_t off = freq_hz - start_hz;
			uint16_t bin_in_band = off / size_hz;
			if (bin_in_band >= count)
				bin_in_band = count - 1;
			/* Ten sam bin, w którym już jesteśmy (cur_bin wyżej niż
			 * wynik nominalny) — trzymamy go w obszarze histerezy. */
			if (cur_bin >= (int) base && cur_bin < (int) (base + count)
					&& cur_bin > (int) base + (int) bin_in_band) {
				uint32_t low_hz = start_hz
						+ (uint32_t) (cur_bin - (int) base) * size_hz;
				if (freq_hz >= low_hz - BIN_HYST_HZ)
					return cur_bin;
			}
			return base + bin_in_band;
		}
	}
	return -1;
}

int freq_to_bin(uint32_t freq_hz) {
	return freq_to_bin_ex(freq_hz, -1);
}

static int freq_to_bin_hyst(uint32_t freq_hz, int cur_bin) {
	return freq_to_bin_ex(freq_hz, cur_bin);
}

/* Indeks pasma (BAND_BINS[] = kod Band Data) dla dowolnego binu.
 * Biny fallback (101..111) mapują się wprost na swoje pasmo.
 * Zwraca -1, gdy bin poza zakresem. */
static int bin_band(int bin) {
	if (bin < 0 || bin >= TOTAL_BINS)
		return -1;
	if (bin >= TOTAL_FREQ_BINS)
		return bin - TOTAL_FREQ_BINS;	/* bin Band Data 101..111 */
	for (uint8_t i = 0; i < BAND_BINS_N; i++) {
		const band_bins_t *b = &BAND_BINS[i];
		uint16_t base = pgm_read_word(&b->base);
		uint16_t count = pgm_read_word(&b->count);
		if (bin >= (int) base && bin < (int) (base + count))
			return i;
	}
	return -1;
}

/* Wczytaj konfigurację binu. Kolejność:
 *   1) bank zapamiętany w RAM (ostatnio zaakceptowany przy nadawaniu),
 *   2) bank zapisany dla pasma w EEPROM (przetrwa restart),
 *   3) pierwszy ważny bank (0, 1, 2).
 * Zwraca true, gdy wpis istnieje; *bank_out = numer banku. */
static bool load_bin_bank(uint8_t bin, atu_point_t *pt, uint8_t *bank_out)
{
	uint8_t b = get_last_bank(bin);
	if (b < 3 && eeprom_bin_read(bin, b, pt)) {
		if (bank_out)
			*bank_out = b;
		return true;
	}

	int band = bin_band(bin);
	if (band >= 0) {
		int eb = eeprom_get_last_bank((uint8_t) band);
		if (eb >= 0 && eb < 3 && eeprom_bin_read(bin, (uint8_t) eb, pt)) {
			set_last_bank(bin, (uint8_t) eb);
			if (bank_out)
				*bank_out = (uint8_t) eb;
			return true;
		}
	}

	for (b = 0; b < 3; b++) {
		if (eeprom_bin_read(bin, b, pt)) {
			if (bank_out)
				*bank_out = b;
			return true;
		}
	}
	return false;
}

/* Zapamiętaj bank jako aktualnie używany: RAM (per bin) + EEPROM
 * (per pasmo: bank i bin). EEPROM.update pisze tylko przy zmianie. */
static void remember_bank(int bin, uint8_t bank)
{
	if (bin < 0 || bin >= TOTAL_BINS || bank > 2)
		return;
	set_last_bank((uint8_t) bin, bank);
	int band = bin_band(bin);
	if (band >= 0) {
		eeprom_set_last_bank((uint8_t) band, bank);
		eeprom_set_last_bin((uint8_t) band, bin);
	}
}

/* Pierwszy pusty slot (antenowy) w binie; -1, gdy wszystkie trzy zajęte. */
static int find_empty_bank(int bin)
{
	if (bin < 0 || bin >= TOTAL_BINS)
		return -1;
	for (uint8_t b = 0; b < 3; b++) {
		atu_point_t p;
		if (!eeprom_bin_read((uint8_t) bin, b, &p))
			return (int) b;
	}
	return -1;
}

/* Ostatni bin zmierzony w danym pasmie (tylko RAM, -1 = brak).
 * Dzięki temu po powrocie na pasmo wczytujemy konfigurację dla
 * częstotliwości, na której faktycznie pracowaliśmy, a nie dla
 * "last_bin" z EEPROM (który może pochodzić z innej częstotliwości). */
static int8_t last_band_freq_bin[BAND_BINS_N];

/* ---------------------- Zmienne globalne ------------------------------- */

byte pk_pwr_cnt, p_cnt, Auto;
static byte ind = 0, cap = 0, SW = 0xFF;
int forward, forward_max, PWR, SWR, P_max;
unsigned long czas_22ms, czas_250ms;
bool t22ms_flag, t250ms_flag, tune_flag;
static unsigned long tune_press_start_ms = 0;
static bool tune_long_press_fired = false;
static bool force_tune_flag = false;
/* Długie TUNE (>= TUNE_LONGPRESS_MS): pomija banki i uruchamia strojenie
 * wymuszone — atu_tune() z force = true próbuje obu topologii (LsCp i CpLs)
 * i celuje w SWR ~1,1 zamiast 1,5 (patrz atu_tune.h). */
/* Ustawiane, gdy TUNE zostanie naciśnięty w trakcie strojenia. Wykrywane
 * wewnątrz abort_requested()/power_ok(); widoczne dla kolejnych wywołań. */
static bool tune_abort_flag = false;
static bool lcd_backlight_on = true;
static unsigned long lcd_backlight_last_activity_ms = 0;
/* Zapamiętany stan L/C/cfg z chwili wejścia w BYPASS — przywracany
 * przy wyjściu, żeby BYPASS nie gubił ustawienia wybranego przez TUNE. */
static uint8_t bypass_saved_ind = 0;
static uint8_t bypass_saved_cap = 0;
static uint8_t bypass_saved_sw = 0;
static uint8_t bypass_saved_band = 0xFF;

byte L_invert = 0;

uint16_t adc_fwd;
uint16_t adc_rev;
float rl_db;
float swr;

atu_hw_t hw;
atu_band_params_t atu_band_params;

/* ---------------------- Union BAND DATA -------------------------------- */

union swaper {
	byte bajt;
	struct {
		unsigned char b0 :1;
		unsigned char b1 :1;
		unsigned char b2 :1;
		unsigned char b3 :1;
		unsigned char b4 :1;
		unsigned char b5 :1;
		unsigned char b6 :1;
		unsigned char b7 :1;
	} bit;
};

enum {
	BAND_160 = 0,
	BAND_80,
	BAND_60,
	BAND_40,
	BAND_30,
	BAND_20,
	BAND_17,
	BAND_15,
	BAND_12,
	BAND_10,
	BAND_6,
	BAND_NUM
};

byte current_band = 0x53;

/* =========================================================================
 *  Kalibracja ADC — correction() + adc_to_v_rf()
 *
 *  Łańcuch sygnału:
 *    linia → transformator (K_MULT=24) → dioda det. → dzielnik 3:1 → ADC
 *
 *  correction() przyjmuje napięcie z ADC [mV] i zwraca napięcie
 *  skorygowane [mV] PRZED dzielnikiem 3:1 (tzn. na wyjściu diody).
 *
 *  Napięcie na linii (peak):
 *    v_line = adc_to_v_rf(adc) × K_DIVIDER × K_MULT
 * ========================================================================= */

#define ADC_VREF_MV        5000.0f
#define K_MULT             24.0f    /* przełożenie transformatora couplera */
#define K_DIVIDER           3.0f    /* dzielnik 3:1 za detektorem          */
#define KOREKCJA_BAT41_10k

/* Punkty kalibracyjne: (mV_in, mV_out).
 * mV_out = mV_in + offset z tabeli. Punkt (0,0) dodany, żeby
 * charakterystyka przechodziła przez zero (fizycznie poprawne). */
static const struct {
	int in;
	int out;
} ATU_CAL[] = {  { 0, 0 }, { 171, 376 }, /* 171 + 205 */
{ 328, 543 }, /* 328 + 215 */
{ 582, 808 }, /* 582 + 226 */
{ 820, 1061 }, /* 820 + 241 */
{ 1100, 1350 }, /* 1100 + 250 */
{ 2181, 2441 }, { 3322, 3592 }, { 4623, 4903 }, { 5862, 6152 }, { 7146, 7446 },
		{ 8502, 8812 }, { 10500, 10820 }, };
#define ATU_CAL_N (sizeof(ATU_CAL) / sizeof(ATU_CAL[0]))

static int correction(int input) {
	if (input <= 0)
		return 0;
	if (input >= ATU_CAL[ATU_CAL_N - 1].in) {
		/* Powyżej ostatniego punktu — kontynuacja z ostatnim offsetem */
		return input + (ATU_CAL[ATU_CAL_N - 1].out - ATU_CAL[ATU_CAL_N - 1].in);
	}
	for (int i = 0; i < ATU_CAL_N - 1; i++) {
		if (input <= ATU_CAL[i + 1].in) {
			int dx = ATU_CAL[i + 1].in - ATU_CAL[i].in;
			int dy = ATU_CAL[i + 1].out - ATU_CAL[i].out;
			int x = input - ATU_CAL[i].in;
			return ATU_CAL[i].out + (x * dy) / dx;
		}
	}
	return input;
}

float adc_to_v_rf(uint16_t adc) {
	/* Prosta konwersja ADC → napięcie detektora [V].
	 * Bez correction() — dioda liniowa w zakresie pracy 50–500 W.
	 * Współczynnik 1.08 koryguje systematyczne zaniżenie pomiaru
	 * (wynik pomiarów porównawczych: 50–500 W). */
	return adc * (ADC_VREF_MV / 1024.0f) / 1000.0f * 1.08f;
}

/* =========================================================================
 *  Filtr medianowy ADC — MUSI być przed sample_fwd_ref
 * ========================================================================= */

uint16_t readADC_Filtered(uint8_t pin) {
	uint16_t sum = 0;
	uint16_t minVal = 1023;
	uint16_t maxVal = 0;

	for (uint8_t i = 0; i < 8; i++) {
		uint16_t val = analogRead(pin);
		sum += val;
		if (val < minVal)
			minVal = val;
		if (val > maxVal)
			maxVal = val;
	}
	sum -= (minVal + maxVal);
	return sum / 6;
}

/* =========================================================================
 *  Mostki sprzętowe dla atu_tune()
 * ========================================================================= */

bool set_relays(uint8_t ls, uint8_t cp, uint8_t config) {
	/* Pełna obsada cewek: wszystkie 8 bitów Ls są realne (bit 7 = L8 =
	 * 8,8 uH), więc żadnej maski tu nie ma. */
	set_sw(config);
	if (L_invert == 0) {
		mcp_l.writeGPIO(ls);
		mcp_c.writeGPIO(cp);
	} else {
		mcp_l.writeGPIO((uint8_t) ~ls);
		mcp_c.writeGPIO((uint8_t) ~cp);
	}

#if defined(DEBUG) && defined(DEBUG_TUNE)
	static uint8_t last_ls = 0xFF, last_cp = 0xFF;
	if (ls != last_ls || cp != last_cp) {
		last_ls = ls;
		last_cp = cp;
		Serial.print(F("set_relays: ls="));
		Serial.print(ls);
		Serial.print(F(" cp="));
		Serial.print(cp);
		Serial.print(F(" rb_l=0x"));
		Serial.print(mcp_l.readGPIO(), HEX);
		Serial.print(F(" rb_c=0x"));
		Serial.println(mcp_c.readGPIO(), HEX);
	}
#endif
	return true;
}

void sample_fwd_ref(uint16_t *fwd, uint16_t *rev) {
	adc_fwd = readADC_Filtered(FWD_PIN);
	adc_rev = readADC_Filtered(REF_PIN);
	if (fwd)
		*fwd = adc_fwd;
	if (rev)
		*rev = adc_rev;
}

int16_t read_rl(uint16_t adc_fwd_in, uint16_t adc_rev_in, float *rl_db_out,
		float *swr_out) {
	/* SWR i RL liczymy z surowych ADC (bez correction()).
	 * Uzasadnienie fizyczne: FWD i REV przechodzą przez identyczne
	 * detektory, więc ich stosunek jest niezależny od nieliniowości
	 * diody — niezależnie od tego, czy jest w obszarze kwadratowym,
	 * liniowym, czy na kolanie. correction() stosujemy tylko do
	 * pomiaru mocy (bezwzględny poziom FWD). */

	if (adc_fwd_in < 50) { /* za mało sygnału do wiarygodnego SWR */
		*rl_db_out = 0.0f;
		*swr_out = 99.9f;
		return -1;
	}

	float gamma = (float) adc_rev_in / (float) adc_fwd_in;
	if (gamma >= 0.99f)
		gamma = 0.99f; /* zabezpieczenie */

	*swr_out = (1.0f + gamma) / (1.0f - gamma);
	*rl_db_out = -20.0f * log10f(gamma); /* gamma==0 → ochrona */
	if (gamma <= 0.0f)
		*rl_db_out = 40.0f;

	return 0;
}

bool abort_requested(void) {
	/* Poza ręcznym TUNE (auto-szukanie banków przy nadawaniu) przerywamy,
	 * gdy zniknie nośna — inaczej power_ok() czekałby w pętli na moc,
	 * której już nie ma. */
	if (!tune_flag)
		return (adc_fwd < 50);
	if (tune_abort_flag)
		return true;

	tune_b.update();
	if (tune_b.fell()) {
#ifdef DEBUG
		Serial.println(F("abort_requested: TUNE -> abort"));
#endif
		tune_abort_flag = true;
		return true;
	}
	return false;
}

void delay_ms(uint16_t ms) {
	delay(ms);
}

bool power_ok(void) {
	static bool warning_shown = false;
	/* Ostatnio narysowana moc (dziesiątki W) i czas rysowania — górną
	 * linię odświeżamy tylko przy zmianie wartości i nie częściej niż
	 * POWER_LCD_REFRESH_MS. */
	static uint16_t shown_p10 = 0xFFFF;
	static unsigned long pwr_drawn_ms = 0;
	/* Ostatnio narysowany komunikat dolnej linii: -1 = brak,
	 * 0 = "Zwieksz moc", 1 = "Zmniejsz moc". */
	static int8_t shown_msg = -1;

	while (1) {
		if (abort_requested())
			return false;

		float v_fwd_det = adc_to_v_rf(adc_fwd);
		float v_fwd_line = v_fwd_det * K_DIVIDER * K_MULT;
		float p = (v_fwd_line * v_fwd_line) / 100.0f;

#if defined(DEBUG) && defined(DEBUG_TUNE)
		Serial.print(F("power_ok: fwd="));
		Serial.print(adc_fwd);
		Serial.print(F(" p="));
		Serial.print(p, 1);
		Serial.print(F(" -> "));
		Serial.println(
				(p >= ATU_TUNE_POWER_MIN_W && p < ATU_TUNE_POWER_MAX_W) ?
						F("OK") : (p < ATU_TUNE_POWER_MIN_W ? F("LOW") : F("HIGH")));
#endif

		/* Moc na górnej linii (tak jak show_pwr), a komunikat o zakresie
		 * mocy na dolnej — operator widzi bieżącą moc. Rysujemy tylko
		 * przy zmianie wartości i max co POWER_LCD_REFRESH_MS. Nie ma
		 * tu "pierwszej iteracji": power_ok() jest wołane przy KAŻDYM
		 * punkcie strojenia, więc bezwarunkowy rysunek kosztował ~6 ms
		 * (17 znaków po I2C 100 kHz) na każdy pomiar. Pierwszy rysunek
		 * wymusza sam warunek p10 != shown_p10 (start: 0xFFFF). */
		uint16_t p10 = (uint16_t) (p * 10.0f + 0.5f);
		if (p10 != shown_p10
				&& (millis() - pwr_drawn_ms) >= POWER_LCD_REFRESH_MS) {
			lcd.setCursor(0, 0);
			lcd.print(F("PWR="));
			print_power_w(p);
			lcd.print(F("W       "));
			shown_p10 = p10;
			pwr_drawn_ms = millis();
		}

		if (p >= ATU_TUNE_POWER_MIN_W && p < ATU_TUNE_POWER_MAX_W) {
			if (warning_shown) {
				warning_shown = false;
				shown_msg = -1;	/* komunikat wróci, gdy moc znowu wyjdzie z zakresu */

				/* Moc wróciła w zakres — na dolnej linii bieżący SWR. */
				float swr_local = 99.9f;
				if (adc_fwd >= 50) {
					float rl_local;
					read_rl(adc_fwd, adc_rev, &rl_local, &swr_local);
				}
				lcd.setCursor(0, 1);
				lcd.print(F("SWR="));
				if (swr_local >= 10.0f)
					lcd.print(swr_local, 1);
				else
					lcd.print(swr_local, 2);
				lcd.print(F("        "));
			}
			return true;
		}

		/* Moc poza zakresem — komunikat w drugiej linii (tylko przy
		 * zmianie, żeby nie mrugał co 50 ms). */
		int8_t msg = (p < ATU_TUNE_POWER_MIN_W) ? 0 : 1;
		if (msg != shown_msg) {
			lcd.setCursor(0, 1);
			if (msg == 0)
				lcd.print(F("Zwieksz moc     "));
			else
				lcd.print(F("Zmniejsz moc    "));
			shown_msg = msg;
		}

		warning_shown = true;

		delay(50);
		sample_fwd_ref(NULL, NULL);
	}
}

void hw_init(void) {
	hw.set_relays = set_relays;
	hw.sample_fwd_ref = sample_fwd_ref;
	hw.read_rl = read_rl;
	hw.power_ok = power_ok;
	hw.abort_requested = abort_requested;
	hw.delay_ms = delay_ms;
}
/* Zmierz SWR dla danego ustawienia przekaźników.
 * require_power = true  → czekaj na moc w zakresie strojenia (power_ok),
 * require_power = false → tylko sprawdź, czy jest sygnał (auto-szukanie
 *                         banków przy nadawaniu; SWR z surowych ADC jest
 *                         poprawny przy dowolnej mocy powyżej progu ADC).
 * Zwraca false, jeśli nie da się zmierzyć (brak RF albo odczyt niepoprawny). */

static bool measure_swr_for(uint8_t ls, uint8_t cp, uint8_t cfg,
		float *swr_out, bool require_power) {
	set_relays(ls, cp, cfg);
	delay(ATU_SETTLE_MS); /* ustalenie przekaźników (zmierzone max 8,08 ms) */

	float samples[5];
	for (int i = 0; i < 5; i++) {
		uint16_t fwd = 0, rev = 0;
		sample_fwd_ref(&fwd, &rev);
		if (require_power) {
			if (!power_ok())
				return false;
		} else if (abort_requested()) {
			/* Zniknęła nośna w trakcie pomiaru. */
			return false;
		}

		float rl_db_val = 0.0f;
		float swr_val = 99.9f;
		if (read_rl(fwd, rev, &rl_db_val, &swr_val) < 0)
			return false;
		samples[i] = swr_val;
		delay(10);
	}

	/* Sortowanie bąbelkowe 5 próbek + mediana (indeks 2).
	 * Mediana z 5 filtruje do 2 outlierów (mediana z 3 tylko 1). */
	for (int i = 0; i < 5; i++) {
		for (int j = i + 1; j < 5; j++) {
			if (samples[i] > samples[j]) {
				float t = samples[i];
				samples[i] = samples[j];
				samples[j] = t;
			}
		}
	}
	*swr_out = samples[2];
	return true;
}

/* Testuje wszystkie banki w binie, wybiera najlepszy i ZAWSZE go stosuje.
 * Zwraca true, gdy jakikolwiek bank istnieje.
 * SWR zwycięzcy w *swr_out (do decyzji o ostrzeżeniu "Strojenie!").
 * Zapamiętanie banku robi wywołujący — tylko po akceptacji SWR.
 * bank_search_t jest w ATU_500.h (prototypy Sloebera są przed typedefem). */
static bool try_stored_banks(int bin, atu_point_t *best_out, float *swr_out,
		bank_search_t *search_out, bool require_power) {
	if (bin < 0 || bin >= TOTAL_BINS)
		return false;

	if (search_out) {
		search_out->any = false;
		search_out->best_bank = -1;
		search_out->worst_bank = -1;
		search_out->empty_bank = -1;
	}

	float best_swr = 99.9f;
	float worst_swr = -1.0f;
	atu_point_t best_pt = { 0, 0, 0, 0 };
	int best_bank = -1;
	int worst_bank = -1;
	bool found = false;

	for (uint8_t bank = 0; bank < 3; bank++) {
		atu_point_t p;
		if (!eeprom_bin_read(bin, bank, &p)) {
			if (search_out && search_out->empty_bank < 0)
				search_out->empty_bank = (int8_t) bank;
			continue;
		}

		float swr_meas;
		if (!measure_swr_for(p.ls, p.cp, p.config, &swr_meas, require_power))
			continue;

#ifdef DEBUG
		Serial.print(F("bin "));
		Serial.print(bin);
		Serial.print(F(" bank "));
		Serial.print(bank);
		Serial.print(F(": Ls="));
		Serial.print(p.ls);
		Serial.print(F(" Cp="));
		Serial.print(p.cp);
		Serial.print(F(" cfg="));
		Serial.print(p.config);
		Serial.print(F(" -> SWR="));
		Serial.println(swr_meas, 2);
#endif

		if (swr_meas < best_swr) {
			best_swr = swr_meas;
			best_pt = p;
			best_bank = bank;
		}
		if (swr_meas > worst_swr) {
			worst_swr = swr_meas;
			worst_bank = bank;
		}
		found = true;
	}

	if (!found)
		return false;

	/* Zawsze zastosuj najlepszy bank — nawet jeśli SWR > 1,5. */
	SW = 0xFF;
	set_relays(best_pt.ls, best_pt.cp, best_pt.config);
	ind = best_pt.ls;
	cap = best_pt.cp;

	if (search_out) {
		search_out->any = true;
		search_out->best_bank = (int8_t) best_bank;
		search_out->worst_bank = (int8_t) worst_bank;
	}

#ifdef DEBUG
	Serial.print(F("Najlepszy bank "));
	Serial.print(best_bank);
	Serial.print(F(" dla binu "));
	Serial.print(bin);
	Serial.print(F(" (SWR="));
	Serial.print(best_swr, 2);
	Serial.println(
			best_swr <= ATU_BANK_ACCEPT_SWR ?
					F(", OK)") : F(", zly -> TUNE wymagane)"));
#endif

	if (best_out)
		*best_out = best_pt;
	if (swr_out)
		*swr_out = best_swr;
	return true;
}

/* Automatyczne szukanie banków (slotów anten) w binie podczas nadawania.
 * Przełącza przekaźniki na najlepszy zmierzony bank i zapamiętuje go,
 * jeśli SWR < AUTO_SWR_PROTECT_THRESHOLD. Zwraca true, gdy można zdjąć
 * ochronę PA (TUNE_REQUEST OFF). */
static bool auto_search_banks(int bin)
{
	atu_point_t stored;
	float applied_swr = 99.9f;
	bank_search_t bs;
	bool ok = try_stored_banks(bin, &stored, &applied_swr, &bs, false);
	set_searched(bin);
	applied_bin = bin;
	last_bank_search_ms = millis();

	if (ok && applied_swr < AUTO_SWR_PROTECT_THRESHOLD) {
		applied_bank = (int8_t) bs.best_bank;
		remember_bank(bin, (uint8_t) bs.best_bank);
#ifdef DEBUG
		Serial.print(F("Auto-search: bank "));
		Serial.print(bs.best_bank);
		Serial.print(F(" SWR="));
		Serial.println(applied_swr, 2);
#endif
		return true;
	}

	applied_bank = -1;
#ifdef DEBUG
	Serial.print(F("Auto-search: brak dobrego banku (SWR="));
	Serial.print(applied_swr, 2);
	Serial.println(F(")"));
#endif
	return false;
}

/* =========================================================================
 *  Setup / Loop
 * ========================================================================= */

void setup() {
	memset(last_bank_bits, 0xFF, sizeof(last_bank_bits));      /* wszystkie = 3 (nieznany) */
	memset(bin_searched_bits, 0, sizeof(bin_searched_bits));   /* wszystkie = 0 (niesprawdzone) */
	memset(last_band_freq_bin, 0xFF, sizeof(last_band_freq_bin)); /* wszystkie = -1 (brak) */

	/* Zapamietaj przyczyne resetu zanim zresetujemy rejestr. */
    uint8_t reset_cause = MCUSR;
    MCUSR = 0;   /* wyczysc dla przyszlych resetow */

	lcd.init();
	lcd.noCursor();
	lcd.backlight();
	lcd_backlight_last_activity_ms = millis();

#if defined(DEBUG) || defined(CZAS_STROJENIA)
	Serial.begin(115200);
	Serial.println(F("setup poczatek"));
#endif

	mcp_l.begin_I2C(0x21);
	mcp_l.writeGPIO(0x0);
	for (int i = 0; i < 8; i++)
		mcp_l.pinMode(i, OUTPUT);

	mcp_c.begin_I2C(0x20);
	mcp_c.writeGPIO(0x0);
	for (int i = 0; i < 8; i++)
		mcp_c.pinMode(i, OUTPUT);

	pinMode(SW_PIN, OUTPUT);
	digitalWrite(SW_PIN, LOW);

	pinMode(BAND0_PIN, INPUT_PULLUP);
	pinMode(BAND1_PIN, INPUT_PULLUP);
	pinMode(BAND2_PIN, INPUT_PULLUP);
	pinMode(BAND3_PIN, INPUT_PULLUP);
	/* TUNE_REQUEST do PA — aktywny wysoki; na start wyłączony. */
	pinMode(TUNE_REQUEST_PIN, OUTPUT);
	digitalWrite(TUNE_REQUEST_PIN, LOW);

	tune_b.attach(TUNE_BUTTON_PIN, INPUT_PULLUP);
	tune_b.interval(20);

	bypass_b.attach(BYPASS_BUTTON_PIN, INPUT_PULLUP);
	bypass_b.interval(20);

	mode_b.attach(MODE_BUTTON_PIN, INPUT_PULLUP);
	mode_b.interval(20);

	reset_b.attach(RESET_BUTTON_PIN, INPUT_PULLUP);
	reset_b.interval(20);

	hw_init();
/*
	lcd.setCursor(0, 0);
    if (reset_cause & (1 << PORF))   lcd.print(F("POR  "));       Power-On Reset
    else if (reset_cause & (1 << BORF))  lcd.print(F("BOR  "));   Brown-Out!
    else if (reset_cause & (1 << WDRF))  lcd.print(F("WDR  "));   Watchdog!
    else if (reset_cause & (1 << EXTRF)) lcd.print(F("EXT  "));   reset button
    else                                 lcd.print(F("?    "));
    delay(3000);    daj 3 s zeby odczytac
*/
    /* Licznik resetów w EEPROM (adres 1019 — wolne miejsce). */
    #define EEPROM_ADDR_BOOTCOUNT  1019
    uint16_t boot_count;
    EEPROM.get(EEPROM_ADDR_BOOTCOUNT, boot_count);
    if (boot_count == 0xFFFF || boot_count > 65000) boot_count = 0;
    boot_count++;
    EEPROM.put(EEPROM_ADDR_BOOTCOUNT, boot_count);

/*
     Pokaż na LCD przez 2 s.
    lcd.setCursor(0, 0);
    lcd.print(F("Boot#"));
    lcd.print(boot_count);
    lcd.print(F("        "));
    delay(1000);
    lcd.clear();
*/


    lcd.clear();
	lcd.setCursor(0, 0);
	lcd.print(F(FW_VERSION));	/* górna linia — wersja */
	lcd.setCursor(0, 1);
	lcd.print(F(FW_DATE));		/* dolna linia — data wersji */
	delay(1500);
	lcd.clear();

	/* Diody statusu SWR — aktywne w stanie niskim (anody do +5V).
	 * Na start obie zgaszone. */
	pinMode(GREEN_LED_PIN, OUTPUT);
	pinMode(RED_LED_PIN, OUTPUT);
	digitalWrite(GREEN_LED_PIN, HIGH);
	digitalWrite(RED_LED_PIN, HIGH);
	czas_22ms = millis();
	czas_250ms = millis();
}

/* Start bramy: Timer1 = licznik zdarzeń T1 (D5), Timer2 = 1,024 ms. */
static void freq_start(void)
{
	TCCR1A = 0;
	TCCR1B = 0;
	TCNT1  = 0;
	TIFR1  = (1 << TOV1);
	fc_mlt   = 0;
	fc_count = 0;
	fc_ticks = 0;
	fc_ready = false;

	/* Timer2: tryb normalny, preskaler 64 → przepełnienie co 1,024 ms.
	 * UWAGA: preskaler 64 to SAMO CS22 (bity 100). CS22|CS21 = 110 to
	 * preskaler 256 → przepełnienie co 4,096 ms, brama 40,96 ms i pomiar
	 * 4x za duży (objaw: 7,024 MHz → 28,087 MHz → bin 61).
	 * Wektor przepełnienia (TIMER2_OVF) — TIMER2_COMPA należał do
	 * usuniętej z projektu biblioteki FreqCounter (kolizja wektorów). */
	TCCR2A = 0;
	TCCR2B = (1 << CS22);
	TCNT2  = 0;
	GTCCR  = (1 << PSRASY);		/* zeruj preskaler Timer2 */
	TIFR2  = (1 << TOV2);		/* skasuj zaległą flagę przepełnienia */
	TIMSK2 |= (1 << TOIE2);

	/* Timer1: zegar zewnętrzny, zbocze narastające na T1 */
	TCCR1B = (1 << CS12) | (1 << CS11) | (1 << CS10);
}

static void freq_abort(void)
{
	TCCR1B &= (uint8_t) ~0x07;
	TIMSK2 &= (uint8_t) ~(1 << TOIE2);
	freq_measure_active = false;
}

/* Bufor 3 ostatnich pomiarów + mediana. Próbki muszą wypaść w tym samym
 * binie albo w dwóch sąsiednich (częstotliwość tuż przy granicy) — inaczej
 * pomiar jest niewiarygodny (np. brama zaczęła się w środku sylaby SSB
 * i zaniżyła wynik o kilka %, co dawało bin 27 zamiast 32).
 * Próg jest "binowy", a nie w Hz, bo biny mają różną szerokość
 * (15 kHz na 60 m, 56 kHz na 10 m). */
static bool freq_filter(uint32_t f, uint32_t *out)
{
	if (freq_sample_n < FREQ_SAMPLES) {
		freq_samples[freq_sample_n++] = f;
	} else {
		for (uint8_t i = 1; i < FREQ_SAMPLES; i++)
			freq_samples[i - 1] = freq_samples[i];
		freq_samples[FREQ_SAMPLES - 1] = f;
	}
	if (freq_sample_n < FREQ_SAMPLES)
		return false;

#if FREQ_SAMPLES != 3
#error "mediana liczy się jako suma - min - max tylko dla 3 próbek"
#endif
	int b0 = freq_to_bin(freq_samples[0]);
	int b1 = freq_to_bin(freq_samples[1]);
	int b2 = freq_to_bin(freq_samples[2]);
	if (!(b0 < 0 && b1 < 0 && b2 < 0)) {	/* wszystkie poza binami = OK */
		if (b0 < 0 || b1 < 0 || b2 < 0)
			return false;	/* mieszanka w binie / poza binami */
		int bin_min = b0, bin_max = b0;
		if (b1 < bin_min) bin_min = b1;
		if (b1 > bin_max) bin_max = b1;
		if (b2 < bin_min) bin_min = b2;
		if (b2 > bin_max) bin_max = b2;
		if ((bin_max - bin_min) > 1)
			return false;	/* próbki z różnych rejonów pasa */
	}

	uint32_t mn = freq_samples[0], mx = freq_samples[0], sum = 0;
	for (uint8_t i = 0; i < FREQ_SAMPLES; i++) {
		uint32_t v = freq_samples[i];
		sum += v;
		if (v < mn) mn = v;
		if (v > mx) mx = v;
	}
	*out = sum - mn - mx;	/* mediana z 3 próbek */
	return true;
}

/* Nieblokujący pomiar częstotliwości. Wywoływać cyklicznie (co 22 ms),
 * rf_now = czy NOŚNA jest obecna. Brama startuje tylko przy nośnej,
 * a wynik odrzucamy, gdy nośna zniknęła przed końcem bramy (SSB!).
 * Zwraca true, gdy jest nowa, przefiltrowana częstotliwość. */
static bool freq_update(bool rf_now)
{
	if (!freq_measure_active) {
		if (!rf_now)
			return false;	/* cisza — nie zaśmiecaj licznika */
		freq_start();
		freq_measure_active = true;
		freq_measure_start = millis();
		return false;
	}

	if (!fc_ready) {
		/* Safety timeout — brama powinna się skończyć po ~10 ms */
		if ((millis() - freq_measure_start) > 30UL) {
			freq_abort();
			current_freq_hz = 0;
#ifdef DEBUG
			Serial.println(F("FREQ: timeout bramy"));
#endif
		}
		return false;
	}

	uint32_t raw = (uint32_t) fc_mlt * 65536UL + fc_count;
	freq_measure_active = false;
	fc_ready = false;

	/* Nośna zniknęła w trakcie bramy albo licznik złapał śmieci:
	 * wynik do kosza, kolejna próbka przy następnym ticku. */
	bool gate_ok = (rf_now && raw >= 50);
	uint32_t f = 0;
	if (gate_ok) {
		/* f_rf_hz = raw × divider × (1e6/gate_us) × kalibracja */
		f = (uint32_t) ((float) raw * (float) FREQ_DIVIDER
				* (1000000.0f / (float) FREQ_GATE_US) * FREQ_CAL_FACTOR);
	}

#ifdef DEBUG
	/* Co 250 ms: surowy wynik bramy — pozwala odróżnić brak impulsów
	 * na T1 (raw=0) od odrzucenia przez filtr/bin (raw>0, f podane). */
	{
		static unsigned long freq_dbg_ms = 0;
		if ((millis() - freq_dbg_ms) >= 250UL) {
			freq_dbg_ms = millis();
			Serial.print(F("FREQ brama: raw="));
			Serial.print(raw);
			Serial.print(F(" rf="));
			Serial.print(rf_now ? 1 : 0);
			Serial.print(F(" n="));
			Serial.print(freq_sample_n);
			if (gate_ok) {
				Serial.print(F(" f="));
				Serial.print(f);
			}
			Serial.println();
		}
	}
#endif

	if (!gate_ok)
		return false;

	if (!freq_filter(f, &f))
		return false;

#ifdef DEBUG
	if (f != current_freq_hz) {
		Serial.print(F("FREQ: "));
		Serial.println(f);
	}
#endif
	current_freq_hz = f;
	return true;
}

void loop() {
	/* --- Band Data --- */

	{
		byte new_band = readBandDataPort();
		if (new_band != current_band) {
			current_band = new_band;
			band_config_loaded = false;
			freq_sample_n = 0;	/* inna częstotliwość — filtr od zera */
			current_freq_hz = 0;	/* nie pokazuj frequencji starego pasma */

			band_changed_since_tx = true;
			/* Nowe pasmo — reset cache, żeby pierwszy TX zrobił search. */
			memset(bin_searched_bits, 0, sizeof(bin_searched_bits));

			if (!bypass_flag) {
				/* Odtworzenie ustawień po zmianie pasma (Band Data):
				 * 1) ostatni bin zmierzony w TYM paśmie (RAM) — pamięta
				 *    częstotliwość, na której pracowaliśmy przed QSY,
				 * 2) ostatnio używany bin tego pasma (last_bin z EEPROM),
				 * 3) pierwszy zapisany bin częstotliwościowy tego pasma. */
				int bin = -1;
				bool from_freq = false;
				atu_point_t p;
				uint8_t bank = 0;
				bool have = false;

				/* 1) ostatni bin zmierzony W TYM paśmie (RAM) — trafia
				 * w częstotliwość, na której faktycznie pracowaliśmy */
				int b = (current_band < BAND_BINS_N) ?
						last_band_freq_bin[current_band] : -1;
				if (b >= 0 && load_bin_bank((uint8_t) b, &p, &bank)) {
					bin = b;
					from_freq = true;
					have = true;
				}
				/* 2) ostatnio używany bin tego pasma (EEPROM) */
				if (!have) {
					b = eeprom_get_last_bin(current_band);
					if (b >= 0 && bin_band(b) == (int) current_band
							&& load_bin_bank((uint8_t) b, &p, &bank)) {
						bin = b;
						have = true;
					}
				}
				/* 3) pierwszy zapisany bin częstotliwościowy tego pasma */
				if (!have) {
					b = band_first_stored_freq_bin(current_band);
					if (b >= 0 && load_bin_bank((uint8_t) b, &p, &bank)) {
						bin = b;
						have = true;
					}
				}

				if (have) {
					ind = p.ls;
					cap = p.cp;
					set_relays(p.ls, p.cp, p.config);
					/* Stan przekaźników jest znany → nie ma powodu
					 * tłumić pierwszej transmisji (ochrona PA). */
					band_config_loaded = true;
					applied_bin = bin;
					applied_bank = (int8_t) bank;
					/* Utrwal bin+bank pasma — po restarcie wrócimy do
					 * konfiguracji tej samej anteny. */
					remember_bank(bin, bank);
#ifdef DEBUG
					Serial.print(F("Band Data: pasmo "));
					Serial.print(current_band);
					Serial.print(F(" -> bin "));
					Serial.print(bin);
					Serial.print(F(" bank "));
					Serial.print(bank);
					Serial.print(F(" (Ls="));
					Serial.print(p.ls);
					Serial.print(F(" Cp="));
					Serial.print(p.cp);
					Serial.print(F(" cfg="));
					Serial.print(p.config);
					Serial.print(from_freq ? F(") [freq]") : F(")"));
					Serial.println();
#endif
				} else {
					applied_bin = -1; /* brak wpisu — stan nieznany */
					applied_bank = -1;
#ifdef DEBUG
					Serial.print(F("Band Data: pasmo "));
					Serial.print(current_band);
					Serial.println(F(" -> brak zapisanych binow"));
#endif
				}
			}
#ifdef DEBUG
			else {
				Serial.print(F("Band Data: pasmo "));
				Serial.print(current_band);
				Serial.println(F(" (BYPASS - nie laduje)"));
			}
#endif
		}
	}

	/* --- szybka pętla peak-power --- */
	pk_pwr_cnt = PK_PWR_LOOPS;
	forward_max = 0;
	while (pk_pwr_cnt > 0) {
		forward = analogRead(FWD_PIN);
		if (forward > forward_max)
			forward_max = forward;
		pk_pwr_cnt--;
	}

#ifdef DEBUG
	static unsigned long last_dbg = 0;
	if (millis() - last_dbg > 500) {
		last_dbg = millis();
		Serial.print(F("ADC: fwd_raw="));
		Serial.print(analogRead(FWD_PIN));
		Serial.print(F(" rev_raw="));
		Serial.println(analogRead(REF_PIN));
	}
#endif

	long czas = millis();

	if (czas - czas_22ms > CZAS_22MS) {
		t22ms_flag = true;
		czas_22ms = czas;

		uint16_t f = readADC_Filtered(FWD_PIN);
		uint16_t r = readADC_Filtered(REF_PIN);
		adc_fwd = f;
		adc_rev = r;
		int16_t rl_rc = read_rl(f, r, &rl_db, &swr);
		bool has_rf = (rl_rc == 0) && (swr < 99.0f);
		update_leds(swr, has_rf);

		/* --- Detekcja nośnej (RF) --- */
		float p_now = measure_power_w();
		bool rf_now = (p_now >= TX_DETECT_MIN_W);

		/* Pomiar częstotliwości — poza strojeniem, tylko przy nośnej. */
		if (!tune_flag) {
			if (freq_update(rf_now)) {
				freq_fresh = true;
				/* Zapamiętaj ostatni bin zmierzony w danym pasmie.
				 * Z histerezą — zgodnie z tym, co jest na przekaźnikach. */
				int fb = freq_to_bin_hyst(current_freq_hz, applied_bin);
				int bi = bin_band(fb);
				if (bi >= 0)
					last_band_freq_bin[bi] = (int8_t) fb;
			}
		}

		/* --- Detekcja start/stop nadawania --- */

		/* Start TX natychmiast przy pierwszym RF, koniec dopiero po
		 * TX_STOP_HOLD_MS ciszy — przerwy między sylabami SSB nie kończą
		 * sesji TX (nie resetują auto-check i nie klikają TUNE_REQUEST). */
		if (rf_now && !rf_present)
			rf_since_ms = millis();
		rf_present = rf_now;
		if (rf_now)
			tx_last_rf_ms = millis();

		bool tx_now = rf_now
				|| (tx_active
						&& (millis() - tx_last_rf_ms) < TX_STOP_HOLD_MS);

        if (tx_now && !tx_active) {
            auto_load_done    = false;
            freq_fresh        = false;
            need_tune_warning = false;
            tx_start_ms       = millis();
            /* Nowa sesja TX — filtr częstotliwości startuje od zera,
             * żeby nie mieszać próbek z poprzedniego nadawania.
             * current_freq_hz też zerujemy: LCD nie może pokazywać
             * częstotliwości z poprzedniego nadawania/pasma, dopóki
             * nie ma świeżego pomiaru (3 bramki ≈ 66 ms). */
            freq_sample_n     = 0;
            current_freq_hz   = 0;

            /* Tłumik 6 dB tylko wtedy, gdy stan przekaźników jest nieznany
             * (brak konfiguracji dla nowego pasma). Wersja 1.9 nie tłumiła
             * na starcie — dławienie każdego elementu CW odbierało 6 dB
             * mocy i spowalniało nadawanie. */
            if (band_changed_since_tx && !band_config_loaded) {
                tune_request(true);
#ifdef DEBUG
                Serial.println(F("TX start (TUNE_REQUEST ON, brak konfiguracji)"));
#endif
            } else {
#ifdef DEBUG
                Serial.println(F("TX start"));
#endif
            }
        }

        if (!tx_now && tx_active) {
            auto_load_done    = false;
            freq_fresh        = false;
            need_tune_warning = false;
            band_changed_since_tx = false;

            /* Koniec TX — zdejmij tłumik (jeśli nie trwa TUNE). */
            if (!tune_flag) tune_request(false);

#ifdef DEBUG
            Serial.println(F("TX stop"));
#endif
        }

		tx_active = tx_now;

        /* --- Sterowanie podświetleniem LCD ---
         * Podświetlenie włączone, gdy:
         *   - trwa strojenie (tune_flag),
         *   - trwa nadawanie (tx_active, > 0,5 W),
         *   - widoczny komunikat "Strojenie!" (need_tune_warning),
         *   - nie minęło LCD_BACKLIGHT_TIMEOUT_MS od ostatniej aktywności. */
        {
            bool activity = tune_flag || tx_active || need_tune_warning;
            if (activity) {
                lcd_backlight_last_activity_ms = millis();
            }

            bool want_on = activity
                || ((millis() - lcd_backlight_last_activity_ms)
                    < LCD_BACKLIGHT_TIMEOUT_MS);

            if (want_on != lcd_backlight_on) {
                lcd_backlight_on = want_on;
                if (want_on) lcd.backlight();
                else         lcd.noBacklight();
            }
        }

		/* --- Auto-detekcja anteny po TX start ---
		 * Po AUTO_SWR_CHECK_DELAY_MS od startu TX:
		 *   1) znamy freq i bin różni się od ustawionego → wczytaj
		 *      konfigurację z banku zapamiętanego dla tej anteny
		 *      (~30 ms — jak auto_load_bin w wersji 1.9),
		 *   2) oceń SWR:
		 *        < 1.5  → nic nie rób (szybka ścieżka),
		 *        >= 3.0 → natychmiast tłumik + "Strojenie!", a po
		 *                 AUTO_SEARCH_MIN_TX_MS ciągłej nośnej próba
		 *                 pozostałych banków (zmiana anteny),
		 *        1.5–3.0 → szukaj banku tylko na długiej nośnej
		 *        (AUTO_SEARCH_MIN_TX_MS), żeby nie blokować kluczowania CW.
		 * Pomiar przy fwd < 50 (SWR nieoznaczony) ignorujemy — nie zmieniamy
		 * wtedy żadnych flag, tylko czekamy na kolejny tick. */
		if (tx_active && !auto_load_done
				&& !tune_flag && !bypass_flag
				&& (millis() - tx_start_ms) >= AUTO_SWR_CHECK_DELAY_MS) {

			bool have_freq = (freq_fresh && current_freq_hz > 0);
			/* Histereza: przy granicy binu (np. 7.145 MHz na 40 m)
			 * pomiar skacze o 800 Hz i bez tego przełączał bin 32/33. */
			int  bin       = have_freq ?
					freq_to_bin_hyst(current_freq_hz, applied_bin) : -1;
			bool relays_changed = false;
			/* Bieżące przekaźniki dają już dobry SWR? Wtedy NIE wolno
			 * podmieniać ich na wpis z EEPROM — auto-load ma tylko
			 * leczyć zły stan. Po QSY o jeden bin (np. 3.510 -> 3.525)
			 * poprzednia konfiguracja często nadal pasuje; ładowanie
			 * wtedy zapisanego banku nowego binu psuło dopasowanie
			 * (2026-11-16: SWR 1,09 -> 43 po jednym nadawaniu). */
			bool swr_good_now = (adc_fwd >= 50)
					&& (swr < AUTO_SWR_SEARCH_THRESHOLD);

			/* 1) Wczytanie konfiguracji dla zmierzonego binu.
			 * Bank wybiera load_bin_bank(): ostatnio zaakceptowany dla
			 * tego binu/pasma, nie zawsze bank 0 (inna antena).
			 * Gdy konfiguracja już jest ustawiona, nic nie klikamy. */
			if (have_freq && bin >= 0 && bin != applied_bin && !swr_good_now) {
				atu_point_t p;
				uint8_t bank = 0;
				if (load_bin_bank((uint8_t) bin, &p, &bank)) {
					if (p.ls != ind || p.cp != cap || p.config != SW) {
						tune_request(true);
						set_relays(p.ls, p.cp, p.config);
						delay(ATU_SETTLE_MS); /* czas ustalenia przekaźników */
						tune_request(false);
						ind = p.ls;
						cap = p.cp;
						relays_changed = true;
					}
					applied_bin = bin;
					applied_bank = (int8_t) bank;
					remember_bank(bin, bank);
#ifdef DEBUG
					Serial.print(F("Auto-load: bin="));
					Serial.print(bin);
					Serial.print(F(" bank="));
					Serial.print(bank);
					Serial.print(F(" -> Ls="));
					Serial.print(p.ls);
					Serial.print(F(" Cp="));
					Serial.println(p.cp);
#endif
				}
			}
			/* 1b) Dobry SWR, a na przekaźnikach konfiguracja wczytana
			 * dla innego binu — to jest poprawny punkt dla TEGO binu.
			 * Adoptujemy go bez klikania przekaźnikami i bez wpisu
			 * w EEPROM (bank pozostaje nieznany: "-" na LCD), zamiast
			 * ładować gorszy zapisany bank. */
			else if (have_freq && bin >= 0 && bin != applied_bin) {
				applied_bin  = bin;
				applied_bank = -1;
				set_searched(bin);
			}

			if (relays_changed) {
				/* Pomiar z tego ticka dotyczy jeszcze starych przekaźników. */
			} else if (adc_fwd < 50) {
				/* Za mało sygnału — SWR nieoznaczony, czekamy. */
			} else if (swr < AUTO_SWR_SEARCH_THRESHOLD) {
				/* Dobry SWR — ochrona PA zdjęta natychmiast. Sprawdzenie
				 * kończymy jednak dopiero, gdy znamy bin: bez pomiaru
				 * freq (pierwsze ~70 ms TX) nie da się przypisać stanu
				 * do właściwego binu i applied_bin zostawał stary. */
				tune_request(false);
				need_tune_warning = false;
				if (have_freq && bin >= 0) {
#ifdef DEBUG
					Serial.print(F("Auto-check: swr="));
					Serial.print(swr, 2);
					Serial.print(F(" < 1.5, t="));
					Serial.print(millis() - tx_start_ms);
					Serial.println(F(" ms, TUNE_REQUEST OFF"));
#endif
					set_searched(bin);
					auto_load_done = true;
				}
			} else if (swr >= AUTO_SWR_PROTECT_THRESHOLD) {
				/* >= 3.0 — ochrona PA natychmiast. */
				tune_request(true);
				need_tune_warning = true;

				/* Zmiana anteny objawia się skokiem SWR. Jeśli nośna
				 * trwa dość długo i nie próbowaliśmy tego niedawno,
				 * sprawdź pozostałe banki (sloty anten) w tym binie.
				 * auto_load_done dopiero po próbie — gdy brak pomiaru
				 * freq, czekamy na kolejny tick. */
				if (bin >= 0 && rf_now
						&& (millis() - rf_since_ms) >= AUTO_SEARCH_MIN_TX_MS
						&& (last_bank_search_ms == 0
								|| (millis() - last_bank_search_ms)
										>= AUTO_BANK_SEARCH_COOLDOWN_MS)) {
#ifdef DEBUG
					Serial.print(F("Auto-check: swr="));
					Serial.print(swr, 2);
					Serial.print(F(" >= 3.0, t="));
					Serial.print(millis() - tx_start_ms);
					Serial.print(F(" ms, szukam innej anteny (bin="));
					Serial.print(bin);
					Serial.println(F(")"));
#endif
					if (auto_search_banks(bin)) {
						tune_request(false);
						need_tune_warning = false;
					}
					auto_load_done = true;
				}
			} else if (!have_freq) {
				/* 1.5–3.0, ale brak pomiaru freq — nie znamy binu, czekamy. */
			} else if (bin < 0) {
				/* Poza binami (np. 6 MHz): 1.5–3.0 akceptujemy bez ochrony. */
#ifdef DEBUG
				Serial.print(F("Auto-check: freq="));
				Serial.print(current_freq_hz);
				Serial.println(F(" poza binami, SWR OK"));
#endif
				tune_request(false);
				need_tune_warning = false;
				auto_load_done = true;
			} else if (get_searched(bin)) {
				/* Już szukaliśmy ten bin — nie powtarzamy. */
#ifdef DEBUG
				Serial.print(F("Auto-check: freq="));
				Serial.print(current_freq_hz);
				Serial.print(F(" bin="));
				Serial.print(bin);
				Serial.print(F(" swr="));
				Serial.print(swr, 2);
				Serial.print(F(" t="));
				Serial.print(millis() - tx_start_ms);
				Serial.println(F(" ms, juz szukane, TUNE_REQUEST OFF"));
#endif
				tune_request(false);
				need_tune_warning = false;
				auto_load_done = true;
			} else if (rf_now
					&& (millis() - rf_since_ms) >= AUTO_SEARCH_MIN_TX_MS) {
				/* Pierwszy raz w tym binie i nośna trwa dość długo. */
#ifdef DEBUG
				Serial.print(F("Auto-check: freq="));
				Serial.print(current_freq_hz);
				Serial.print(F(" bin="));
				Serial.print(bin);
				Serial.print(F(" swr="));
				Serial.print(swr, 2);
				Serial.print(F(" t="));
				Serial.print(millis() - tx_start_ms);
				Serial.println(F(" ms, szukam banku"));
#endif
				tune_request(true);
				if (auto_search_banks(bin)) {
					tune_request(false);
					need_tune_warning = false;
				} else {
					tune_request(true);
					need_tune_warning = true;
				}
				auto_load_done = true;
			} else {
				/* Krótka nośna (kluczowanie CW) — nie blokujemy klawisza
				 * szukaniem banku; spróbujemy przy dłuższej nośnej. */
			}
		}



	}

	/* --- TUNE_REQUEST a BYPASS: nigdy nie aktywny w BYPASS --- */
	if (bypass_flag) {
		tune_request(false);
	}



if (czas - czas_250ms > CZAS_250MS) {
	t250ms_flag = true;
	czas_250ms = czas;
}

if (t22ms_flag) {

    if (tune_flag) {
        /* Stan sprzed strojenia — przywracany, gdy strojenie zostanie
         * przerwane (ATU_ABORTED). Bez tego ind/cap zostają 0/0,
         * a update_rel() wystawia wszystkie L i C otwarte (SWR po
         * aborcie skakał powyżej 10). */
        const uint8_t pre_ls  = ind;
        const uint8_t pre_cp  = cap;
        const uint8_t pre_cfg = SW;
        int  freq_bin  = freq_to_bin(current_freq_hz);
        int  band_bin  = band_to_bin(current_band);
        int  used_bin  = -1;
        int  used_bank = -1;

        atu_point_t stored;
        /* Start "na ciepło" (P3a): najlepszy zapisany bank tego binu.
         * Pełne strojenie zacznie od niego zamiast od 0,0 — oszczędza
         * cały skan zgrubny, jeśli config się zgadza (patrz atu_tune).
         * Przy wymuszonym strojeniu (force_tune_flag) banków nie ma,
         * więc zostaje zimny start. */
        atu_point_t warm_pt;
        bool have_warm = false;
        bool from_bank = false;
        bank_search_t fs, bs;
        memset(&fs, 0, sizeof(fs));
        memset(&bs, 0, sizeof(bs));
        fs.best_bank = fs.worst_bank = fs.empty_bank = -1;
        bs.best_bank = bs.worst_bank = bs.empty_bank = -1;

        /* TUNE_REQUEST aktywny przez cały czas strojenia. */
        tune_request(true);

#if defined(DEBUG) || defined(CZAS_STROJENIA)
        /* Pomiar czasu całego strojenia: od naciśnięcia TUNE (start tej
         * gałęzi) do ustawienia przekaźników. Domyślnie szybka ścieżka
         * banku z EEPROM, pełne strojenie nadpisuje status niżej. */
        unsigned long tune_start_ms = millis();
        uint32_t tune_pomiary = 0;   /* licznik pomiarów pełnego strojenia */
        uint16_t tune_rl = 0;        /* metryka RL zwycięzcy (rl_db*100) */
        const __FlashStringHelper *tune_status = F("bank z EEPROM");
#endif

        /* 1) bin częstotliwościowy */
        if (!force_tune_flag && freq_bin >= 0) {
            float stored_swr = 99.9f;
            if (try_stored_banks(freq_bin, &stored, &stored_swr, &fs, true)) {
                /* Kandydat do warm startu — zapisać, zanim band bin
                 * nadpisze `stored` swoim najlepszym bankiem. */
                warm_pt   = stored;
                have_warm = true;
                if (stored_swr <= ATU_BANK_ACCEPT_SWR) {
                    from_bank = true;
                    used_bin  = freq_bin;
                    used_bank = fs.best_bank;
                }
            }
        }
        /* 2) fallback: band bin */
        if (!from_bank && !force_tune_flag && band_bin >= 0) {
            float stored_swr = 99.9f;
            if (try_stored_banks(band_bin, &stored, &stored_swr, &bs, true)) {
                warm_pt   = stored;
                have_warm = true;
                if (stored_swr <= ATU_BANK_ACCEPT_SWR) {
                    from_bank = true;
                    used_bin  = band_bin;
                    used_bank = bs.best_bank;
                }
            }
        }

        if (from_bank) {
            if (used_bank < 0)
                used_bank = 0;
#ifdef DEBUG
            Serial.print(F("Zastosowano bank "));
            Serial.print(used_bank);
            Serial.print(F(" z binu "));
            Serial.print(used_bin);
            Serial.print(F(": Ls="));  Serial.print(stored.ls);
            Serial.print(F(" Cp="));   Serial.print(stored.cp);
            Serial.print(F(" cfg="));  Serial.println(stored.config);
#endif
            /* Bank znaleziony z SWR ≤ ATU_BANK_ACCEPT_SWR (1.5) — zaufany. */
            if (used_bin >= 0 && used_bin < TOTAL_BINS) {
                set_searched(used_bin);
                remember_bank(used_bin, (uint8_t) used_bank);
            }
            applied_bin  = used_bin;
            applied_bank = (int8_t) used_bank;
            tune_flag = false;
        } else {
            /* Pełne strojenie.
             * Slot zapisu: pusty → najgorszy zmierzony → 0.
             * Nie przesuwamy banków (koniec FIFO) — inaczej strojenie
             * jednej anteny kasowałoby konfigurację innej. */
            int save_bin = (freq_bin >= 0) ? freq_bin : band_bin;
            int slot = -1;
            if (save_bin >= 0) {
                if (save_bin == freq_bin && fs.any)
                    slot = (fs.empty_bank >= 0) ? fs.empty_bank : fs.worst_bank;
                else if (save_bin == band_bin && bs.any)
                    slot = (bs.empty_bank >= 0) ? bs.empty_bank : bs.worst_bank;
                if (slot < 0)
                    slot = find_empty_bank(save_bin);
                /* Wszystkie sloty zajęte: nadpisz slot bieżącej anteny
                 * (jeśli znamy), a nie zawsze bank 0. */
                if (slot < 0 && applied_bin == save_bin && applied_bank >= 0)
                    slot = applied_bank;
                if (slot < 0)
                    slot = 0;
            }

            ind = 0;
            cap = 0;
            set_relays(0, 0, CONFIG_LSCP);

            atu_result_t tres = atu_tune(&atu_band_params,
                                         have_warm ? &warm_pt : NULL,
                                         force_tune_flag, &hw);

#if defined(DEBUG) || defined(CZAS_STROJENIA)
            /* Liczba pomiarów = koszt pełnego strojenia; rl w tej samej
             * skali co próg ATU_RL_DONE (1400 = SWR 1,5). */
            tune_pomiary = tres.measurements;
            tune_rl      = tres.best.rl;

            /* Przebieg etapów — który etap ile kosztował (atu_stage_get()
             * zwraca NULL po ostatnim). */
            for (uint8_t i = 0; i < atu_stage_count(); i++) {
                const atu_stage_t *st = atu_stage_get(i);
                if (!st)
                    break;
                Serial.print(F("TUNE etap "));
                Serial.print(i + 1);
                Serial.print(F(": "));
                Serial.print(st->cfg == CONFIG_LSCP ? F("LsCp") : F("CpLs"));
                switch (st->mode) {
                case ATU_STAGE_WARM:
                    Serial.print(F(" cieply"));
                    break;
                case ATU_STAGE_HIT:
                    Serial.print(F(" trafiony"));
                    break;
                case ATU_STAGE_2D:
                    Serial.print(F(" 2D"));
                    break;
                default:
                    Serial.print(F(" ory"));
                    break;
                }
                Serial.print(F(" rl="));
                Serial.print(st->rl);
                Serial.print(F(", "));
                Serial.print(st->pomiary);
                Serial.println(F(" pom."));
            }
#endif

#if defined(DEBUG) || defined(CZAS_STROJENIA)
            /* Status do wspólnej linii "TUNE czas" na końcu strojenia. */
            if (tres.status == ATU_OK)
                tune_status = F("pelne, OK");
            else if (tres.status == ATU_NO_MATCH)
                tune_status = F("pelne, NO_MATCH");
            else if (tres.status == ATU_ABORTED)
                tune_status = F("pelne, ABORTED");
            else
                tune_status = F("pelne, POWER_TOO_HIGH");
#endif

			if (tres.status == ATU_OK) {
				ind = tres.best.ls;
				cap = tres.best.cp;

				if (save_bin >= 0) {
					eeprom_bin_write((uint8_t) save_bin, (uint8_t) slot,
							&tres.best);
					/* Utrwal bin+bank — po powrocie na pasmo ATU
					 * wczyta ten sam slot (ta sama antena). */
					remember_bank(save_bin, (uint8_t) slot);
					set_searched(save_bin); /* TUNE zrobił search */
				}
				applied_bin  = save_bin;
				applied_bank = (save_bin >= 0) ? (int8_t) slot : -1;
#ifdef DEBUG
				Serial.print(F("TUNE zapis: bin="));
				Serial.print(save_bin);
				Serial.print(F(" bank="));
				Serial.println(slot);
#endif
			} else {
				/* Strojenie przerwane (TUNE) lub nieudane — przekaźniki
				 * stoją w środku skanu. Przywracamy dopasowanie sprzed
				 * naciśnięcia TUNE; applied_bin/applied_bank nadal
				 * opisują ten przywrócony stan, więc następne
				 * nadawanie nie wczyta innego banku. */
				ind = pre_ls;
				cap = pre_cp;
				SW = 0xFF;	/* wymuś faktyczne ustawienie pinu */
				set_relays(pre_ls, pre_cp,
						(pre_cfg <= 1) ? pre_cfg : CONFIG_LSCP);
#ifdef DEBUG
				Serial.print(F("TUNE przerwane: przywrocono Ls="));
				Serial.print(pre_ls);
				Serial.print(F(" Cp="));
				Serial.println(pre_cp);
#endif
			}


            tune_flag = false;
            auto_load_done    = true;
            need_tune_warning = false;
        }

#if defined(DEBUG) || defined(CZAS_STROJENIA)
        /* Czas całego strojenia (od 1.5 historia wspomina "czas strojenia
         * w sekundach w logu"): sekundy z jednym miejscem po przecinku
         * plus dokładne ms i droga (bank z EEPROM / pełne + status). */
        unsigned long tune_ms = millis() - tune_start_ms;
        Serial.print(F("TUNE czas: "));
        Serial.print(tune_ms / 1000);
        Serial.print('.');
        Serial.print((tune_ms % 1000) / 100);
        Serial.print(F(" s ("));
        Serial.print(tune_ms);
        Serial.print(F(" ms)"));
        /* Pomiary i rl tylko po pełnym strojeniu — dla banku z EEPROM
         * tune_pomiary zostaje 0 (pomiar banków nie liczy się tutaj). */
        if (tune_pomiary > 0) {
            Serial.print(F(", "));
            Serial.print(tune_pomiary);
            Serial.print(F(" pomiarow, rl="));
            Serial.print(tune_rl);
        }
        Serial.print(F(", "));
        Serial.println(tune_status);
#endif

        tune_request(false);
        force_tune_flag = false;
    } else if (!bypass_flag) {
        update_rel();
    }

	/* --- BYPASS: przełączanie stanu (tylko poza strojeniem) --- */
	bypass_b.update();
	if (bypass_b.fell() && !tune_flag) {
		bypass_flag = !bypass_flag;
		if (bypass_flag) {
			/* Zapamiętaj stan, potem wyłącz przekaźniki.
			 * ind=cap=0 dla poprawnego wyświetlania na LCD
			 * (fizyczne przekaźniki są OFF). */
			bypass_saved_band = current_band;
			bypass_saved_ind = ind;
			bypass_saved_cap = cap;
			bypass_saved_sw = SW;
			set_relays_bypass();
			ind = 0;
			cap = 0;
			applied_bin = -1; /* przekaźniki OFF — żaden bank nie jest ustawiony */
			applied_bank = -1;
		} else {
			/* Wyjście z BYPASS.
			 * - jeśli pasmo się nie zmieniło: przywróć zapamiętany stan
			 * - jeśli pasmo się zmieniło: załaduj konfigurację dla
			 *   NOWEGO pasma (stary zapis dotyczył innego pasma) */
			if (current_band == bypass_saved_band) {
				ind = bypass_saved_ind;
				cap = bypass_saved_cap;
				SW = 0xFF;
				set_relays(ind, cap, bypass_saved_sw);
				band_config_loaded = true; /* stan przekaźników odtworzony */
				applied_bin = -1; /* nie wiemy, z którego binu — sprawdź przy TX */
				applied_bank = -1;
			} else {
				int band_bin = band_to_bin(current_band);
				atu_point_t p;
				uint8_t bank = 0;
				if (band_bin >= 0
						&& load_bin_bank((uint8_t) band_bin, &p, &bank)) {
					ind = p.ls;
					cap = p.cp;
					SW = 0xFF;
					set_relays(ind, cap, p.config);
					band_config_loaded = true;
					applied_bin = band_bin;
					applied_bank = (int8_t) bank;
					remember_bank(band_bin, bank);

#ifdef DEBUG
					Serial.print(F("BYPASS off po zmianie pasma: bank "));
					Serial.println(bank);
#endif
				} else {
					/* Brak wpisu — pozostaw wyłączone */
					ind = 0;
					cap = 0;
					SW = 0xFF;
					set_relays(0, 0, CONFIG_LSCP); // było: set_relays(0, 0, 0);
					band_config_loaded = false;
					applied_bin = -1;
					applied_bank = -1;
				}
			}
		}
	}

	/* --- Przełączanie trybu wyświetlania (tylko poza strojeniem) --- */
	mode_b.update();
	if (mode_b.fell() && !tune_flag) {
		display_mode = (display_mode == 0) ? 1 : 0;
#ifdef DEBUG
		Serial.print(F("Display mode: "));
		Serial.println(display_mode);
#endif
	}

	/* --- RESET ustawień (tylko poza TUNE i BYPASS) ---
	 * Gdy na przekaźnikach jest cokolwiek włączone, naciśnięcie zeruje
	 * ustawienia: wszystkie cewki i kondensatory OFF (Ls=0 Cp=0).
	 * Gdy Ls=Cp=0, kolejne naciśnięcia przełączają config
	 * LsCp <-> CpLs. Config widać w trybie 0: indukcyjność w górnej
	 * linii LCD = LsCp, pojemność w górnej linii = CpLs. */
	reset_b.update();
	if (reset_b.fell() && !tune_flag && !bypass_flag) {
		uint8_t cfg = SW;
		if (ind != 0 || cap != 0) {
			ind = 0;
			cap = 0;
		} else {
			cfg = (SW == CONFIG_LSCP) ? CONFIG_CPLS : CONFIG_LSCP;
		}
		set_relays(ind, cap, cfg);
		/* To nie jest wpis z EEPROM — AUTO ma ocenić stan od nowa. */
		applied_bin = -1;
		applied_bank = -1;
#ifdef DEBUG
		Serial.print(F("RESET: Ls="));
		Serial.print((int) ind);
		Serial.print(F(" Cp="));
		Serial.print((int) cap);
		Serial.print(F(" cfg="));
		Serial.println((int) SW);
#endif
	}

	/* --- TUNE: start tylko gdy nie stroimy i nie jesteśmy w BYPASS --- */
	tune_b.update();

	/* ---- Detekcja krótkiego / długiego wciśnięcia TUNE ----
	 * Krótkie (< 1 s) → normalne (banki + ewentualne strojenie).
	 * Długie (>= 1 s) → wymuś pełne strojenie (pomiń banki).
	 * Start dopiero przy zwolnieniu (dla krótkiego) lub po
	 * przekroczeniu progu 1 s (dla długiego). */
	if (tune_b.fell()) {
		tune_press_start_ms = millis();
		tune_long_press_fired = false;
	}

	if (tune_b.read() == LOW) {
		if (tune_press_start_ms != 0 && !tune_long_press_fired) {
			unsigned long held = millis() - tune_press_start_ms;
			if (held >= TUNE_LONGPRESS_MS) {
				tune_long_press_fired = true;
				if (!tune_flag && !bypass_flag) {
					force_tune_flag = true;
					tune_flag = true;
					tune_abort_flag = false; /* <-- dodane */
				}
			}
		}
	} else {
		if (tune_press_start_ms != 0 && !tune_long_press_fired) {
			unsigned long held = millis() - tune_press_start_ms;
			if (held > 0 && held < TUNE_LONGPRESS_MS && !tune_flag
					&& !bypass_flag) {
				tune_flag = true;
				tune_abort_flag = false; /* <-- dodane */
			}
		}
		tune_press_start_ms = 0;
		tune_long_press_fired = false;
	}

	t22ms_flag = false;

}
if (t250ms_flag) {
	show_pwr();
	t250ms_flag = false;
}
}

/* =========================================================================
 *  UI
 * ========================================================================= */

void set_sw(byte SW_in) {
if (SW_in == SW)
	return;
#ifdef DEBUG
Serial.print(F("SW: "));
Serial.println(SW_in);
#endif
digitalWrite(SW_PIN, SW_in);
SW = SW_in;
}
/* Wszystkie przekaźniki wyłączone — sygnał idzie prosto z wejścia na
 * wyjście, bez elementów L ani C. Używane do pomiaru rzeczywistego
 * obciążenia anteny (bez ATU). */
void set_relays_bypass(void) {
mcp_l.writeGPIO(0x00);
mcp_c.writeGPIO(0x00);
SW = 0xFF; /* wymuś, że set_sw() faktycznie przełączy pin */
set_sw(0);
#ifdef DEBUG
Serial.println(F("BYPASS: wszystkie przekaźniki OFF"));
#endif
}

void update_rel(void) {
set_relays(ind, cap, SW);
}

/* Sumuj pojemność z aktualnie załączonych bitów (Cap1..Cap8). */
static uint16_t compute_cp_pf(uint8_t bits) {
uint16_t total = 0;
for (uint8_t i = 0; i < 8; i++) {
	if (bits & (1u << i))
		total += pgm_read_word(&CAP_PF[i]);
}
return total;
}

/* Sumuj indukcyjność z aktualnie załączonych bitów (Ind1..Ind8). */
static uint16_t compute_ls_nh(uint8_t bits) {
uint16_t total = 0;
for (uint8_t i = 0; i < 8; i++) {
	if (bits & (1u << i))
		total += pgm_read_word(&IND_NH[i]);
}
return total;
}

/* Wypisz pojemność jako 6-znakowe pole: "3570pF", " 240pF", "  10pF". */
static void print_cp_pf(uint16_t pf) {
char buf[8];
uint8_t n = 0;
if (pf >= 1000) {
	buf[n++] = '0' + (pf / 1000) % 10;
	buf[n++] = '0' + (pf / 100) % 10;
	buf[n++] = '0' + (pf / 10) % 10;
	buf[n++] = '0' + pf % 10;
} else if (pf >= 100) {
	buf[n++] = ' ';
	buf[n++] = '0' + (pf / 100) % 10;
	buf[n++] = '0' + (pf / 10) % 10;
	buf[n++] = '0' + pf % 10;
} else if (pf >= 10) {
	buf[n++] = ' ';
	buf[n++] = ' ';
	buf[n++] = '0' + (pf / 10) % 10;
	buf[n++] = '0' + pf % 10;
} else {
	buf[n++] = ' ';
	buf[n++] = ' ';
	buf[n++] = ' ';
	buf[n++] = '0' + pf;
}
buf[n++] = 'p';
buf[n++] = 'F';
buf[n] = '\0';
lcd.print(buf);
}

/* Wypisz indukcyjność jako 6-znakowe pole w kolumnach 10..15:
 *   "8.42uH" (do 9,99 uH — dwie cyfry po kropce)
 *   "17.2uH" (od 10 uH — pełna obsada cewek daje do 17,22 uH,
 *             więc tylko jedna cyfra po kropce, żeby zmieścić "uH") */
static void print_ls_uh(uint16_t nh) {
uint16_t whole = nh / 1000;
char buf[8];
uint8_t n = 0;
if (whole >= 10) {
	buf[n++] = '0' + (whole / 10);
	buf[n++] = '0' + (whole % 10);
	buf[n++] = '.';
	buf[n++] = '0' + ((nh % 1000) / 100);
} else {
	buf[n++] = '0' + (whole % 10);
	buf[n++] = '.';
	uint16_t frac = (nh % 1000) / 10; /* dwie cyfry po przecinku */
	buf[n++] = '0' + (frac / 10);
	buf[n++] = '0' + (frac % 10);
}
buf[n++] = 'u';
buf[n++] = 'H';
buf[n] = '\0';
lcd.print(buf);
}

/* Sterowanie TUNE_REQUEST (tłumik 6 dB w PA). */
static inline void tune_request(bool active) {
digitalWrite(TUNE_REQUEST_PIN, active ? HIGH : LOW);
}

/* Zmierz moc wyjściową z aktualnych adc_fwd. */
static float measure_power_w(void) {
float v_fwd = adc_to_v_rf(adc_fwd);
float v_line = v_fwd * K_DIVIDER * K_MULT;
return (v_line * v_line) / 100.0f;
}

/* Załaduj ustawienia z banku 0 danego binu.
 * Jeśli różnią się od aktualnych — przełącz z TUNE_REQUEST (tłumik).
 * Jeśli takie same — nic nie rób.
 * Zwraca true, gdy bank 0 istnieje (załadowano lub już było OK),
 *        false, gdy bin pusty. */

/* Aktualizacja diod statusu SWR.
 *   swr_val   — aktualny SWR (99.9 gdy brak sygnału)
 *   has_rf    — czy jest wystarczający sygnał do wiarygodnego pomiaru
 * Diody aktywne w stanie niskim (anody do +5V). */
static void update_leds(float swr_val, bool has_rf) {
if (!has_rf) {
	digitalWrite(GREEN_LED_PIN, HIGH); /* OFF */
	digitalWrite(RED_LED_PIN, HIGH); /* OFF */
	return;
}
if (swr_val < 1.5f) {
	digitalWrite(GREEN_LED_PIN, LOW); /* ON  */
	digitalWrite(RED_LED_PIN, HIGH); /* OFF */
} else if (swr_val <= 3.0f) {
	digitalWrite(GREEN_LED_PIN, LOW); /* ON  */
	digitalWrite(RED_LED_PIN, LOW); /* ON  */
} else {
	digitalWrite(GREEN_LED_PIN, HIGH); /* OFF */
	digitalWrite(RED_LED_PIN, LOW); /* ON  */
}
}

/* Wypisz częstotliwość jako MHz z 3 miejscami po przecinku — 6 znaków,
 * dopasowane do kolumn 10..15 LCD.
 *   " 3.710"  (1 cyfra MHz)
 *   "14.010"  (2 cyfry MHz)
 *   "  --- "  (brak pomiaru)
 */
static void print_freq_mhz(uint32_t hz) {
char buf[7];

if (hz == 0) {
	lcd.print(F("  --- "));
	return;
}

uint32_t khz = (hz + 500) / 1000; /* zaokrąglenie do kHz */
uint32_t whole = khz / 1000;
uint32_t frac = khz % 1000;

if (whole >= 10) {
	/* 2 cyfry MHz: "14.150" */
	buf[0] = '0' + (whole / 10) % 10;
	buf[1] = '0' + whole % 10;
} else {
	/* 1 cyfra MHz: " 3.710" */
	buf[0] = ' ';
	buf[1] = '0' + whole;
}
buf[2] = '.';
buf[3] = '0' + (frac / 100) % 10;
buf[4] = '0' + (frac / 10) % 10;
buf[5] = '0' + frac % 10;
buf[6] = '\0';

lcd.print(buf); /* 6 znaków — mieści się w kolumnach 10..15 */
}

/* Wypisz moc jako pole ZAWSZE 4-znakowe: "0.00", "12.3", " 100".
 * Stała szerokość jest konieczna, bo linia ma 16 znaków:
 * 4 ("PWR=") + 4 (moc) + 1 ("W") + 1 (znacznik bypassu) + 6 (Ls/Cp
 * albo freq). Przy 4-znakowej mocy i dodatkowej spacji po "W" linia
 * miała 17 znaków — ostatnia litera pola (F w "pF", H w "uH") wypadała
 * poza ekran, a przy mocy >= 100 W (3 znaki) całe pole przesuwało się
 * o jedną kolumnę. Drukujemy z liczby całkowitej (dziesiątki W), żeby
 * zaokrąglenie w Print::print(float) nie dało 5 znaków, np. "10.00". */
static void print_power_w(float p_w) {
	uint16_t d = (uint16_t) (p_w * 10.0f + 0.5f);	/* dziesiąte części W */
	if (d >= 1000) {				/* 100 W i więcej — bez kropki */
		if (d < 10000)
			lcd.print(' ');			/* 3 cyfry dopełnione do 4 */
		lcd.print((int) (d / 10));
	} else if (d >= 100) {			/* 10.0 .. 99.9 W */
		lcd.print((int) (d / 10));
		lcd.print('.');
		lcd.print((char) ('0' + d % 10));
	} else {						/* < 10 W — dwie cyfry po kropce */
		uint16_t c = (uint16_t) (p_w * 100.0f + 0.5f);
		lcd.print((int) (c / 100));
		lcd.print('.');
		lcd.print((char) ('0' + (c / 10) % 10));
		lcd.print((char) ('0' + c % 10));
	}
}

void show_pwr(void) {
/* Górna linia zawsze pokazuje moc — komunikaty ("Strojenie!") idą
 * do drugiej linii, żeby operator widział bieżącą moc. */
float p_w = measure_power_w();
lcd.setCursor(0, 0);
lcd.print(F("PWR="));
print_power_w(p_w);
lcd.print(F("W"));
/* Znacznik bypassu zajmuje miejsce zaraz po "W" — bez dodatkowej
 * spacji, inaczej linia ma 17 znaków (patrz komentarz wyżej). */
lcd.print(bypass_flag ? F("_") : F(" "));
if (display_mode == 0) {
	uint16_t cp_pf = compute_cp_pf(cap);
	uint16_t ls_nh = compute_ls_nh(ind);
	if (SW == CONFIG_LSCP)
		print_ls_uh(ls_nh);
	else
		print_cp_pf(cp_pf);
} else {
	print_freq_mhz(current_freq_hz);
}

/* Komunikat "Strojenie!" zajmuje dolną linię (SWR w tym czasie i tak
 * nie jest jeszcze wiarygodny). */
if (need_tune_warning) {
	lcd.setCursor(0, 1);
	lcd.print(F("Strojenie!      "));
	return;
}

/* Dolna linia — SWR + (L/C lub bin). */
float swr_val = swr;
if (swr_val < 1.0f)
	swr_val = 1.0f;
if (swr_val > 99.9f)
	swr_val = 99.9f;

lcd.setCursor(0, 1);
lcd.print(F("SWR="));
if (swr_val >= 10.0f) {
	int s10 = (int) (swr_val * 10.0f + 0.5f);
	lcd.print((char) ('0' + (s10 / 100) % 10));
	lcd.print((char) ('0' + (s10 / 10) % 10));
	lcd.print('.');
	lcd.print((char) ('0' + s10 % 10));
} else {
	int s100 = (int) (swr_val * 100.0f + 0.5f);
	lcd.print((char) ('0' + (s100 / 100) % 10));
	lcd.print('.');
	lcd.print((char) ('0' + (s100 / 10) % 10));
	lcd.print((char) ('0' + s100 % 10));
}
lcd.print(F("  "));

if (display_mode == 0) {
	uint16_t cp_pf = compute_cp_pf(cap);
	uint16_t ls_nh = compute_ls_nh(ind);
	if (SW == CONFIG_LSCP)
		print_cp_pf(cp_pf);
	else
		print_ls_uh(ls_nh);
} else {
	/* 6 znaków: bin + slot anteny (bank), np. "   #2b1", " #100b1".
	 * Slot '-', gdy bank nieznany (np. po BYPASS). Bank pokazujemy
	 * TYLKO gdy dotyczy tego samego binu co pokazany numer: po QSY
	 * (np. 3.510 -> 3.525) bin liczy się z częstotliwości, a
	 * applied_bank opisuje jeszcze stan poprzedniego binu — mieszanie
	 * ich dawało "#11b2" dla binu 11, którego bank 2 jest pusty
	 * (przekaźniki trzymały konfigurację binu 10).
	 * Gdy nie ma świeżego pomiaru częstotliwości (RX po starcie,
	 * początek TX, TUNE — pomiar jest wtedy wstrzymany), bierzemy
	 * applied_bin: to bin, którego dotyczy stan przekaźników i
	 * zapisany bank. Wcześniej freq_to_bin_hyst(0, ...) dawał -1
	 * i po TUNE LCD pokazywał "  ----" mimo znanego banku. */
	int bin = -1;
	if (current_freq_hz > 0)
		bin = freq_to_bin_hyst(current_freq_hz, applied_bin);
	if (bin < 0)
		bin = applied_bin;
	int bank_shown = (bin >= 0 && bin == applied_bin) ? applied_bank : -1;
	if (bin < 0) {
		lcd.print(F("  ----"));
	} else {
		char buf[7];
		int n = 6;
		buf[n] = '\0';
		buf[--n] = (bank_shown >= 0) ?
				(char) ('0' + bank_shown) : '-';
		buf[--n] = 'b';
		int v = bin;
		do {
			buf[--n] = (char) ('0' + v % 10);
			v /= 10;
		} while (v > 0);
		buf[--n] = '#';
		while (n > 0)
			buf[--n] = ' ';
		lcd.print(buf);
	}
}
}

/* =========================================================================
 *  BAND DATA + parametry pasma
 * ========================================================================= */

byte readBandDataPort(void) {
swaper band;
byte bandCode, kod;

band.bit.b0 = digitalRead(BAND0_PIN);
band.bit.b1 = digitalRead(BAND1_PIN);
band.bit.b2 = digitalRead(BAND2_PIN);
band.bit.b3 = digitalRead(BAND3_PIN);
bandCode = (~band.bajt) & 0x0F;

switch (bandCode) {
case 1:
	kod = BAND_160;
	break;
case 2:
	kod = BAND_80;
	break;
case 3:
	kod = BAND_40;
	break;
case 4:
	kod = BAND_30;
	break;
case 5:
	kod = BAND_20;
	break;
case 6:
	kod = BAND_17;
	break;
case 7:
	kod = BAND_15;
	break;
case 8:
	kod = BAND_12;
	break;
case 9:
	kod = BAND_10;
	break;
case 10:
	kod = BAND_6;
	break;
case 11:
	kod = BAND_60;
	break;
default:
	kod = BAND_80;
	break;
}

switch (kod) {
case BAND_160:
case BAND_80:
case BAND_60:
	atu_band_params.max_cp = 0xff;
	/* 0xFF: pełna obsada cewek — bit 7 (L8 = 8,8 uH) jest realny
	 * od 2026-11-16 i na dole bywa potrzebny przy wysokich
	 * impedancjach. Na wyższych pasmach bit 7 zostaje poza zakresem
	 * (8,8 uH to tam już zbyt dużo i tylko wydłużałoby skan). */
	atu_band_params.max_ls = 0xff;
	atu_band_params.min_step = 0x02;
	break;
case BAND_40:
	atu_band_params.max_cp = 0x7f;
	atu_band_params.max_ls = 0x7f;
	atu_band_params.min_step = 0x02;
	break;
case BAND_30:
	atu_band_params.max_cp = 0x5f;
	atu_band_params.max_ls = 0x5f;
	atu_band_params.min_step = 0x01;
	break;
case BAND_20:
	atu_band_params.max_cp = 0x7f;
	atu_band_params.max_ls = 0x7f;
	atu_band_params.min_step = 0x01;
	break;
case BAND_17:
	atu_band_params.max_cp = 0x3f;
	atu_band_params.max_ls = 0x3f;
	atu_band_params.min_step = 0x01;
	break;
case BAND_15:
	atu_band_params.max_cp = 0x2f;
	atu_band_params.max_ls = 0x2f;
	atu_band_params.min_step = 0x01;
	break;
case BAND_12:
case BAND_10:
case BAND_6:
	atu_band_params.max_cp = 0x1f;
	atu_band_params.max_ls = 0x1f;
	atu_band_params.min_step = 0x01;
	break;
default:
	break;
}
return kod;
}
