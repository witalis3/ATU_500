/*
 * atu_tune.h
 *
 *  Publiczny interfejs algorytmu strojenia ATU wg K6JCA.
 *
 *  Definiuje typy wymieniane z otoczeniem (ATU_500.ino) oraz
 *  deklarację głównej procedury atu_tune().
 *
 *  Plik nie zależy od Arduino.h — używa wyłącznie typów standardowych.
 */

#ifndef ATU_TUNE_H_
#define ATU_TUNE_H_

#include <stdint.h>
#include <stdbool.h>
/* Konfiguracja sieci L.
 * Uwaga sprzętowa: w tym ATU LsCp odpowiada ZAŁĄCZONEMU przekaźnikowi
 * (SW_PIN = HIGH), a CpLs — wyłączonemu (SW_PIN = LOW). */
#define CONFIG_LSCP   1
#define CONFIG_CPLS   0

/* Czas ustalenia przekaźników [ms] — wspólny dla algorytmu (atu_tune.cpp)
 * i ścieżek w ATU_500.ino (auto-load, measure_swr_for). RM85 z Zenerą 27 V
 * na pinie 9 ULN2803: najdłuższe istotne zdarzenie 8,08 ms (NC zwiera cewkę
 * przy wyłączaniu; pomiar LA1010, 2026-11-28, po odbiciach). */
#define ATU_SETTLE_MS  12

/* ---------------------- Typy publiczne --------------------------------- */

typedef struct {
    uint8_t min_step;   /* minimalny krok (np. 0x02 dla 80/60/40 m, 0x01 dla reszty) */
    uint8_t max_ls;     /* maks. Ls dla tego pasma */
    uint8_t max_cp;     /* maks. Cp dla tego pasma */
} atu_band_params_t;

typedef enum {
    ATU_OK = 0,
    ATU_NO_MATCH,
    ATU_ABORTED,
    ATU_POWER_TOO_HIGH
} atu_status_t;

typedef struct {
    uint8_t  ls;
    uint8_t  cp;
    uint8_t  config;    /* zależnie od ustawienia parametrów CONFIG_LSCP i CONFIG_CPLS */
    uint16_t rl;        /* metryka dopasowania; większa = lepsza */
} atu_point_t;

/* ---------------------- Log etapów (diagnostyka) ----------------------- */

/* Tryb, w jakim etap został wykonany (pole mode w atu_stage_t). */
#define ATU_STAGE_ORY     1   /* pełny skan zgrubny ory + square + rect  */
#define ATU_STAGE_WARM    2   /* start z zapisanej konfiguracji (P3a)    */
#define ATU_STAGE_HIT     3   /* zapisana konfiguracja już >= RL_DONE    */
#define ATU_STAGE_2D      4   /* skan 2D + square + rect                 */

#define ATU_STAGE_MAX     4   /* 4 etapy: ory LsCp, ory CpLs, 2D x2      */

typedef struct {
    uint16_t rl;        /* wynik etapu (rl_db * 100)                    */
    uint32_t pomiary;   /* ile pomiarów zużył etap                      */
    uint8_t  cfg;       /* CONFIG_LSCP / CONFIG_CPLS                    */
    uint8_t  mode;      /* ATU_STAGE_*                                  */
} atu_stage_t;

/* Przebieg ostatniego strojenia — tylko do logu, algorytm tego nie czyta.
 * Tablica jest statyczna w atu_tune.cpp (nie w atu_result_t: powiększanie
 * struktury zwracanej przez wartość kosztowało flash na kopie).
 * Wskaźnik/indeks ważny do następnego wywołania atu_tune(). */
uint8_t atu_stage_count(void);
const atu_stage_t *atu_stage_get(uint8_t i);

typedef struct {
    atu_point_t  best;
    atu_status_t status;
    uint32_t     measurements;
} atu_result_t;

/* ---------------------- Mostek sprzętowy ------------------------------- */
/*
 * Wszystkie pola są wskaźnikami do funkcji, które ATU_500.ino
 * implementuje i wpina przez hw_init(). Dzięki temu atu_tune.cpp
 * nie zależy od Arduino.h ani od konkretnych pinów.
 */
typedef struct {
    /* Ustawia przekaźniki Ls/Cp. Zwraca false w razie błędu. */
    bool    (*set_relays)(uint8_t ls, uint8_t cp, uint8_t config);

    /* Próbkuje peak Vf i Vr (ADC). Wartości zapisuje przez wskaźniki.
     * Wywoływane przez algorytm po ustaleniu przekaźników. */
    void    (*sample_fwd_ref)(uint16_t *fwd, uint16_t *rev);

    /* Zamienia surowe ADC Vf/Vr na rl_db i SWR. Zwraca -1 przy braku sygnału. */
    int16_t (*read_rl)(uint16_t adc_fwd, uint16_t adc_rev,
                       float *rl_db, float *swr);

    /* true, jeśli moc forward < Max Tune Power. */
    bool    (*power_ok)(void);

    /* true, jeśli operator zażądał przerwania strojenia. */
    bool    (*abort_requested)(void);

    /* Blokujące opóźnienie w ms (>= 22 ms). */
    void    (*delay_ms)(uint16_t ms);
} atu_hw_t;

/* ---------------------- API główne ------------------------------------- */

/* Start "na ciepło" (P3a): zapisana konfiguracja Ls/Cp z EEPROM.
 * Gdy start == NULL, strojenie zaczyna się od 0,0 jak w oryginale K6JCA.
 * Start jest używany tylko dla etapu o zgodnej konfiguracji (config).
 *
 * force == true (długie TUNE) = strojenie wymuszone: oba configi
 * (LsCp i CpLs) są zawsze próbowane, a fallback 2D chodzi aż do progu
 * jakości ATU_RL_BEST (SWR ~1,1) zamiast ATU_RL_DONE (SWR 1,5).
 * force == false (krótkie TUNE) = dotychczasowa, szybka ścieżka. */
atu_result_t atu_tune(const atu_band_params_t *p, const atu_point_t *start,
                      bool force, const atu_hw_t *hw);

#endif /* ATU_TUNE_H_ */
