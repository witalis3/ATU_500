#include "atu_eeprom.h"
#include <EEPROM.h>
#include <Arduino.h>

/* =========================================================================
 *  EEPROM — 3 banki (sloty anten) per bin częstotliwościowy.
 *
 *  Layout:
 *    TOTAL_BINS × 3 banki × 3 bajty = 112 × 9 = 1008 B
 *    Adres (bin, bank): bin * 9 + bank * 3
 *
 *  Format wpisu (3 bajty):
 *    byte 0: config_byte = 0x80 | config  (bit 7 = valid)
 *    byte 1: ls  (bit 7 zawsze 0 — przekaźnik BEZ cewki)
 *    byte 2: cp
 *
 *  Wpis ważny, gdy config_byte ∈ {0x80, 0x81}.
 *  Świeży EEPROM (0xFF) → nieważny.
 *  Stary format (4-bajtowy band-based) → również nieważny.
 * ========================================================================= */

static int eeprom_bin_addr(uint8_t bin, uint8_t bank)
{
    return (int)bin * 9 + (int)bank * 3;
}

bool eeprom_bin_read(uint8_t bin, uint8_t bank, atu_point_t *pt)
{
    if (bin >= TOTAL_BINS || bank >= 3) return false;
    int addr = eeprom_bin_addr(bin, bank);
    uint8_t cfg = EEPROM.read(addr);
    if (cfg != 0x80 && cfg != 0x81) return false;
    pt->config = cfg & 0x01;
    /* Bit 7 Ls = przekaźnik bez cewki (drut) — normalizujemy przy odczycie,
     * żeby stare wpisy zachowywały się jak zapisane z bitem 0. */
    pt->ls     = EEPROM.read(addr + 1) & 0x7F;
    pt->cp     = EEPROM.read(addr + 2);
    pt->rl     = 0;
    return true;
}

void eeprom_bin_write(uint8_t bin, uint8_t bank, const atu_point_t *pt)
{
    if (bin >= TOTAL_BINS || bank >= 3) return;
    int addr = eeprom_bin_addr(bin, bank);
    EEPROM.update(addr,     0x80 | (pt->config & 0x01));
    /* Bit 7 Ls nie ma cewki — zapisujemy zawsze 0 (czysto w EEPROM). */
    EEPROM.update(addr + 1, pt->ls & 0x7F);
    EEPROM.update(addr + 2, pt->cp);
}

void eeprom_bin_invalidate(uint8_t bin, uint8_t bank)
{
    if (bin >= TOTAL_BINS || bank >= 3) return;
    int addr = eeprom_bin_addr(bin, bank);
    EEPROM.update(addr, 0xFF);
}

int eeprom_get_last_bin(uint8_t band_idx)
{
    if (band_idx >= ATU_LAST_BIN_COUNT) return -1;
    uint8_t v = EEPROM.read(ATU_LAST_BIN_BASE + band_idx);
    if (v >= TOTAL_BINS) return -1;   /* 0xFF lub niepoprawne */
    return (int)v;
}

void eeprom_set_last_bin(uint8_t band_idx, int bin)
{
    if (band_idx >= ATU_LAST_BIN_COUNT) return;
    if (bin < 0 || bin >= TOTAL_BINS) return;
    /* EEPROM.update pisze tylko, gdy wartość się zmienia —
     * chroni przed zużyciem przy częstych zmianach pasma. */
    EEPROM.update(ATU_LAST_BIN_BASE + band_idx, (uint8_t)bin);
}

/* Ostatnio zaakceptowany bank (slot anteny) per pasmo — 2 bity na pasmo.
 * 3 = brak/nieznany. Zapis przez EEPROM.update: tylko przy zmianie. */
int eeprom_get_last_bank(uint8_t band_idx)
{
    if (band_idx >= ATU_LAST_BANK_COUNT) return -1;
    uint8_t bit  = (uint8_t)(band_idx * 2);
    uint8_t v    = EEPROM.read(ATU_LAST_BANK_BASE + (bit >> 3));
    uint8_t bank = (v >> (bit & 7)) & 0x03;
    return (bank == 3) ? -1 : (int)bank;
}

void eeprom_set_last_bank(uint8_t band_idx, int bank)
{
    if (band_idx >= ATU_LAST_BANK_COUNT) return;
    if (bank < 0 || bank > 2) return;
    uint8_t bit   = (uint8_t)(band_idx * 2);
    int     addr  = ATU_LAST_BANK_BASE + (bit >> 3);
    uint8_t shift = bit & 7;
    uint8_t v     = EEPROM.read(addr);
    v = (v & ~(0x03 << shift)) | ((uint8_t)bank << shift);
    EEPROM.update(addr, v);
}

#ifdef DEBUG
void eeprom_dump_band(uint8_t band)
{
    Serial.print("EEPROM band ");
    Serial.print(band);
    Serial.println(":");
    for (uint8_t b = 0; b < ATU_EEPROM_BANKS; b++) {
        atu_eeprom_entry_t e;
        bool v = eeprom_read(band, b, &e);
        Serial.print("  bank ");
        Serial.print(b);
        if (v) {
            Serial.print(": Ls=");
            Serial.print(e.ls);
            Serial.print(" Cp=");
            Serial.print(e.cp);
            Serial.print(" cfg=");
            Serial.println(e.config);
        } else {
            Serial.println(": (brak)");
        }
    }
}
#endif
