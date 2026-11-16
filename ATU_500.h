/*
 * ATU_500.h
 *
 *  Piny sprzętowe, stałe czasowe oraz deklaracje funkcji publicznych
 *  zdefiniowanych w ATU_500.ino (UI, mostki sprzętowe, helpery).
 *
 *  Typy algorytmu ATU pochodzą z atu_tune.h.
 */
#ifndef ATU_500_H_
#define ATU_500_H_

#include <Arduino.h>
#include <stdint.h>
#include <stdbool.h>

#include "atu_tune.h"
#include "atu_eeprom.h"

/* ---------------------- Piny sprzętowe --------------------------------- */

#define TUNE_BUTTON_PIN   7    // przycisk TUNE
#define AUTO_BUTTON_PIN   5    // przycisk trybu AUTO
#define BYPASS_BUTTON_PIN 6    // przycisk włączenia ominięcia skrzynki ATU
#define FWD_PIN           A7   // wejście ADC do pomiaru fali padającej
#define REF_PIN           A6   // wejście ADC do pomiaru fali odbitej
#define SW_PIN            A1   // przełączanie kondensatorów przód/tył IN/OUT
#define BAND0_PIN         8
#define BAND1_PIN         2
#define BAND2_PIN         3
#define BAND3_PIN         4
#define GREEN_LED_PIN     9    // zielona LED: SWR < 1.5
#define RED_LED_PIN      10    // czerwona LED: SWR > 3.0

/* ---------------------- Stałe czasowe ---------------------------------- */

#define PK_PWR_LOOPS      8    // ilość pętli do pomiaru wartości szczytowej mocy
#define CZAS_22MS         22
#define CZAS_250MS        250

#define TUNE_REQUEST_PIN  11   // sygnał do PA (HIGH = włącz tłumik 6 dB)
#define TX_DETECT_MIN_W   0.2f   // próg detekcji TX (dla auto-load)
/* ---------------------- Funkcje publiczne ------------------------------ */

/* UI / sterowanie */
void  update_LCD(void);
void  set_sw(byte sw);
void  update_rel(void);
void  show_pwr(void);
byte  readBandDataPort(void);
void  led_wr_str(uint8_t row, uint8_t col, char *lan, uint8_t len);
void set_relays_bypass(void);
/* update_leds() jest funkcją wewnętrzną .ino — prototyp leży w ATU_500.ino,
 * nie tutaj. Jako `static` w nagłówku dawał w indekserze Sloebera
 * "call of overloaded 'update_leds(float, bool)' is ambiguous". */

/* Inicjalizacja mostka sprzętowego dla atu_tune() */
void  hw_init(void);

/* Wynik przeglądu banków w binie — używany przez try_stored_banks()
 * i wybór slotu przy pełnym strojeniu. Musi być w nagłówku: Sloeber
 * wstawia wygenerowane prototypy funkcji przed ciałem .ino, więc typedef
 * zdefiniowany w .ino byłby tam jeszcze nieznany. */
typedef struct {
    bool   any;         /* co najmniej jeden zmierzony bank */
    int8_t best_bank;   /* najlepszy zmierzony bank, -1 = brak */
    int8_t worst_bank;  /* najgorszy zmierzony bank, -1 = brak */
    int8_t empty_bank;  /* pierwszy pusty slot, -1 = brak */
} bank_search_t;

#endif /* ATU_500_H_ */
