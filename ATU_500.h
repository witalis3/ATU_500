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

#include <Arduino.h>     /* dla byte */
#include <stdint.h>
#include <stdbool.h>

#include "atu_tune.h"

/* ---------------------- Piny sprzętowe --------------------------------- */
#define DEBUG
#define TUNE_BUTTON_PIN   7    // przycisk TUNE
#define AUTO_BUTTON_PIN		5	// przycisk trybu AUTO
#define BYPASS_BUTTON_PIN	6	// przycisk włączenia ominięcia skrzynki ATU: kondensatory odłączone, cewki zwarte -> wszystkie przekaźniki wyłączone
#define FWD_PIN           A7   // wejście ADC do pomiaru fali padającej
#define REF_PIN           A6   // wejście ADC do pomiaru fali odbitej
#define SW_PIN            A1   // przełączanie kondensatorów przód/tył IN/OUT
#define BAND0_PIN         8
#define BAND1_PIN         2
#define BAND2_PIN         3
#define BAND3_PIN         4

/* ---------------------- Stałe czasowe ---------------------------------- */

#define PK_PWR_LOOPS      8    // ilość pętli do pomiaru wartości szczytowej mocy
#define CZAS_22MS         22
#define CZAS_250MS        250

/* ---------------------- Funkcje publiczne ------------------------------ */

/* UI / sterowanie */
void  update_LCD(void);          // ToDo: implementacja
void  set_sw(byte sw);
void  update_rel(void);
void  show_pwr(int Power, int SWR);
byte  readBandDataPort(void);
void lcd_prep();
void led_wr_str(byte row, byte col, char * lan, byte len);

/* Inicjalizacja mostka sprzętowego dla atu_tune() */
void  hw_init(void);

#endif /* ATU_500_H_ */
