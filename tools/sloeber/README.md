# tools/sloeber — konfiguracja indeksera CDT dla Sloebera

Sloeber (Eclipse CDT) jest w tym projekcie **tylko przeglądarką kodu**; buduje
wyłącznie `./build.sh`. Żeby podglądanie nie zasypywało fałszywymi błędami,
projekt potrzebuje ścieżek wbudowanych avr-gcc w indekserze.

## Objaw, który to naprawia

```
Method 'print' could not be resolved        (w linii lcd.print(buf); )
```
i ~200 pokrewnych, wszystkie na `.print` / `.println`.

Powód: `Print.h` z core zaczyna się od `#include <inttypes.h>` i
`#include <stdio.h>`. Projekt nigdy nie jest budowany w Sloeberze, więc
`Release/` i `makefile` nie istnieją, a provider `Arduino Compiler Settings`
(`${COMMAND} -E -P -v -dD ...`) nie ma skąd wziąć komendy kompilatora. Bez
ścieżek avr-gcc te nagłówki nie są znajdowane, klasa `Print` nie powstaje
w indeksie, a `Print` jest bazą dla `LiquidCrystal_I2C` **oraz**
`Stream → HardwareSerial` — stąd błąd przy każdym `lcd.print()` i `Serial.print()`.
`./build.sh` kompiluje poprawnie, bo `arduino-cli` dokłada te ścieżki sam.

## Co jest w pliku

`language.settings.xml` (kopia `.settings/language.settings.xml`, który jest
w `.gitignore` i bywa przepisywany przez Sloebera):

- `entry kind="includePath"` — trzy katalogi avr-gcc 7.3.0 z pakietu Sloebera:
  `avr/include`, `lib/gcc/avr/7.3.0/include`, `lib/gcc/avr/7.3.0/include-fixed`,
- `entry kind="macro"` — `F_CPU=16000000L`, `ARDUINO=10806`,
  `ARDUINO_ARCH_AVR`, `ARDUINO_AVR_NANO`, `__AVR_ATmega328P__`,
  `__IN_ECLIPSE__` (bez tego ostatniego indekser pomija ciało
  `sloeber.ino.cpp`, które jest pod `#ifdef __IN_ECLIPSE__`),
- provider `Arduino Compiler Settings` z **literalną** ścieżką do
  `avr-g++.exe` zamiast `${COMMAND}` — dzięki temu działa bez builda.

## Przywrócenie po resecie workspace'u / nadpisaniu przez Sloebera

Zamknij Sloebera, potem:

```bash
cp tools/sloeber/language.settings.xml .settings/language.settings.xml
```

Otwórz projekt i sprawdź: `Properties → C/C++ General → Preprocessor Include
Paths, Macros etc. → Entries` powinno pokazywać trzy ścieżki avr-gcc.
Następnie `Project → C/C++ Index → Rebuild`.

Weryfikacja: `Problems` z filtrem C/C++ jest pusty, a `F3` na `lcd.print`
prowadzi do `Print.h` w core.

## Gdyby ścieżki avr-gcc się zmieniły

Sprawdź, co jest w danym pakiecie (`D:` = dysk Sloebera):

```bash
ls /mnt/d/Sloeber443/arduinoPlugin/packages/arduino/tools/avr-gcc/
```

i podmień `7.3.0-atmel3.6.1-arduino7` w trzech `entry` + w `parameter`
providera. Sam build (`build.sh`) tego pliku nie używa.
