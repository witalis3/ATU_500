#!/usr/bin/env bash
# build.sh — kompilacja ATU_500 bez Sloebera (Linux / WSL Ubuntu)
#
# Uzycie:
#   ./build.sh                 # kompilacja przyrostowa + hex/eep + rozmiar
#   ./build.sh --clean         # pelny rebuild od zera (usuwa build/)
#   ./build.sh --upload        # (opcjonalnie) kompilacja + wgranie ISP z WSL
#   ./build.sh --upload -p /dev/ttyACM0
#
# Artefakty ida do build/ — Release/ zostaje dla Sloebera (Windows, przez U:).
#
# Toolchain: arduino-cli + rdzen arduino:avr@1.8.6 (avr-gcc 7.3.0-atmel3.6.1,
# ten sam, ktorego uzywal Sloeber — dzieki temu rozmiary sa porownywalne).
#
# WGRYWANIE — glowna droga to AVRDUDESS w Windows: plik build/ATU_500.hex,
# MCU ATmega328P, programator STK500/STK500v2 na COM Programming Port Pololu,
# "Disable flash erase" WYLACZONE. --upload to wariant OPCJONALNY — tylko gdy
# programator jest przypiety do WSL (usbipd-win + regula udev, patrz nizej).
#
# W kosci nie ma bootloadera (ATmega328P wlutowana w PCB, bez modulu Nano
# i bez CH340), wiec wgrywanie WYLACZNIE przez ISP — -c arduino nie zadziala.
# Nie uzywamy -D: przy ISP chip erase jest konieczny; EEPROM chroni EESAVE
# (hfuse 0xD6), wiec zapisane strojenia ATU przezywaja wgranie.
# Gdy Pololu jest w WSL: regula udev tools/99-atu500-pololu.rules daje stale
# nazwy /dev/atu-isp i /dev/atu-ttl + MODE=0666; bez niej skrypt szuka
# /dev/ttyACM* i bierze najnizszy numer interfejsu.

set -euo pipefail

FQBN="arduino:avr:nano:cpu=atmega328"
PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# Osobny katalog niz Release/ — tam buduje Sloeber (Windows, przez U:),
# wiec oba narzedzia nie nadpisuja sobie obiektow ani makefile'a.
BUILD_DIR="$PROJECT_DIR/build"
ELF="$BUILD_DIR/ATU_500.ino.elf"
HEX="$BUILD_DIR/ATU_500.hex"
EEP="$BUILD_DIR/ATU_500.eep"

CLEAN=0
UPLOAD=0
PORT=""

while [ $# -gt 0 ]; do
	case "$1" in
		--clean|-c)  CLEAN=1 ;;
		--upload|-u) UPLOAD=1 ;;
		-p|--port)   shift; PORT="${1:-}" ;;
		-h|--help)   sed -n '2,26p' "$0"; exit 0 ;;
		*) echo "Nieznana opcja: $1 (uzyj --help)" >&2; exit 2 ;;
	esac
	shift
done

# arduino-cli: PATH albo instalacja uzytkownika
if ! command -v arduino-cli >/dev/null 2>&1; then
	export PATH="$HOME/.local/bin:$PATH"
fi
if ! command -v arduino-cli >/dev/null 2>&1; then
	echo "Brak arduino-cli. Instalacja:" >&2
	echo "  curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | sh" >&2
	exit 1
fi

# Katalogi narzedzi z rdzenia arduino:avr (avr-gcc, avrdude)
DATA_DIR="$(arduino-cli config get directories.data 2>/dev/null || echo "$HOME/.arduino15")"
AVR_GCC_BIN="$(find "$DATA_DIR/packages/arduino/tools/avr-gcc" -maxdepth 2 -name bin -type d 2>/dev/null | head -1)"
AVRDUDE_DIR="$(find "$DATA_DIR/packages/arduino/tools/avrdude" -maxdepth 1 -mindepth 1 -type d 2>/dev/null | head -1)"

if [ -z "$AVR_GCC_BIN" ]; then
	echo "Brak avr-gcc. Instalacja rdzenia:" >&2
	echo "  arduino-cli core install arduino:avr@1.8.6" >&2
	exit 1
fi

if [ "$CLEAN" = "1" ]; then
	echo "Czyszczenie $BUILD_DIR ..."
	rm -rf "$BUILD_DIR"
fi

echo "Kompilacja ($FQBN) ..."
arduino-cli compile --fqbn "$FQBN" --warnings none --build-path "$BUILD_DIR" "$PROJECT_DIR"

# arduino-cli tworzy .elf i .hex; EEP (pusty obraz) robimy sami, tak jak Arduino.
echo "Generowanie HEX/EEP ..."
"$AVR_GCC_BIN/avr-objcopy" -O ihex -R .eeprom "$ELF" "$HEX"
"$AVR_GCC_BIN/avr-objcopy" -O ihex -j .eeprom --set-section-flags=.eeprom=alloc,load \
	--change-section-lma .eeprom=0 --no-change-warnings "$ELF" "$EEP" 2>/dev/null || true

echo
"$AVR_GCC_BIN/avr-size" -C --mcu=atmega328p "$ELF"

if [ "$UPLOAD" = "1" ]; then
	if [ -z "$AVRDUDE_DIR" ]; then
		echo "Brak avrdude z rdzenia arduino:avr (arduino-cli core install arduino:avr@1.8.6)" >&2
		exit 1
	fi

	if [ -z "$PORT" ]; then
		# Stala nazwa z reguly udev (tools/99-atu500-pololu.rules) — najpewniejsza.
		if [ -e /dev/atu-isp ]; then
			PORT=/dev/atu-isp
		fi
	fi

	if [ -z "$PORT" ]; then
		# Programator Pololu wystawia dwa interfejsy CDC: Programming Port
		# (ISP) i TTL Serial Port (UART plytki). Bierzemy Programming.
		# WSL ma okrojony udev: ID_MODEL jest ten sam dla obu portow
		# ("Pololu_USB_AVR_Programmer_v2.1"), wiec rozpoznajemy po numerze
		# interfejsu USB — Programming Port to para 0/1 (najnizszy numer),
		# TTL Serial to 2/3. Sprawdzone 2026-11-15: ACM0=01, ACM1=03.
		BEST_IF=999
		CANDIDATES=0
		for dev in /dev/ttyACM*; do
			[ -e "$dev" ] || continue
			CANDIDATES=$((CANDIDATES + 1))
			base="$(basename "$dev")"
			label="$(udevadm info -q property -n "$dev" 2>/dev/null | sed -n 's/^ID_MODEL=//p')"
			label="$label $(cat "/sys/class/tty/$base/device/interface" 2>/dev/null || true)"
			if_num="$(cat "/sys/class/tty/$base/device/bInterfaceNumber" 2>/dev/null || true)"
			if_num=$((16#${if_num:-ff}))
			if echo "$label" | grep -qi 'programming'; then
				PORT="$dev"
				break
			fi
			if [ "$if_num" -lt "$BEST_IF" ]; then
				BEST_IF="$if_num"
				PORT_FALLBACK="$dev"
			fi
		done
		if [ -z "$PORT" ] && [ "$CANDIDATES" -gt 1 ]; then
			echo "Uwaga: nie rozpoznano interfejsu Programming po nazwie — biore" >&2
			echo "       $PORT_FALLBACK (najnizszy numer interfejsu USB)." >&2
			echo "       Jesli avrdude nie odpowie, podaj -p recznie." >&2
		fi
		[ -z "$PORT" ] && PORT="${PORT_FALLBACK:-}"
	fi

	if [ -z "$PORT" ]; then
		echo "Nie znaleziono programatora (/dev/ttyACM*)." >&2
		echo "Glowna droga wgrywania to AVRDUDESS w Windows (build/ATU_500.hex);" >&2
		echo "--upload to wariant awaryjny, gdy Pololu jest przypiety do WSL." >&2
		echo "W WSL przypnij port z Windows (PowerShell jako Administrator):" >&2
		echo "  usbipd list                                  # BUSID programatora" >&2
		echo "  usbipd bind --busid 6-4                      # raz, wymaga admina" >&2
		echo "  usbipd attach --wsl --busid 6-4              # Programming Port" >&2
		echo "albo podaj port recznie: ./build.sh --upload -p /dev/ttyACM0" >&2
		exit 1
	fi

	echo
	echo "Wgrywanie na $PORT (ISP, Pololu/STK500v2, wariant awaryjny, bez -D) ..."
	# Regula udev (MODE=0666) zalatwia to na stale; grupa dialout tylko jako
	# alternatywa, bo sesja agenta startuje przed usermod i jej nie ma.
	if [ ! -w "$PORT" ]; then
		echo "Brak uprawnien do $PORT." >&2
		echo "  grupa dialout w /etc/group: $(getent group dialout)" >&2
		echo "  grupy w tej sesji:          $(id -nG)" >&2
		echo "Najprosciej — regula udev (stale MODE=0666, bez chmod):" >&2
		echo "  sudo cp tools/99-atu500-pololu.rules /etc/udev/rules.d/" >&2
		echo "  sudo udevadm control --reload-rules" >&2
		echo "  sudo udevadm trigger --action=add --subsystem-match=tty" >&2
		echo "Albo nowe logowanie (su - $USER) / tymczasowo sudo chmod a+rw $PORT" >&2
		exit 1
	fi
	# Bez -D: przy ISP wymagany jest chip erase (flash programuje sie tylko 1->0).
	# EEPROM chroni EESAVE w hfuse, wiec zapisane strojenia ATU zostaja.
	"$AVRDUDE_DIR/bin/avrdude" -C "$AVRDUDE_DIR/etc/avrdude.conf" -v \
		-p atmega328p -c stk500v2 -P "$PORT" -b 115200 \
		-U "flash:w:$HEX:i"
	echo "Wgrano pomyslnie."
fi
