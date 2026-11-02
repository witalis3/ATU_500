#include "atu_eeprom.h"
#include <EEPROM.h>
#include <Arduino.h>

/* =========================================================================
 *  EEPROM — FIFO 3-bankowe per bin częstotliwościowy.
 *
 *  Layout:
 *    TOTAL_BINS × 3 banki × 3 bajty = 102 × 9 = 918 B
 *    Adres (bin, bank): bin * 9 + bank * 3
 *
 *  Format wpisu (3 bajty):
 *    byte 0: config_byte = 0x80 | config  (bit 7 = valid)
 *    byte 1: ls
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

static bool eeprom_bin_read(uint8_t bin, uint8_t bank, atu_point_t *pt)
{
    if (bin >= TOTAL_BINS || bank >= 3) return false;
    int addr = eeprom_bin_addr(bin, bank);
    uint8_t cfg = EEPROM.read(addr);
    if (cfg != 0x80 && cfg != 0x81) return false;
    pt->config = cfg & 0x01;
    pt->ls     = EEPROM.read(addr + 1);
    pt->cp     = EEPROM.read(addr + 2);
    pt->rl     = 0;
    return true;
}

static void eeprom_bin_write(uint8_t bin, uint8_t bank, const atu_point_t *pt)
{
    if (bin >= TOTAL_BINS || bank >= 3) return;
    int addr = eeprom_bin_addr(bin, bank);
    EEPROM.update(addr,     0x80 | (pt->config & 0x01));
    EEPROM.update(addr + 1, pt->ls);
    EEPROM.update(addr + 2, pt->cp);
}

static void eeprom_bin_invalidate(uint8_t bin, uint8_t bank)
{
    if (bin >= TOTAL_BINS || bank >= 3) return;
    int addr = eeprom_bin_addr(bin, bank);
    EEPROM.update(addr, 0xFF);
}

/* Zapis FIFO: bank1 → bank2, bank0 → bank1, nowy → bank0. */
void eeprom_save_bin(uint8_t bin, const atu_point_t *pt)
{
    if (bin >= TOTAL_BINS) return;

    atu_point_t b0, b1;
    bool v0 = eeprom_bin_read(bin, 0, &b0);
    bool v1 = eeprom_bin_read(bin, 1, &b1);

    /* Dirty check — identyczny wpis już w banku 0? */
    if (v0 && b0.ls == pt->ls && b0.cp == pt->cp && b0.config == pt->config)
        return;

    if (v1) eeprom_bin_write(bin, 2, &b1); else eeprom_bin_invalidate(bin, 2);
    if (v0) eeprom_bin_write(bin, 1, &b0); else eeprom_bin_invalidate(bin, 1);
    eeprom_bin_write(bin, 0, pt);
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
