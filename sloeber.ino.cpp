#ifdef __IN_ECLIPSE__
//This is a automatic generated file
//Please do not modify this file
//If you touch this file your change will be overwritten during the next build
//This file has been generated on 2026-10-02 16:24:15

#include "Arduino.h"
#include "Arduino.h"
#include "ATU_500.h"
#include <EEPROM.h>
#include "LiquidCrystal_I2C.h"
extern LiquidCrystal_I2C lcd;
#include <Adafruit_MCP23X08.h>
extern Adafruit_MCP23X08 mcp_c;
extern Adafruit_MCP23X08 mcp_l;
#include "Bounce2.h"

float adc_to_v_rf_lut(uint16_t adc) ;
bool set_relays(uint8_t ls, uint8_t cp, uint8_t config) ;
void sample_fwd_ref(uint16_t *fwd, uint16_t *rev) ;
int16_t read_rl(uint16_t adc_fwd_in, uint16_t adc_rev_in,                 float *rl_db_out, float *swr_out) ;
bool abort_requested(void) ;
void delay_ms(uint16_t ms) ;
bool power_ok(void) ;
void hw_init(void) ;
bool eeprom_load(byte band, atu_point_t *pt) ;
void eeprom_save(byte band, const atu_point_t *pt) ;
void setup() ;
void loop() ;
void set_sw(byte SW_in) ;
void update_rel(void) ;
void update_LCD(void) ;
void show_pwr(int Power, int SWR_in) ;
byte readBandDataPort(void) ;
void lcd_prep() ;
void led_wr_str(uint8_t row, uint8_t col, char *lan, uint8_t len) ;

#include "ATU_500.ino"


#endif
