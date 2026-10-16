/*
 * ATU_500.h
 *
 *  Piny sprzętowe, stałe czasowe oraz deklaracje funkcji publicznych
 *  zdefiniowanych w ATU_500.ino (UI, mostki sprzętowe, helpery).
 *
 *  Typy algorytmu ATU pochodzą z atu_tune.h.
 */
#define DEBUG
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
//#define CONFIG_0			1	// konfiguracja LsCp ("The algorithm starts in the LsCp")

/* ---------------------- Stałe czasowe ---------------------------------- */

#define PK_PWR_LOOPS      8    // ilość pętli do pomiaru wartości szczytowej mocy
#define CZAS_22MS         22
#define CZAS_250MS        250

/* ---------------------- Funkcje publiczne ------------------------------ */

/* UI / sterowanie */
void  update_LCD(void);
void  set_sw(byte sw);
void  update_rel(void);
void  show_pwr(void);
byte  readBandDataPort(void);
void  led_wr_str(uint8_t row, uint8_t col, char *lan, uint8_t len);
void set_relays_bypass(void);
//static void update_leds(float swr, bool has_rf);
void update_leds(float swr, bool has_rf);

/* Inicjalizacja mostka sprzętowego dla atu_tune() */
void  hw_init(void);

#endif /* ATU_500_H_ */
