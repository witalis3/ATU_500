/*
 * atu_eeprom.h
 *
 *  Obsługa EEPROM dla ATU-500: ustawienia per pasmo, FIFO 3-bankowe.
 */

#ifndef ATU_EEPROM_H_
#define ATU_EEPROM_H_

#include <stdint.h>
#include <stdbool.h>
#include "atu_tune.h"   /* atu_point_t */

/* Inicjalizacja — nic do zrobienia na razie, ale na przyszłość. */
void  eeprom_begin(void);

/* Odczyt najnowszego ustawienia (bank 0) dla danego pasma. */
bool  eeprom_load(uint8_t band, atu_point_t *pt);

/* Zapis ustawienia w trybie FIFO 3-bankowym. */
void  eeprom_save(uint8_t band, const atu_point_t *pt);
/* Odczyt ustawienia z konkretnego banku (0..2). */
bool  eeprom_load_bank(uint8_t band, uint8_t bank, atu_point_t *pt);

#ifdef DEBUG
void  eeprom_dump_band(uint8_t band);
#endif

#endif /* ATU_EEPROM_H_ */
