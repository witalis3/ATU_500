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

atu_result_t atu_tune(const atu_band_params_t *p, const atu_hw_t *hw);

#endif /* ATU_TUNE_H_ */
