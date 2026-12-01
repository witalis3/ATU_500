/*
 * relays_time_tests.ino
 *
 * Test rzeczywistych czasow zalaczania i zwalniania przekaznikow ATU_500.
 *
 * Po co: ATU_SETTLE_MS = 12 ms w ATU_500.ino zaklada, ze przekaźniki RM85
 * z dioda gaszaca dzialaja/zwalniaja w 8 ms (pomiar LA1010, 2026-11-28:
 * najdluzsze istotne zdarzenie 8,08 ms — NC zwiera cewke przy WYŁĄCZANIU).
 * Ten szkic pozwala zmierzyc je oscyloskopem na prawdziwym sprzecie.
 *
 * Dzialanie: po starcie wybrany w konfiguracji przekaznik (albo grupa
 * z TEST_RELAY_MASK) jest przelaczany prostokatem 10 Hz (50 ms ON /
 * 50 ms OFF). Wszystkie pozostale przekazniki sa wylaczone. Petla jest
 * nieblokujaca i pilnuje czasu przez micros(), wiec czestotliwosc nie
 * dryfuje od czasu wykonania I2C/Serial.
 *
 * Tryb grupowy sluzy do sprawdzenia, czy jednoczesne przelaczenie kilku
 * cewek (tak dziala set_relays()) nie wydluza czasow przez zapad 5 V.
 *
 * Jak mierzyc:
 *  - kanal 1 oscyloskopu: pin sterujacy — wyjscie ekspandera MCP23008
 *    (0x21 = cewki L1..L8, 0x20 = kondensatory C1..C8) albo SW_PIN = A1,
 *  - kanal 2: cewka przekaznika (napiecie na cewce / prad) albo styk,
 *  - czas zalaczenia  = od zbocza GPIO do zadzialania styku/cewki,
 *  - czas zwolnienia  = od zbocza GPIO do powrotu styku/cewki.
 *  Przy pomiarze samego styku warto powtorzyc test kilka razy — odbicia
 *  stykow i histereza mechaniczna daja rozrzut kilku ms.
 *
 * Uwaga: 10 Hz to 50 ms na kazdy stan. Jesli mierzony przekaznik ma czasy
 * zblizone do 50 ms (albo wieksze), zmniejsz TEST_FREQ_HZ, zeby zdazyl
 * ustalic sie miedzy zboczami.
 *
 * Uklad pinow jest ten sam co w ATU_500 (L_invert = 0): bit ustawiony
 * w rejestrze GPIO = przekaznik zalaczony.
 */

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_MCP23X08.h>

/* ---------------------- Identyfikatory przekaznikow --------------------- */

enum : uint8_t {
	RELAY_L1 = 0,
	RELAY_L2,
	RELAY_L3,
	RELAY_L4,
	RELAY_L5,
	RELAY_L6,
	RELAY_L7,
	RELAY_L8,
	RELAY_C1,
	RELAY_C2,
	RELAY_C3,
	RELAY_C4,
	RELAY_C5,
	RELAY_C6,
	RELAY_C7,
	RELAY_C8,
	RELAY_SW,
	RELAY_COUNT
};

/* ---------------------- KONFIGURACJA ----------------------------------- */

/* Testowany przekaznik (tryb pojedynczy):
 * RELAY_L1..RELAY_L8, RELAY_C1..RELAY_C8, RELAY_SW. */
#define TEST_RELAY        RELAY_C1

/* Maska przelaczania kilku przekaznikow NARAZ (0 = tryb pojedynczy).
 * Bity odpowiadaja identyfikatorom RELAY_*: 0..7 = L1..L8, 8..15 = C1..C8,
 * 16 = SW. Np. cztery cewki + SW:
 *   #define TEST_RELAY_MASK  ((1UL << RELAY_L1) | (1UL << RELAY_L2) | \
 *                             (1UL << RELAY_L3) | (1UL << RELAY_L4) | \
 *                             (1UL << RELAY_SW))
 * W trybie grupowym TEST_RELAY jest ignorowany. */
#define TEST_RELAY_MASK   0UL

/* Czestotliwosc przelaczania [Hz]. 10 Hz = okres 100 ms
 * (50 ms zalaczony / 50 ms wylaczony). */
#define TEST_FREQ_HZ      10

/* ---------------------- Stale sprzetowe (jak w ATU_500) ----------------- */

#define MCP_L_ADDR        0x21	/* cewki L1..L8 (bit 0 = L1) */
#define MCP_C_ADDR        0x20	/* kondensatory C1..C8 (bit 0 = C1) */

#ifndef SW_PIN
#define SW_PIN            A1	/* przelaczanie kondensatorow przod/tyl */
#endif

/* ---------------------- Kontrola konfiguracji --------------------------- */

static_assert((TEST_RELAY >= RELAY_L1) && (TEST_RELAY < RELAY_COUNT),
	"TEST_RELAY: wybierz RELAY_L1..RELAY_L8, RELAY_C1..RELAY_C8 albo RELAY_SW");
static_assert((TEST_RELAY_MASK & ~((1UL << RELAY_COUNT) - 1UL)) == 0UL,
	"TEST_RELAY_MASK: dozwolone tylko bity RELAY_L1..RELAY_SW");

#if (TEST_FREQ_HZ < 1) || (TEST_FREQ_HZ > 50)
#error "TEST_FREQ_HZ: dozwolony zakres 1..50 Hz (przekazniki nie lubia wiecej)"
#endif

#define TEST_HALF_US      (500000UL / TEST_FREQ_HZ)
#define START_DELAY_US    1000000UL	/* 1 s na uzbrojenie oscyloskopu */

/* ---------------------- Stan -------------------------------------------- */

Adafruit_MCP23X08 mcp_l;
Adafruit_MCP23X08 mcp_c;

static uint8_t relay_bits_l = 0;	/* zapamietany stan calego portu L */
static uint8_t relay_bits_c = 0;	/* zapamietany stan calego portu C */
static bool    relay_level  = false;
static uint32_t next_toggle_us;

/* Maska docelowa: pojedynczy TEST_RELAY albo cala grupa TEST_RELAY_MASK. */
static const uint32_t relay_mask =
	(TEST_RELAY_MASK != 0UL) ? TEST_RELAY_MASK : (1UL << TEST_RELAY);
static const uint8_t mask_l = (uint8_t)(relay_mask & 0xFFUL);
static const uint8_t mask_c = (uint8_t)((relay_mask >> 8) & 0xFFUL);
static const bool    mask_sw = ((relay_mask >> RELAY_SW) & 1UL) != 0;

/* ---------------------- Pomocnicze -------------------------------------- */

static void relay_write(bool on) {
	uint8_t l = on ? mask_l : 0;
	uint8_t c = on ? mask_c : 0;

	if (l != relay_bits_l) {
		mcp_l.writeGPIO(l);
		relay_bits_l = l;
	}
	if (c != relay_bits_c) {
		mcp_c.writeGPIO(c);
		relay_bits_c = c;
	}
	if (mask_sw)
		digitalWrite(SW_PIN, on ? HIGH : LOW);
}

static void print_relay_id(uint8_t id) {
	if (id <= RELAY_L8) {
		Serial.print(F("L"));
		Serial.print((int)id + 1);
	} else if (id <= RELAY_C8) {
		Serial.print(F("C"));
		Serial.print((int)id - (int)RELAY_C1 + 1);
	} else {
		Serial.print(F("SW"));
	}
}

static void print_relay_selection(void) {
	if (TEST_RELAY_MASK == 0UL) {
		print_relay_id(TEST_RELAY);
		return;
	}

	Serial.print(F("maska 0x"));
	Serial.print(relay_mask, HEX);
	Serial.print(F(" ["));
	bool first = true;
	for (uint8_t id = RELAY_L1; id < RELAY_COUNT; id++) {
		if (!(relay_mask & (1UL << id)))
			continue;
		if (!first)
			Serial.print(' ');
		first = false;
		print_relay_id(id);
	}
	Serial.print(']');
}

/* ---------------------- Setup / Loop ------------------------------------ */

void setup() {
	Serial.begin(115200);

	/* Wszystkie przekaźniki OFF, zanim zaczniemy cokolwiek przelaczac. */
	mcp_l.begin_I2C(MCP_L_ADDR);
	mcp_l.writeGPIO(0x00);
	for (int i = 0; i < 8; i++)
		mcp_l.pinMode(i, OUTPUT);

	mcp_c.begin_I2C(MCP_C_ADDR);
	mcp_c.writeGPIO(0x00);
	for (int i = 0; i < 8; i++)
		mcp_c.pinMode(i, OUTPUT);

	pinMode(SW_PIN, OUTPUT);
	digitalWrite(SW_PIN, LOW);

	relay_level = false;
	next_toggle_us = micros() + START_DELAY_US;

	Serial.print(F("relays_time_tests: "));
	print_relay_selection();
	Serial.print(F(", "));
	Serial.print(TEST_FREQ_HZ);
	Serial.println(F(" Hz (50% wypelnienia)"));
	Serial.print(F("MCP: L=0x"));
	Serial.print(MCP_L_ADDR, HEX);
	Serial.print(F(" C=0x"));
	Serial.println(MCP_C_ADDR, HEX);
}

void loop() {
	uint32_t now = micros();

	if ((int32_t)(now - next_toggle_us) >= 0) {
		relay_level = !relay_level;
		relay_write(relay_level);

		next_toggle_us += TEST_HALF_US;
		/* Nie nadrabiaj zaleglych zboczy po ewentualnym opoznieniu
		 * (np. dlugi I2C) — inaczej powstalaby seria szybkich
		 * przelaczen i pomiar nie bylby 10 Hz. */
		if ((int32_t)(now - next_toggle_us) >= 0)
			next_toggle_us = now + TEST_HALF_US;
	}
}
