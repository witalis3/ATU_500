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
 */

#define DEBUG
/* Próg akceptacji SWR przy automatycznym wyborze banku. Jeśli żaden
 * zapisany bank nie daje SWR <= tej wartości, uruchamiane jest pełne
 * strojenie. 1.5 = ~14 dB RL. */
#define ATU_BANK_ACCEPT_SWR  1.5f
/* Długie przytrzymanie TUNE (> 1 s) = wymuś pełne strojenie, pomiń banki. */
#define TUNE_LONGPRESS_MS  1000

#include "Arduino.h"
#include "ATU_500.h"

#include <EEPROM.h>
#include <math.h>

#include "LiquidCrystal_I2C.h"
LiquidCrystal_I2C lcd(0x27, 16, 2);

#include <Adafruit_MCP23X08.h>
Adafruit_MCP23X08 mcp_c;
Adafruit_MCP23X08 mcp_l;

#include "Bounce2.h"
Bounce tune_b = Bounce();
Bounce bypass_b = Bounce();
bool   bypass_flag = false;   /* true = wszystkie przekaźniki OFF */

/* ---------------------- Zmienne globalne ------------------------------- */

byte pk_pwr_cnt, p_cnt, Auto;
static byte ind = 0, cap = 0, SW = 0xFF, step_cap = 0, step_ind = 0;
static byte L_mult = 4, C_mult = 4;
static int  min_for_start = 0x05, max_for_start = 0x00;
int  forward, forward_max, PWR, SWR, P_max;
unsigned long czas_22ms, czas_250ms;
bool t22ms_flag, t250ms_flag, tune_flag;
static unsigned long tune_press_start_ms  = 0;
static bool          tune_long_press_fired = false;
static bool          force_tune_flag       = false;
byte L_invert = 0;

uint16_t adc_fwd;
uint16_t adc_rev;
float    rl_db;
float    swr;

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
static const struct { int in; int out; } ATU_CAL[] =
{
    {    0,     0},
    {  171,   376},   /* 171 + 205 */
    {  328,   543},   /* 328 + 215 */
    {  582,   808},   /* 582 + 226 */
    {  820,  1061},   /* 820 + 241 */
    { 1100,  1350},   /* 1100 + 250 */
    { 2181,  2441},
    { 3322,  3592},
    { 4623,  4903},
    { 5862,  6152},
    { 7146,  7446},
    { 8502,  8812},
    {10500, 10820},
};
#define ATU_CAL_N (sizeof(ATU_CAL) / sizeof(ATU_CAL[0]))

static int correction(int input)
{
    if (input <= 0) return 0;
    if (input >= ATU_CAL[ATU_CAL_N - 1].in) {
        /* Powyżej ostatniego punktu — kontynuacja z ostatnim offsetem */
        return input + (ATU_CAL[ATU_CAL_N - 1].out - ATU_CAL[ATU_CAL_N - 1].in);
    }
    for (int i = 0; i < ATU_CAL_N - 1; i++) {
        if (input <= ATU_CAL[i + 1].in) {
            int dx = ATU_CAL[i + 1].in  - ATU_CAL[i].in;
            int dy = ATU_CAL[i + 1].out - ATU_CAL[i].out;
            int x  = input - ATU_CAL[i].in;
            return ATU_CAL[i].out + (x * dy) / dx;
        }
    }
    return input;
}

float adc_to_v_rf(uint16_t adc)
{
    /* Prosta konwersja ADC → napięcie detektora [V].
     * Bez correction() — dioda liniowa w zakresie pracy 50–500 W.
     * Współczynnik 1.08 koryguje systematyczne zaniżenie pomiaru
     * (wynik pomiarów porównawczych: 50–500 W). */
    return adc * (ADC_VREF_MV / 1024.0f) / 1000.0f * 1.08f;
}

/* =========================================================================
 *  Filtr medianowy ADC — MUSI być przed sample_fwd_ref
 * ========================================================================= */

uint16_t readADC_Filtered(uint8_t pin)
{
    uint16_t sum = 0;
    uint16_t minVal = 1023;
    uint16_t maxVal = 0;

    for (uint8_t i = 0; i < 8; i++) {
        uint16_t val = analogRead(pin);
        sum += val;
        if (val < minVal) minVal = val;
        if (val > maxVal) maxVal = val;
    }
    sum -= (minVal + maxVal);
    return sum / 6;
}

/* =========================================================================
 *  Mostki sprzętowe dla atu_tune()
 * ========================================================================= */

bool set_relays(uint8_t ls, uint8_t cp, uint8_t config)
{
    set_sw(config);
    if (L_invert == 0) {
        mcp_l.writeGPIO(ls);
        mcp_c.writeGPIO(cp);
    } else {
        mcp_l.writeGPIO((uint8_t)~ls);
        mcp_c.writeGPIO((uint8_t)~cp);
    }

#ifdef DEBUG
    static uint8_t last_ls = 0xFF, last_cp = 0xFF;
    if (ls != last_ls || cp != last_cp) {
        last_ls = ls;
        last_cp = cp;
        Serial.print("set_relays: ls=");
        Serial.print(ls);
        Serial.print(" cp=");
        Serial.print(cp);
        Serial.print(" rb_l=0x");
        Serial.print(mcp_l.readGPIO(), HEX);
        Serial.print(" rb_c=0x");
        Serial.println(mcp_c.readGPIO(), HEX);
    }
#endif
    return true;
}

void sample_fwd_ref(uint16_t *fwd, uint16_t *rev)
{
    adc_fwd = readADC_Filtered(FWD_PIN);
    adc_rev = readADC_Filtered(REF_PIN);
    if (fwd) *fwd = adc_fwd;
    if (rev) *rev = adc_rev;
}

int16_t read_rl(uint16_t adc_fwd_in, uint16_t adc_rev_in,
                float *rl_db_out, float *swr_out)
{
    /* SWR i RL liczymy z surowych ADC (bez correction()).
     * Uzasadnienie fizyczne: FWD i REV przechodzą przez identyczne
     * detektory, więc ich stosunek jest niezależny od nieliniowości
     * diody — niezależnie od tego, czy jest w obszarze kwadratowym,
     * liniowym, czy na kolanie. correction() stosujemy tylko do
     * pomiaru mocy (bezwzględny poziom FWD). */

    if (adc_fwd_in < 100) {           /* za mało sygnału do wiarygodnego SWR */
        *rl_db_out = 0.0f;
        *swr_out   = 99.9f;
        return -1;
    }

    float gamma = (float)adc_rev_in / (float)adc_fwd_in;
    if (gamma >= 0.99f) gamma = 0.99f;      /* zabezpieczenie */

    *swr_out   = (1.0f + gamma) / (1.0f - gamma);
    *rl_db_out = -20.0f * log10f(gamma);    /* gamma==0 → ochrona */
    if (gamma <= 0.0f) *rl_db_out = 40.0f;

    return 0;
}

bool abort_requested(void)
{
    if (!tune_flag) return false;
    tune_b.update();
    if (tune_b.fell()) {
#ifdef DEBUG
        Serial.println("abort_requested: TUNE -> abort");
#endif
        return true;
    }
    return false;
}

void delay_ms(uint16_t ms)
{
    delay(ms);
}

bool power_ok(void)
{
    /* Przekaźniki w Twoim ATU są na 500 W, więc 250 W to bezpieczny margines.
     * Wyższy próg eliminuje fałszywe przerwanie strojenia, gdy napięcie
     * na couplerze rośnie rezonansowo w pewnych konfiguracjach LC. */
    const float MAX_TUNE_POWER_W = 250.0f;
    float v_fwd_det  = adc_to_v_rf(adc_fwd);              /* V, przed dzielnikiem */
    float v_fwd_line = v_fwd_det * K_DIVIDER * K_MULT;    /* V, na linii          */
    float p          = (v_fwd_line * v_fwd_line) / 100.0f;

#ifdef DEBUG
    Serial.print("power_ok: fwd=");
    Serial.print(adc_fwd);
    Serial.print(" rev=");
    Serial.print(adc_rev);
    Serial.print(" v_det=");
    Serial.print(v_fwd_det, 3);
    Serial.print(" p=");
    Serial.print(p, 1);
    Serial.print(" -> ");
    Serial.println(((v_fwd_det > 0.10f) && (p < MAX_TUNE_POWER_W)) ? "OK" : "FAIL");
#endif

    return (v_fwd_det > 0.10f) && (p < MAX_TUNE_POWER_W);
}

void hw_init(void)
{
    hw.set_relays      = set_relays;
    hw.sample_fwd_ref  = sample_fwd_ref;
    hw.read_rl         = read_rl;
    hw.power_ok        = power_ok;
    hw.abort_requested = abort_requested;
    hw.delay_ms        = delay_ms;
}
/* Zmierz SWR dla danego ustawienia przekaźników.
 * Wymaga obecności sygnału (power_ok()). Zwraca false, jeśli nie da się
 * zmierzyć (brak RF albo odczyt niepoprawny). */
static bool measure_swr_for(uint8_t ls, uint8_t cp, uint8_t cfg, float *swr_out)
{
    set_relays(ls, cp, cfg);
    delay(22);                       /* jak ATU_SETTLE_MS w atu_tune */

    uint16_t fwd = 0, rev = 0;
    sample_fwd_ref(&fwd, &rev);

    if (!power_ok()) return false;

    float rl_db_val = 0.0f;
    float swr_val   = 99.9f;
    if (read_rl(fwd, rev, &rl_db_val, &swr_val) < 0) return false;

    if (swr_out) *swr_out = swr_val;
    return true;
}

/* Przejrzyj wszystkie banki dla danego pasma, zmierz SWR dla każdego,
 * wybierz najlepszy. Jeśli najlepszy <= ATU_BANK_ACCEPT_SWR — zastosuj
 * i zwróć true. W przeciwnym razie zwróć false (trzeba pełne strojenie). */
static bool try_stored_banks(byte band, atu_point_t *best_out)
{
    float best_swr = 99.9f;
    atu_point_t best_pt = { 0, 0, 0, 0 };
    bool found = false;

    for (uint8_t bank = 0; bank < 3; bank++) {
        atu_point_t p;
        if (!eeprom_load_bank(band, bank, &p)) continue;

        float swr_meas;
        if (!measure_swr_for(p.ls, p.cp, p.config, &swr_meas)) continue;

#ifdef DEBUG
        Serial.print("bank ");
        Serial.print(bank);
        Serial.print(": Ls="); Serial.print(p.ls);
        Serial.print(" Cp="); Serial.print(p.cp);
        Serial.print(" cfg="); Serial.print(p.config);
        Serial.print(" -> SWR="); Serial.println(swr_meas, 2);
#endif

        if (swr_meas < best_swr) {
            best_swr = swr_meas;
            best_pt  = p;
        }
        found = true;
    }

    if (!found) return false;

#ifdef DEBUG
    Serial.print("Najlepszy bank: SWR=");
    Serial.print(best_swr, 2);
    Serial.println(best_swr <= ATU_BANK_ACCEPT_SWR ? " -> akceptuję" : " -> stroję dalej");
#endif

    if (best_swr <= ATU_BANK_ACCEPT_SWR) {
        /* Wymuś fizyczne przełączenie SW i przekaźników.
         * Bez resetu SW=0xFF pin SW zostałby na wartości z ostatniego
         * testu (bug: przekaźniki L/C zmienione, konfiguracja LsCp/CpLs nie). */
        SW = 0xFF;
        set_relays(best_pt.ls, best_pt.cp, best_pt.config);

        ind = best_pt.ls;
        cap = best_pt.cp;
        /* SW ustawione przez set_sw() wewnątrz set_relays() */

        if (best_out) *best_out = best_pt;
        return true;
    }
    return false;
}

/* =========================================================================
 *  Setup / Loop
 * ========================================================================= */

void setup()
{
    lcd.init();
    lcd.noCursor();
    lcd.backlight();
    lcd_prep();
    eeprom_begin();
#ifdef DEBUG
    Serial.begin(115200);
    Serial.println("setup poczatek");
#endif

    mcp_l.begin_I2C(0x21);
    mcp_l.writeGPIO(0x0);
    for (int i = 0; i < 8; i++) mcp_l.pinMode(i, OUTPUT);

    mcp_c.begin_I2C(0x20);
    mcp_c.writeGPIO(0x0);
    for (int i = 0; i < 8; i++) mcp_c.pinMode(i, OUTPUT);

    pinMode(SW_PIN, OUTPUT);
    digitalWrite(SW_PIN, LOW);

    pinMode(BAND0_PIN, INPUT_PULLUP);
    pinMode(BAND1_PIN, INPUT_PULLUP);
    pinMode(BAND2_PIN, INPUT_PULLUP);
    pinMode(BAND3_PIN, INPUT_PULLUP);

    tune_b.attach(TUNE_BUTTON_PIN, INPUT_PULLUP);
    tune_b.interval(20);
    bypass_b.attach(BYPASS_BUTTON_PIN, INPUT_PULLUP);
    bypass_b.interval(20);

    hw_init();

    delay(500);
    lcd.noBacklight();
    delay(200);
    lcd.backlight();

    czas_22ms  = millis();
    czas_250ms = millis();
}

void loop()
{
    /* --- Band Data --- */
    {
        byte new_band = readBandDataPort();
        if (new_band != current_band) {
            current_band = new_band;
            atu_point_t stored;
            if (eeprom_load(current_band, &stored)) {
                ind = stored.ls;
                cap = stored.cp;
                if (!bypass_flag) {
                    set_relays(stored.ls, stored.cp, stored.config);
                }
#ifdef DEBUG
                Serial.print("Band="); Serial.print(current_band);
                Serial.print(" -> Ls="); Serial.print(stored.ls);
                Serial.print(" Cp=");   Serial.print(stored.cp);
                Serial.print(" cfg=");  Serial.println(stored.config);
#endif
            }
#ifdef DEBUG
            else {
                Serial.print("Band="); Serial.print(current_band);
                Serial.println(" -> brak wpisu w EEPROM");
            }
#endif
        }
    }

    /* --- szybka pętla peak-power --- */
    pk_pwr_cnt  = PK_PWR_LOOPS;
    forward_max = 0;
    while (pk_pwr_cnt > 0) {
        forward = analogRead(FWD_PIN);
        if (forward > forward_max) forward_max = forward;
        pk_pwr_cnt--;
    }

#ifdef DEBUG
    static unsigned long last_dbg = 0;
    if (millis() - last_dbg > 500) {
        last_dbg = millis();
        Serial.print("ADC: fwd_raw=");
        Serial.print(analogRead(FWD_PIN));
        Serial.print(" rev_raw=");
        Serial.println(analogRead(REF_PIN));
    }
#endif

    long czas = millis();

    if (czas - czas_22ms > CZAS_22MS) {
        t22ms_flag = true;
        czas_22ms  = czas;

        uint16_t f = readADC_Filtered(FWD_PIN);
        uint16_t r = readADC_Filtered(REF_PIN);
        adc_fwd = f;
        adc_rev = r;
        bool jest_rl = read_rl(f, r, &rl_db, &swr);
        (void)jest_rl;
#ifdef DEBUG
    {
        static unsigned long last_rl = 0;
        if (millis() - last_rl > 500) {
            last_rl = millis();
            Serial.print("RL: fwd=");
            Serial.print(adc_fwd);
            Serial.print(" rev=");
            Serial.print(adc_rev);
            Serial.print(" rl_db=");
            Serial.print(rl_db, 1);
            Serial.print(" swr=");
            Serial.println(swr, 2);
        }
    }
#endif
        (void)jest_rl;
    }

    if (czas - czas_250ms > CZAS_250MS) {
        t250ms_flag = true;
        czas_250ms  = czas;
    }

    if (t22ms_flag)
    {
        if (tune_flag) {
            byte tune_band = current_band;

            atu_point_t stored;
            if (!force_tune_flag && try_stored_banks(tune_band, &stored)) {

#ifdef DEBUG
                Serial.print("Zastosowano zapisany bank: Ls=");
                Serial.print(stored.ls);
                Serial.print(" Cp=");
                Serial.print(stored.cp);
                Serial.print(" cfg=");
                Serial.println(stored.config);
#endif
                tune_flag = false;
            } else {
                /* Krok 2: pełne strojenie od zera. */
                ind = 0;
                cap = 0;
                set_relays(0, 0, 0);

#ifdef DEBUG
                Serial.println("TUNE: brak pasujacego banku -> atu_tune()");
                unsigned long tune_start_ms = millis();
#endif
                atu_result_t tres = atu_tune(&atu_band_params, &hw);
#ifdef DEBUG
            unsigned long tune_elapsed_ms = millis() - tune_start_ms;
            Serial.print("atu_tune status=");  Serial.print(tres.status);
            Serial.print(" measurements=");    Serial.print(tres.measurements);
            Serial.print(" best Ls=");         Serial.print(tres.best.ls);
            Serial.print(" Cp=");              Serial.print(tres.best.cp);
            Serial.print(" cfg=");             Serial.print(tres.best.config);
            Serial.print(" rl=");              Serial.println(tres.best.rl);
            Serial.print("Czas strojenia: ");
            Serial.print(tune_elapsed_ms / 1000.0f, 2);
            Serial.println(" s");
#endif

            if (tres.status == ATU_OK) {
                ind = tres.best.ls;
                cap = tres.best.cp;
                eeprom_save(tune_band, &tres.best);
            }
            tune_flag = false;
        }
            force_tune_flag = false;
        } else if (!bypass_flag) {
            /* W trybie BYPASS nie odtwarzamy stanu — przekaźniki
             * są świadomie wyłączone. */
            update_rel();
        }

        /* --- BYPASS: przełączanie stanu (tylko poza strojeniem) --- */
        bypass_b.update();
        if (bypass_b.fell() && !tune_flag) {
            bypass_flag = !bypass_flag;
            if (bypass_flag) {
                set_relays_bypass();
            } else {
                update_rel();          /* przywróć stan sprzed BYPASS */
#ifdef DEBUG
                Serial.println("BYPASS: off, przekaźniki przywrócone");
#endif
            }
        }

        /* --- TUNE: start tylko gdy nie stroimy i nie jesteśmy w BYPASS --- */
        tune_b.update();

        /* ---- Detekcja krótkiego / długiego wciśnięcia TUNE ----
         * Krótkie (< 1 s) → normalne (banki + ewentualne strojenie).
         * Długie (>= 1 s) → wymuś pełne strojenie (pomiń banki).
         * Start dopiero przy zwolnieniu (dla krótkiego) lub po
         * przekroczeniu progu 1 s (dla długiego). */
        if (tune_b.fell()) {
            tune_press_start_ms   = millis();
            tune_long_press_fired = false;
        }

        if (tune_b.read() == LOW) {
            /* aktualnie wciśnięty */
            if (tune_press_start_ms != 0 && !tune_long_press_fired) {
                unsigned long held = millis() - tune_press_start_ms;
                if (held >= TUNE_LONGPRESS_MS) {
                    tune_long_press_fired = true;
                    if (!tune_flag && !bypass_flag) {
                        force_tune_flag = true;
                        tune_flag       = true;
#ifdef DEBUG
                        Serial.println("TUNE: dlugie przytrzymanie -> force tune");
#endif
                    }
                }
            }
        } else {
            /* zwolniony */
            if (tune_press_start_ms != 0 && !tune_long_press_fired) {
                unsigned long held = millis() - tune_press_start_ms;
                if (held > 0 && held < TUNE_LONGPRESS_MS
                    && !tune_flag && !bypass_flag) {
#ifdef DEBUG
                    Serial.println("TUNE: krotkie wcisniecie -> normal tune");
#endif
                    tune_flag = true;
                }
            }
            tune_press_start_ms   = 0;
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

void set_sw(byte SW_in)
{
    if (SW_in == SW) return;
#ifdef DEBUG
    Serial.print("SW: "); Serial.println(SW_in);
#endif
    digitalWrite(SW_PIN, SW_in);
    SW = SW_in;
}
/* Wszystkie przekaźniki wyłączone — sygnał idzie prosto z wejścia na
 * wyjście, bez elementów L ani C. Używane do pomiaru rzeczywistego
 * obciążenia anteny (bez ATU). */
void set_relays_bypass(void)
{
    mcp_l.writeGPIO(0x00);
    mcp_c.writeGPIO(0x00);
    SW = 0xFF;             /* wymuś, że set_sw() faktycznie przełączy pin */
    set_sw(0);
#ifdef DEBUG
    Serial.println("BYPASS: wszystkie przekaźniki OFF");
#endif
}

void update_rel(void)
{
    set_relays(ind, cap, SW);
}

void update_LCD(void) { /* ToDo */ }

void show_pwr(void)
{
#ifdef DEBUG
    static unsigned long last_pwr_dbg = 0;
    if (millis() - last_pwr_dbg > 500) {
        last_pwr_dbg = millis();
        float v_fwd_dbg  = adc_to_v_rf(adc_fwd);
        float v_line_dbg = v_fwd_dbg * K_DIVIDER * K_MULT;
        float p_dbg      = (v_line_dbg * v_line_dbg) / 100.0f;
        Serial.print("PWR: adc=");
        Serial.print(adc_fwd);
        Serial.print(" v_det=");
        Serial.print(v_fwd_dbg, 3);
        Serial.print(" v_line=");
        Serial.print(v_line_dbg, 1);
        Serial.print(" p=");
        Serial.println(p_dbg, 1);
    }
#endif

    /* PWR liczony z adc_fwd przez kalibrację (bezwzględny poziom) */
    float v_fwd  = adc_to_v_rf(adc_fwd);
    float v_line = v_fwd * K_DIVIDER * K_MULT;
    float p_w    = (v_line * v_line) / 100.0f;

    /* SWR bierzemy z globalnej zmiennej — policzonej raz w bloku 22 ms
     * przez read_rl(). To gwarantuje, że LCD pokazuje to samo, co
     * algorytm strojenia i log. */
    float swr_val = swr;
    if (swr_val < 1.0f) swr_val = 1.0f;      /* zabezpieczenie */
    if (swr_val > 99.9f) swr_val = 99.9f;

    lcd.setCursor(0, 0);
    lcd.print("PWR=");
    if (p_w >= 100.0f)     lcd.print((int)p_w);
    else if (p_w >= 10.0f) lcd.print(p_w, 1);
    else                   lcd.print(p_w, 2);
    lcd.print("W   ");

    lcd.setCursor(0, 1);
    lcd.print("SWR=");
    if (swr_val >= 10.0f) lcd.print(swr_val, 1);
    else                  lcd.print(swr_val, 2);
    lcd.print("    ");
}

/* =========================================================================
 *  BAND DATA + parametry pasma
 * ========================================================================= */

byte readBandDataPort(void)
{
    swaper band;
    byte bandCode, kod;

    band.bit.b0 = digitalRead(BAND0_PIN);
    band.bit.b1 = digitalRead(BAND1_PIN);
    band.bit.b2 = digitalRead(BAND2_PIN);
    band.bit.b3 = digitalRead(BAND3_PIN);
    bandCode = (~band.bajt) & 0x0F;

    switch (bandCode) {
        case 1:  kod = BAND_160; break;
        case 2:  kod = BAND_80;  break;
        case 3:  kod = BAND_40;  break;
        case 4:  kod = BAND_30;  break;
        case 5:  kod = BAND_20;  break;
        case 6:  kod = BAND_17;  break;
        case 7:  kod = BAND_15;  break;
        case 8:  kod = BAND_12;  break;
        case 9:  kod = BAND_10;  break;
        case 10: kod = BAND_6;   break;
        case 11: kod = BAND_60;  break;
        default: kod = BAND_80;  break;
    }

    switch (kod) {
        case BAND_160:
        case BAND_80:
        case BAND_60:
            atu_band_params.max_cp = 0xff; atu_band_params.max_ls = 0xff;
            atu_band_params.min_step = 0x02; break;
        case BAND_40:
            atu_band_params.max_cp = 0x7f; atu_band_params.max_ls = 0x7f;
            atu_band_params.min_step = 0x02; break;
        case BAND_30:
            atu_band_params.max_cp = 0x5f; atu_band_params.max_ls = 0x5f;
            atu_band_params.min_step = 0x01; break;
        case BAND_20:
            atu_band_params.max_cp = 0x7f; atu_band_params.max_ls = 0x7f;
            atu_band_params.min_step = 0x01; break;
        case BAND_17:
            atu_band_params.max_cp = 0x3f; atu_band_params.max_ls = 0x3f;
            atu_band_params.min_step = 0x01; break;
        case BAND_15:
            atu_band_params.max_cp = 0x2f; atu_band_params.max_ls = 0x2f;
            atu_band_params.min_step = 0x01; break;
        case BAND_12:
        case BAND_10:
        case BAND_6:
            atu_band_params.max_cp = 0x1f; atu_band_params.max_ls = 0x1f;
            atu_band_params.min_step = 0x01; break;
        default: break;
    }
    return kod;
}

void lcd_prep(void)
{
    lcd.print("ATU-500 start");
    delay(150);
    led_wr_str(0, 0, "PWR=  0W", 8);
    led_wr_str(1, 0, "SWR=0.00", 8);
    if (Auto) led_wr_str(0, 8, ".", 1);
}

void led_wr_str(uint8_t row, uint8_t col, char *lan, uint8_t len)
{
    (void)len;
    lcd.setCursor(col, row);
    lcd.print(lan);
}
