#!/usr/bin/env python3
"""Make or read the initialization file of the kernel driver panel-mipi-dbi.

    mipi_dbi_firmware.py init.txt /lib/firmware/COMPATIBLE.bin
    mipi_dbi_firmware.py --dump FILE.bin

init.txt has one command per line: "command 0x36 0x48" or "delay 120".
The format is in drivers/gpu/drm/tiny/panel-mipi-dbi.c: a magic of 15 bytes, the
version, then for each command: code, number of parameters, parameters. A NOP
(0x00) with one parameter is a delay in milliseconds.
"""
import sys
from pathlib import Path

MAGIC = b"MIPI DBI".ljust(15, b"\0") + b"\1"


def parse(text):
    out = bytearray(MAGIC)
    for number, line in enumerate(text.splitlines(), 1):
        words = line.split("#")[0].split()
        if not words:
            continue
        values = [int(w, 0) for w in words[1:]]
        if any(not 0 <= v <= 255 for v in values):
            sys.exit(f"line {number}: a value is not a byte")
        if words[0] == "command" and values:
            out += bytes([values[0], len(values) - 1, *values[1:]])
        elif words[0] == "delay" and len(values) == 1:
            out += bytes([0, 1, values[0]])
        else:
            sys.exit(f"line {number}: expected 'command CODE [PARAMETERS]' or 'delay MS'")
    return bytes(out)


def dump(data):
    if data[:16] != MAGIC:
        sys.exit("this is not a panel-mipi-dbi file")
    i, lines = 16, []
    while i + 1 < len(data):
        code, n = data[i], data[i + 1]
        params = data[i + 2:i + 2 + n]
        if len(params) != n:
            sys.exit("truncated file")
        lines.append(f"delay {params[0]}" if code == 0 and n == 1
                     else " ".join(["command", f"0x{code:02x}", *(f"0x{p:02x}" for p in params)]))
        i += 2 + n
    return "\n".join(lines)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    if sys.argv[1] == "--dump":
        print(dump(Path(sys.argv[2]).read_bytes()))
    else:
        Path(sys.argv[2]).write_bytes(parse(Path(sys.argv[1]).read_text()))


if __name__ == "__main__":
    main()
