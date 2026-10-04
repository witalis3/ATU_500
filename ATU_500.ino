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
 *        - .ino zawiera tylko setup(), loop(), UI i mostki sprzętowe
 *    1.3 (2026-10-02)
 *        - TUNE jako start/stop strojenia (abort_requested przez fell())
 *        - K_MULT uwzględnione w obliczeniach mocy
 *        - EEPROM: zapamiętywanie ustawień per pasmo (bez banków/FIFO)
 *        - odtworzenie ustawień po starcie na podstawie Band Data
 *    1.4 (2026-10-02)
 *        - pinMode(SW_PIN, OUTPUT) w setup()   <-- KRYTYCZNE
 *        - SW startuje jako 0xFF ("nieznane")
 *        - set_sw() z wczesnym return (bez zmiany -> nic nie robi)
 *        - diagnostyka Serial pod #ifdef DEBUG (power_ok, TUNE)
 *    1.5 (2026-10-02)
 *        - K_MULT = 72 (uwzględnia dzielnik 3:1 za detektorem)
 *        - power_ok() loguje też adc_rev
 *        - set_relays() loguje zmiany ls/cp + readback z MCP
 *        - loop() okresowy podgląd surowych ADC (fwd_raw / rev_raw)
 *    1.6 (2026-10-04)
 *    		- uśrednianie odczytu Forward i Reverse z ADC z odtzuceniem wartości skrajnych
 *    1.7 (2026-10-04)
 *    	- alternatywny coarse (ory lub 2D w zależności od efektu pierwszego podejścia do strojenia)
 */

#include "Arduino.h"
#include "ATU_500.h"

#include <EEPROM.h>                        /* pkt 4: pamięć ustawień */

#include "LiquidCrystal_I2C.h"
LiquidCrystal_I2C lcd(0x27, 16, 2);   // LCD I2C 1602

#include <Adafruit_MCP23X08.h>
Adafruit_MCP23X08 mcp_c;    // expander dla kondensatorów (sub adres 0x0)
Adafruit_MCP23X08 mcp_l;    // expander dla cewek          (sub adres 0x1)

#include "Bounce2.h"
Bounce tune_b = Bounce();

/* ---------------------- Zmienne globalne ------------------------------- */

byte pk_pwr_cnt, p_cnt, Auto;
static byte ind = 0, cap = 0, SW = 0xFF, step_cap = 0, step_ind = 0;
static byte L_mult = 4, C_mult = 4;
static int  min_for_start = 0x05, max_for_start = 0x00;
int  forward, forward_max, PWR, SWR, P_max;
unsigned long czas_22ms, czas_250ms;
bool t22ms_flag, t250ms_flag, tune_flag;
byte L_invert = 0;                       // z ATU-100

/* Zmienne dla pomiaru Return Loss */
uint16_t adc_fwd;                        // surowy ADC forward
uint16_t adc_rev;                        // surowy ADC reverse
float    rl_db;                          // return loss [dB]
float    swr;                            // SWR

/* Struktura mostka dla atu_tune() */
atu_hw_t hw;

/* Parametry pasma dla atu_tune() — aktualizowane w readBandDataPort() */
atu_band_params_t atu_band_params;

/* ---------------------- Union dla portu BAND DATA ---------------------- */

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

/* Wartość spoza zakresu 0..10 — wymusza pierwsze odtworzenie z EEPROM. */
byte current_band = 0x53;

/* =========================================================================
 *  LUT dla diody detekcyjnej + konwersja ADC -> V_peak
 * ========================================================================= */

typedef struct {
    uint16_t adc_val;   // odczyt z ADC
    float    v_rf_peak; // rzeczywiste napięcie szczytowe RF [V]
} lut_point_t;

static const lut_point_t DIODE_LUT[] = {
    {0,    0.00f},
    {15,   0.15f},
    {40,   0.25f},
    {100,  0.40f},
    {250,  0.75f},
    {500,  1.45f},
    {800,  2.35f},
    {1023, 3.00f}
};
#define LUT_SIZE (sizeof(DIODE_LUT) / sizeof(DIODE_LUT[0]))

/* Przekładnia transformatora w Directional Couplerze × dzielnik 3:1
 * za detektorem:  K_MULT = 24 × 3 = 72. */
#define K_MULT  72.0f

float adc_to_v_rf_lut(uint16_t adc)
{
    if (adc <= DIODE_LUT[0].adc_val)
        return DIODE_LUT[0].v_rf_peak;
    if (adc >= DIODE_LUT[LUT_SIZE - 1].adc_val)
        return DIODE_LUT[LUT_SIZE - 1].v_rf_peak;

    for (size_t i = 0; i < LUT_SIZE - 1; i++) {
        if (adc >= DIODE_LUT[i].adc_val && adc <= DIODE_LUT[i + 1].adc_val) {
            float x0 = (float)DIODE_LUT[i].adc_val;
            float x1 = (float)DIODE_LUT[i + 1].adc_val;
            float y0 = DIODE_LUT[i].v_rf_peak;
            float y1 = DIODE_LUT[i + 1].v_rf_peak;
            return y0 + ((float)adc - x0) * (y1 - y0) / (x1 - x0);
        }
    }
    return 0.0f;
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

uint16_t readADC_Filtered(uint8_t pin)
{
    uint16_t sum = 0;
    uint16_t minVal = 1023;
    uint16_t maxVal = 0;

    for (uint8_t i = 0; i < 8; i++)
    {
        uint16_t val = analogRead(pin);
        sum += val;
        if (val < minVal) minVal = val;
        if (val > maxVal) maxVal = val;
    }

    // Odrzucamy min i max, uśredniamy pozostałe 6 próbek
    sum -= (minVal + maxVal);
    return sum / 6;
}

void sample_fwd_ref(uint16_t *fwd, uint16_t *rev)
{
    uint16_t f = 0, r = 0;
    for (uint8_t k = 0; k < PK_PWR_LOOPS; k++)
    {
        // Wywołanie filtrowanego odczytu ADC zamiast czystego analogRead
        uint16_t fi = readADC_Filtered(FWD_PIN);
        uint16_t ri = readADC_Filtered(REF_PIN);

        if (fi > f) f = fi;
        if (ri > r) r = ri;
    }

    adc_fwd = f;
    adc_rev = r;

    if (fwd) *fwd = f;
    if (rev) *rev = r;
}

int16_t read_rl(uint16_t adc_fwd_in, uint16_t adc_rev_in,
                float *rl_db_out, float *swr_out)
{
    /* Uwaga: K_MULT (przekładnia couplera) NIE wpływa na wynik,
     * ponieważ v_rev i v_fwd skalują się przez ten sam współczynnik,
     * a liczymy tylko ich stosunek (gamma). */
    float v_fwd = adc_to_v_rf_lut(adc_fwd_in);
    float v_rev = adc_to_v_rf_lut(adc_rev_in);

    if (v_fwd <= 0.05f) {
        *rl_db_out = 0.0f;
        *swr_out   = 99.9f;
        return -1;                       /* brak sygnału */
    }
    if (v_rev >= v_fwd) {
        *rl_db_out = 0.0f;
        *swr_out   = 99.9f;
        return 0;
    }
    if (v_rev <= 0.001f) {
        *rl_db_out = 40.0f;
        *swr_out   = 1.00f;
    } else {
        float gamma = v_rev / v_fwd;
        *rl_db_out  = -20.0f * log10f(gamma);
        *swr_out    = (1.0f + gamma) / (1.0f - gamma);
    }
    return 0;
}

bool abort_requested(void)
{
    /* Wywoływane z atu_tune() tylko podczas aktywnego strojenia.
     * Każde świeże wciśnięcie TUNE (zbocze opadające) = żądanie przerwania. */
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
    const float MAX_TUNE_POWER_W = 100.0f;
    float v_fwd_det  = adc_to_v_rf_lut(adc_fwd);            /* detektor, V_peak */
    float v_fwd_line = v_fwd_det * K_MULT;                  /* linia, V_peak    */
    float p          = (v_fwd_line * v_fwd_line) / 100.0f;  /* P = V^2 / 100    */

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

/* =========================================================================
 *  Pamięć EEPROM — ustawienia per pasmo
 * ========================================================================= */

#define ATU_EEPROM_VALID   0xA5

typedef struct {
    uint8_t ls;
    uint8_t cp;
    uint8_t config;
    uint8_t valid;
} atu_eeprom_entry_t;

bool eeprom_load(byte band, atu_point_t *pt)
{
    if (band >= BAND_NUM) return false;

    int addr = band * sizeof(atu_eeprom_entry_t);
    atu_eeprom_entry_t entry;
    EEPROM.get(addr, entry);

    if (entry.valid != ATU_EEPROM_VALID) return false;

    pt->ls     = entry.ls;
    pt->cp     = entry.cp;
    pt->config = entry.config;
    pt->rl     = 0;
    return true;
}

void eeprom_save(byte band, const atu_point_t *pt)
{
    if (band >= BAND_NUM) return;

    int addr = band * sizeof(atu_eeprom_entry_t);
    atu_eeprom_entry_t entry;
    EEPROM.get(addr, entry);

    if (entry.valid == ATU_EEPROM_VALID &&
        entry.ls     == pt->ls &&
        entry.cp     == pt->cp &&
        entry.config == pt->config) {
        return;                          /* brak zmian */
    }

    entry.ls     = pt->ls;
    entry.cp     = pt->cp;
    entry.config = pt->config;
    entry.valid  = ATU_EEPROM_VALID;
    EEPROM.put(addr, entry);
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

    /* SW — wybór konfiguracji LsCp / CpLs (KRYTYCZNE: bez tego pin
     * pozostaje w trybie INPUT i przekaźnik nie jest sterowany) */
    pinMode(SW_PIN, OUTPUT);
    digitalWrite(SW_PIN, LOW);

    /* BAND DATA */
    pinMode(BAND0_PIN, INPUT_PULLUP);
    pinMode(BAND1_PIN, INPUT_PULLUP);
    pinMode(BAND2_PIN, INPUT_PULLUP);
    pinMode(BAND3_PIN, INPUT_PULLUP);

    /* Przyciski */
    tune_b.attach(TUNE_BUTTON_PIN, INPUT_PULLUP);
    tune_b.interval(20);

    /* Mostek sprzętowy dla atu_tune() */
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
    /* --- Band Data: wykrycie zmiany pasma i odtworzenie ustawień --- */
    {
        byte new_band = readBandDataPort();
        if (new_band != current_band) {
            current_band = new_band;

            atu_point_t stored;
            if (eeprom_load(current_band, &stored)) {
                ind = stored.ls;
                cap = stored.cp;
                set_relays(stored.ls, stored.cp, stored.config);

#ifdef DEBUG
                Serial.print("Band=");
                Serial.print(current_band);
                Serial.print(" -> Ls=");
                Serial.print(stored.ls);
                Serial.print(" Cp=");
                Serial.print(stored.cp);
                Serial.print(" cfg=");
                Serial.println(stored.config);
#endif
            }
#ifdef DEBUG
            else {
                Serial.print("Band=");
                Serial.print(current_band);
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
    /* Okresowy podgląd surowych ADC — 2 razy na sekundę */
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

    /* --- znacznik 22 ms --- */
    if (czas - czas_22ms > CZAS_22MS) {
        t22ms_flag = true;
        czas_22ms  = czas;

        /* odświeżenie wskazań RL/SWR do wyświetlania */
        {
            uint16_t f = analogRead(FWD_PIN);
            uint16_t r = analogRead(REF_PIN);
            adc_fwd = f;
            adc_rev = r;
            bool jest_rl = read_rl(f, r, &rl_db, &swr);
            (void)jest_rl;
        }
    }

    /* --- znacznik 250 ms --- */
    if (czas - czas_250ms > CZAS_250MS) {
        t250ms_flag = true;
        czas_250ms  = czas;
    }

    /* --- housekeeping --- */
    if (t22ms_flag) {
        if (tune_flag) {
            byte tune_band = current_band;

            /* Zimny start strojenia — zgodnie z założeniem, że procedura
             * zawsze startuje z (0,0,cfg=0), niezależnie od zawartości
             * EEPROM ani stanu poprzedniego strojenia.
             * Resetujemy też zmienne globalne ind/cap/SW, żeby ewentualne
             * ich użycie poza atu_tune() (np. w diagnostyce) widziało
             * spójny stan. */
            ind = 0;
            cap = 0;
            set_relays(0, 0, 0);      /* to woła set_sw(0) → SW_PIN = 0, SW = 0 */

#ifdef DEBUG
            Serial.println("TUNE: wywoluje atu_tune()");
            unsigned long tune_start_ms = millis();
#endif
            atu_result_t tres = atu_tune(&atu_band_params, &hw);
#ifdef DEBUG
            unsigned long tune_elapsed_ms = millis() - tune_start_ms;
            Serial.print("atu_tune status=");
            Serial.print(tres.status);
            Serial.print(" measurements=");
            Serial.print(tres.measurements);
            Serial.print(" best Ls=");
            Serial.print(tres.best.ls);
            Serial.print(" Cp=");
            Serial.print(tres.best.cp);
            Serial.print(" cfg=");
            Serial.print(tres.best.config);
            Serial.print(" rl=");
            Serial.println(tres.best.rl);
            Serial.print("Czas strojenia: ");
            Serial.print(tune_elapsed_ms / 1000.0f, 2);
            Serial.println(" s");
#endif
            if (tres.status == ATU_OK) {
                ind = tres.best.ls;
                cap = tres.best.cp;
                eeprom_save(tune_band, &tres.best);
            }
            /* Przy ATU_ABORTED / ATU_POWER_TOO_HIGH nie ruszamy ind/cap/SW */

            tune_flag = false;
        } else {
            update_rel();
        }

        tune_b.update();

#ifdef DEBUG
        if (tune_b.read() == LOW) {
            Serial.println("TUNE: przycisk wcisniety (read=LOW)");
        }
#endif

        if (tune_b.fell()) {
#ifdef DEBUG
            Serial.println("TUNE: fell() -> start strojenia");
#endif
            if (!tune_flag) {
                tune_flag = true;
            }
        }
        t22ms_flag = false;
    }

    if (t250ms_flag) {
        // update_LCD();
        t250ms_flag = false;
    }
}

/* =========================================================================
 *  UI / helpery
 * ========================================================================= */

void set_sw(byte SW_in)
{
    if (SW_in == SW) return;         /* nic się nie zmieniło — nic nie rób */

#ifdef DEBUG
    Serial.print("SW: ");
    Serial.println(SW_in);
#endif
    digitalWrite(SW_PIN, SW_in);
    SW = SW_in;
}

void update_rel(void)
{
    /* SW jest aktualizowane przez set_sw() i odzwierciedla ostatnią
     * konfigurację LsCp/CpLs. Bez tego po strojeniu z config=1
     * (CpLs) każdy tick 22 ms nadpisywałby SW_PIN zerem. */
    set_relays(ind, cap, SW);
}

void update_LCD(void)
{
    /* ToDo */
}

void show_pwr(int Power, int SWR_in)
{
    lcd.setCursor(0, 0);
    lcd.print(Power);
    lcd.setCursor(0, 1);
    lcd.print(SWR_in);
    /* ToDo: pełna obsługa wyświetlania mocy, EFF, itd. */
}

/* =========================================================================
 *  Odczyt BAND DATA (format Yaesu) + ustawienie atu_band_params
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
            atu_band_params.max_cp   = 0xff;
            atu_band_params.max_ls   = 0xff;
            atu_band_params.min_step = 0x02;
            break;
        case BAND_40:
            atu_band_params.max_cp   = 0x7f;
            atu_band_params.max_ls   = 0x7f;
            atu_band_params.min_step = 0x02;
            break;
        case BAND_30:
            atu_band_params.max_cp   = 0x5f;
            atu_band_params.max_ls   = 0x5f;
            atu_band_params.min_step = 0x01;
            break;
        case BAND_20:
            atu_band_params.max_cp   = 0x7f;
            atu_band_params.max_ls   = 0x7f;
            atu_band_params.min_step = 0x01;
            break;
        case BAND_17:
            atu_band_params.max_cp   = 0x3f;
            atu_band_params.max_ls   = 0x3f;
            atu_band_params.min_step = 0x01;
            break;
        case BAND_15:
            atu_band_params.max_cp   = 0x2f;
            atu_band_params.max_ls   = 0x2f;
            atu_band_params.min_step = 0x01;
            break;
        case BAND_12:
        case BAND_10:
        case BAND_6:
            atu_band_params.max_cp   = 0x1f;
            atu_band_params.max_ls   = 0x1f;
            atu_band_params.min_step = 0x01;
            break;
        default:
            break;
    }

    return kod;
}

void lcd_prep()
{
    lcd.print("ATU-500  K6  1.7");
    delay(500);
    led_wr_str(0, 0, "PWR=  0W", 8);
    led_wr_str(1, 0, "SWR=0.00", 8);
    if (Auto)
    {
        led_wr_str(0, 8, ".", 1);
    }
    // lcd_ind_cap(); ToDo wyświetlenie wartości indukcyjności i pojemności
    return;
}

void led_wr_str(uint8_t row, uint8_t col, char *lan, uint8_t len)
{
    (void)len;
    lcd.setCursor(col, row);
    lcd.print(lan);
}
