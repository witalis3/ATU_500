/*
 * atu_eeprom.h
 *
 *  Obsługa EEPROM dla ATU-500: ustawienia per bin częstotliwościowy.
 *  Trzy banki w binie to sloty anten (bank = numer anteny 0..2).
 */

#ifndef ATU_EEPROM_H_
#define ATU_EEPROM_H_

#include <stdint.h>
#include <stdbool.h>
#include "atu_tune.h"   /* atu_point_t */
/* Layout EEPROM w formacie bin-based (3 banki per bin).
 * Każdy wpis: 3 bajty. Adres (bin, bank) = bin*9 + bank*3.
 * Bank = slot anteny (0..2), nie kolejka FIFO.
 * Ls: pełne 8 bitów (Ind1..Ind8) — bit 7 = L8 = 8,8 uH (wlutowana 2026-11-16).
 *
 *   biny freq     : 0..100   (101 sztuk — patrz tabela BAND_BINS w .ino)
 *   biny Band Data: 101..111 (11 sztuk, per BAND_160..BAND_6)
 *   razem         : 112 × 9 = 1008 B
 */
#define TOTAL_FREQ_BINS   101
#define TOTAL_BAND_BINS   11
#define TOTAL_BINS       (TOTAL_FREQ_BINS + TOTAL_BAND_BINS)   /* 112 */

/* Ostatnio użyty bin per pasmo (1 bajt na pasmo BAND_160..BAND_6).
 * Adres: 1008 + band_idx. Wartość 0xFF = brak.
 * Aktualizowany także przy wczytaniu zapisanego banku (nie tylko po TUNE),
 * żeby po restarcie wrócić do binu, na którym faktycznie pracowaliśmy. */
#define ATU_LAST_BIN_BASE   1008
#define ATU_LAST_BIN_COUNT  11

/* Ostatnio zaakceptowany (zmierzony) bank per pasmo — 2 bity na pasmo.
 * Adres: 1021..1023 (3 B). Wartość 3 = brak/nieznany.
 * Dzięki temu po restarcie ATU od razu wczytuje slot właściwej anteny. */
#define ATU_LAST_BANK_BASE   1021
#define ATU_LAST_BANK_COUNT  11

int  eeprom_get_last_bin(uint8_t band_idx);
void eeprom_set_last_bin(uint8_t band_idx, int bin);
int  eeprom_get_last_bank(uint8_t band_idx);
void eeprom_set_last_bank(uint8_t band_idx, int bank);

/* ---------- API bin-based (3 sloty anten per bin) ---------- */

/* Odczyt wpisu z konkretnego banku (0..2) w danym binie.
 * Zwraca true, gdy wpis istnieje (config_byte = 0x80 lub 0x81). */
bool eeprom_bin_read(uint8_t bin, uint8_t bank, atu_point_t *pt);

/* Zapis wpisu do konkretnego slotu (banku) — nie przesuwa pozostałych. */
void eeprom_bin_write(uint8_t bin, uint8_t bank, const atu_point_t *pt);

/* Unieważnienie wpisu w danym banku (zapis 0xFF do config_byte). */
void eeprom_bin_invalidate(uint8_t bin, uint8_t bank);

#ifdef DEBUG
void  eeprom_dump_band(uint8_t band);
#endif

#endif /* ATU_EEPROM_H_ */
