/*
 * atu_eeprom.cpp
 *
 *  Implementacja FIFO 3-bankowego w EEPROM.
 *
 *  Layout: BAND_NUM × 3 banki × 4 bajty = 132 B.
 *  Adres (band, bank): band * 12 + bank * 4.
 *  Bank 0 = najnowszy, bank 2 = najstarszy.
 */

#include "atu_eeprom.h"
#include <EEPROM.h>
#include <Arduino.h>

#define ATU_EEPROM_VALID   0xA5
#define ATU_EEPROM_BANKS   3
#define ATU_BAND_NUM       11   /* 160..6m, zgodne z enum BAND_* w .ino */

typedef struct {
    uint8_t ls;
    uint8_t cp;
    uint8_t config;
    uint8_t valid;
} atu_eeprom_entry_t;

static int eeprom_addr(uint8_t band, uint8_t bank)
{
    return (int)band * ATU_EEPROM_BANKS * sizeof(atu_eeprom_entry_t)
         + (int)bank * sizeof(atu_eeprom_entry_t);
}

static bool eeprom_read(uint8_t band, uint8_t bank, atu_eeprom_entry_t *e)
{
    if (band >= ATU_BAND_NUM || bank >= ATU_EEPROM_BANKS) return false;
    EEPROM.get(eeprom_addr(band, bank), *e);
    return (e->valid == ATU_EEPROM_VALID);
}

static void eeprom_write_entry(uint8_t band, uint8_t bank,
                               const atu_eeprom_entry_t *e)
{
    if (band >= ATU_BAND_NUM || bank >= ATU_EEPROM_BANKS) return;
    EEPROM.put(eeprom_addr(band, bank), *e);
}

void eeprom_begin(void)
{
    /* Nic do roboty — miejsce na przyszłe wersjonowanie. */
}

bool eeprom_load_bank(uint8_t band, uint8_t bank, atu_point_t *pt)
{
    atu_eeprom_entry_t e;
    if (!eeprom_read(band, bank, &e)) return false;

    pt->ls     = e.ls;
    pt->cp     = e.cp;
    pt->config = e.config;
    pt->rl     = 0;
    return true;
}

bool eeprom_load(uint8_t band, atu_point_t *pt)
{
    return eeprom_load_bank(band, 0, pt);
}

void eeprom_save(uint8_t band, const atu_point_t *pt)
{
    if (band >= ATU_BAND_NUM) return;

    atu_eeprom_entry_t b0, b1;
    bool v0 = eeprom_read(band, 0, &b0);
    bool v1 = eeprom_read(band, 1, &b1);

    /* Dirty check — identyczny wpis już w banku 0. */
    if (v0 && b0.ls == pt->ls && b0.cp == pt->cp && b0.config == pt->config) {
        return;
    }

    /* FIFO: bank1 → bank2 */
    if (v1) {
        eeprom_write_entry(band, 2, &b1);
    } else {
        atu_eeprom_entry_t empty = { 0xFF, 0xFF, 0xFF, 0xFF };
        eeprom_write_entry(band, 2, &empty);
    }

    /* FIFO: bank0 → bank1 */
    if (v0) {
        eeprom_write_entry(band, 1, &b0);
    } else {
        atu_eeprom_entry_t empty = { 0xFF, 0xFF, 0xFF, 0xFF };
        eeprom_write_entry(band, 1, &empty);
    }

    /* Nowy wpis → bank0 */
    atu_eeprom_entry_t newent;
    newent.ls     = pt->ls;
    newent.cp     = pt->cp;
    newent.config = pt->config;
    newent.valid  = ATU_EEPROM_VALID;
    eeprom_write_entry(band, 0, &newent);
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
