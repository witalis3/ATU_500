#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
eep_dump.py — analiza zrzutu EEPROM ATU-500 (2.0).
Obsluguje dwa formaty:
  - surowy binarny (1024 B)
  - Intel HEX (tekstowy, jak avrdude -U eeprom:r:plik.hex:i)

Layout 2.0:
  0..1007   112 binow x 3 banki x 3 B (cfg/Ls/Cp); adres = bin*9 + bank*3
  1008..1018 last_bin per pasmo (BAND_160..BAND_6), 0xFF = brak
  1019..1020 bootcount (uint16, little-endian)
  1021..1023 last_bank per pasmo (2 bity/pasmo, 3 = brak)

Bank = slot anteny (0/1/2), NIE historia FIFO.

Uzycie:
    python eep_dump.py zrzut.eep
    python eep_dump.py zrzut.eep -o raport.txt
"""

import argparse
import sys
from datetime import datetime

# ─── Layout EEPROM ─────────────────────────────────────────────────────────
TOTAL_FREQ_BINS = 101
TOTAL_BAND_BINS = 11
TOTAL_BINS      = TOTAL_FREQ_BINS + TOTAL_BAND_BINS   # 112
LAST_BIN_BASE   = 1008
LAST_BIN_COUNT  = 11
BOOTCOUNT_ADDR  = 1019
LAST_BANK_BASE  = 1021
LAST_BANK_COUNT = 11

BAND_BINS = [
    ("160m", 1800000,  20000, 10,  0),
    ("80m",  3500000,  20000, 16, 10),
    ("60m",  5351500,  15000,  1, 26),
    ("40m",  6995000,  25000,  9, 27),
    ("30m", 10095000,  30000,  2, 36),
    ("20m", 13955000,  50000,  7, 38),
    ("17m", 18063000,  34000,  4, 45),
    ("15m", 20995000,  50000,  9, 49),
    ("12m", 24885000,  55000,  2, 58),
    ("10m", 27995000,  56000, 31, 60),
    ("6m",  49995000, 200000, 10, 91),
]

CAP_PF = [10, 22, 44, 94, 200, 440, 940, 1820]
IND_NH = [50, 100, 220, 450, 1000, 2200, 4400]

# ─── Wczytywanie plikow ────────────────────────────────────────────────────
def is_intel_hex(data: bytes) -> bool:
    """Sprawdza, czy plik wyglada na Intel HEX (zaczyna sie od ':' i ma '\\n')."""
    if not data: return False
    if data[0:1] != b':': return False
    return b'\n' in data[:256]

def parse_intel_hex(text: str, size: int = 1024) -> bytes:
    """Parsuje Intel HEX do surowych bajtow o dlugosci `size`."""
    out = bytearray([0xFF] * size)
    for line in text.splitlines():
        line = line.strip()
        if not line or not line.startswith(':'):
            continue
        try:
            raw = bytes.fromhex(line[1:])
        except ValueError:
            print(f"Uwaga: niepoprawny wiersz HEX: {line[:40]}...",
                  file=sys.stderr)
            continue
        if len(raw) < 5:
            continue
        count = raw[0]
        addr  = (raw[1] << 8) | raw[2]
        rtype = raw[3]
        data  = raw[4:4 + count]
        if rtype == 0x00:  # dane
            for i, b in enumerate(data):
                if addr + i < size:
                    out[addr + i] = b
        elif rtype == 0x01:  # koniec pliku
            break
    return bytes(out)

def load_eep(path: str) -> bytes:
    """Wczytuje plik .eep w dowolnym z obslugiwanych formatow."""
    with open(path, "rb") as f:
        raw = f.read()

    if is_intel_hex(raw):
        print("[i] Wykryto format Intel HEX")
        text = raw.decode("ascii", errors="replace")
        data = parse_intel_hex(text, 1024)
    else:
        print("[i] Wykryto format binarny")
        data = raw

    if len(data) < 1024:
        print(f"Uwaga: plik ma {len(data)} B, uzupelniam 0xFF do 1024 B",
              file=sys.stderr)
        data = data + bytes([0xFF] * (1024 - len(data)))
    elif len(data) > 1024:
        print(f"Uwaga: plik ma {len(data)} B, uzywam pierwszych 1024 B",
              file=sys.stderr)
        data = data[:1024]

    return data

# ─── Funkcje pomocnicze ────────────────────────────────────────────────────
def cp_to_pf(bits: int) -> int:
    total = 0
    for i, v in enumerate(CAP_PF):
        if bits & (1 << i):
            total += v
    return total

def ls_to_nh(bits: int) -> int:
    total = 0
    for i, v in enumerate(IND_NH):
        if bits & (1 << i):
            total += v
    return total

def bin_info(bin_idx: int):
    if bin_idx >= TOTAL_FREQ_BINS:
        sub = bin_idx - TOTAL_FREQ_BINS
        return (f"band#{sub}", 0)
    for name, start, size, count, base in BAND_BINS:
        if base <= bin_idx < base + count:
            k = bin_idx - base
            return (name, start + k * size)
    return ("?", 0)

def format_freq(hz: int) -> str:
    if hz <= 0:
        return "---"
    return f"{hz / 1e6:.3f}"

def parse_entry(data: bytes, bin_idx: int, bank: int):
    addr = bin_idx * 9 + bank * 3
    if addr + 2 >= len(data):
        return None
    cfg_byte = data[addr]
    if cfg_byte != 0x80 and cfg_byte != 0x81:
        return None
    return {
        "ls":     data[addr + 1],
        "cp":     data[addr + 2],
        "config": cfg_byte & 0x01,
    }

def decode_last_bank(data: bytes, band_idx: int):
    """last_bank pasma: 0..2 albo None (3 = brak/nieznany)."""
    bit = band_idx * 2
    addr = LAST_BANK_BASE + (bit >> 3)
    if addr >= len(data):
        return None
    v = (data[addr] >> (bit & 7)) & 0x03
    return None if v == 3 else v

def decode_bootcount(data: bytes) -> int:
    if BOOTCOUNT_ADDR + 1 >= len(data):
        return 0xFFFF
    return data[BOOTCOUNT_ADDR] | (data[BOOTCOUNT_ADDR + 1] << 8)

# ─── Raport ────────────────────────────────────────────────────────────────
def generate_report(data: bytes, in_path: str, out_path: str):
    with open(out_path, "w", encoding="utf-8") as out:
        out.write("# Raport EEPROM ATU-500 (SP3JDZ), format 2.0\n")
        out.write(f"# Plik wejsciowy: {in_path}\n")
        out.write(f"# Wygenerowano:   {datetime.now().isoformat(timespec='seconds')}\n")
        out.write(f"# Rozmiar:        {len(data)} B\n#\n")
        out.write("# cfg: 1=LsCp, 0=CpLs\n")
        out.write("# bank = slot anteny (0/1/2), nie historia FIFO\n")

        bootcount = decode_bootcount(data)
        if bootcount == 0xFFFF:
            out.write("# bootcount: (brak)\n#\n")
        else:
            out.write(f"# bootcount: {bootcount}\n#\n")

        # Naglowek tabeli
        line1 = (
            f"{'bin':>4} {'pasmo':<7} {'start':>7} |"
            f"{'      bank 0 (antena 0)':^37}|"
            f"{'      bank 1 (antena 1)':^37}|"
            f"{'      bank 2 (antena 2)':^37}"
        )
        out.write(line1 + "\n")
        line2 = (
            f"{'':>4} {'':<7} {'':>7} |"
            f" {'Ls':>4} {'Ls[uH]':>8} {'Cp':>4} {'Cp[pF]':>7} {'cfg':>4} |"
            f" {'Ls':>4} {'Ls[uH]':>8} {'Cp':>4} {'Cp[pF]':>7} {'cfg':>4} |"
            f" {'Ls':>4} {'Ls[uH]':>8} {'Cp':>4} {'Cp[pF]':>7} {'cfg':>4}"
        )
        out.write(line2 + "\n")
        out.write("-" * len(line2) + "\n")

        filled = [0, 0, 0]
        bit7_entries = []
        for bin_idx in range(TOTAL_BINS):
            name, start_hz = bin_info(bin_idx)
            entries = [parse_entry(data, bin_idx, b) for b in range(3)]

            parts = [f"{bin_idx:>4} {name:<7} {format_freq(start_hz):>7} |"]
            for bank, e in enumerate(entries):
                if e is None:
                    parts.append(
                        f" {'---':>4} {'---':>8} {'---':>4} {'---':>7} {'---':>4} |")
                else:
                    filled[bank] += 1
                    if e['ls'] & 0x80:
                        bit7_entries.append((bin_idx, bank))
                    ls_uh = ls_to_nh(e['ls']) / 1000.0
                    cp_pf = cp_to_pf(e['cp'])
                    parts.append(
                        f" {e['ls']:>4} {ls_uh:>8.2f} {e['cp']:>4} "
                        f"{cp_pf:>7} {e['config']:>4} |")
            out.write("".join(parts) + "\n")

        out.write("\n")
        out.write(f"# Wpisow w bankach: 0={filled[0]}  1={filled[1]}  2={filled[2]}"
                  f"  (razem {sum(filled)})\n")

        if bit7_entries:
            out.write("#\n")
            out.write("# UWAGA: bit 7 Ls = przekaźnik BEZ cewki (kawalek drutu).\n")
            out.write("#   Firmware 2.0 (od 2026-11-12) nigdy go nie zalacza:\n")
            out.write("#   max_ls=0x7F na 160/80/60 m + maska w set_relays().\n")
            out.write("#   Wpisy wymagajace korekty (zapisza sie czysto przy TUNE):\n")
            for bin_idx, bank in bit7_entries:
                out.write(f"#     bin {bin_idx:3} bank {bank}\n")

        # last_bin + last_bank per pasmo, z walidacja
        out.write("\n")
        out.write("# ====================================================================\n")
        out.write("# last_bin / last_bank per pasmo (z walidacja)\n")
        out.write("# ====================================================================\n")
        expected_ranges = [(n, base, base + count - 1)
                           for n, s, sz, count, base in BAND_BINS]

        for band_idx in range(LAST_BIN_COUNT):
            band_name, lo, hi = expected_ranges[band_idx]
            addr = LAST_BIN_BASE + band_idx
            v = data[addr] if addr < len(data) else 0xFF
            bank = decode_last_bank(data, band_idx)

            # --- bin ---
            bin_ok = False
            if v == 0xFF or v >= TOTAL_BINS:
                bin_txt = "(brak)"
            else:
                bn, st = bin_info(v)
                if lo <= v <= hi:
                    status = "OK"
                    bin_ok = True
                elif v == TOTAL_FREQ_BINS + band_idx:
                    status = "OK (band bin)"
                    bin_ok = True
                else:
                    status = (f"BLAD (oczekiwano {lo}..{hi} "
                              f"lub {TOTAL_FREQ_BINS + band_idx})")
                bin_txt = (f"bin {v:3}  ({bn:<7} {format_freq(st):>7} MHz)"
                           f"  [{status}]")

            # --- bank ---
            if bank is None:
                bank_txt = "bank (brak)"
            elif not bin_ok:
                bank_txt = f"bank {bank}  (nie sprawdzono — brak binu)"
            elif v == 0xFF or v >= TOTAL_BINS:
                bank_txt = f"bank {bank}  (brak binu)"
            else:
                e = parse_entry(data, v, bank)
                bank_txt = (f"bank {bank}  (wpis jest)" if e
                            else f"bank {bank}  (BRAK wpisu w binie {v})")

            out.write(f"#   {band_name:<7} -> {bin_txt:<58} | {bank_txt}\n")

# ─── Main ──────────────────────────────────────────────────────────────────
def main():
    ap = argparse.ArgumentParser(
        description="Analiza zrzutu EEPROM ATU-500 (format 2.0).")
    ap.add_argument("eep", help="plik wejsciowy (.eep — binarny lub Intel HEX)")
    ap.add_argument("-o", "--output", default=None,
                    help="plik wyjsciowy (domyslnie: <eep>.txt)")
    args = ap.parse_args()

    in_path = args.eep
    out_path = args.output or (in_path + ".txt")

    try:
        data = load_eep(in_path)
    except OSError as e:
        print(f"BLAD: nie mozna otworzyc {in_path}: {e}", file=sys.stderr)
        sys.exit(1)

    generate_report(data, in_path, out_path)
    print(f"[OK] Zapisano: {out_path}")

if __name__ == "__main__":
    main()
