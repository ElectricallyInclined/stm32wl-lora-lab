"""Generate one private header for a pair. Supply UID words in address order."""
import argparse
from pathlib import Path
import secrets


def word(value):
    try:
        n = int(value, 16)
        if 0 <= n <= 0xffffffff:
            return n
    except ValueError:
        pass
    raise argparse.ArgumentTypeError("Expected a 32-bit hexadecimal word")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for board in (1, 2):
        parser.add_argument("--board%d" % board, type=word, nargs=3, required=True)
    args = parser.parse_args()
    if args.board1 == args.board2:
        parser.error("Use two distinct device IDs")
    path = Path(__file__).resolve().parent / "firmware/LoRaButton/SubGHz_Phy/App/pair_key.h"
    lines = ["#pragma once"]
    for board, words in enumerate((args.board1, args.board2), 1):
        for i, value in enumerate(words):
            lines.append("#define B%d_%d 0x%08xUL" % (board, i, value))
    for i in range(2):
        lines.append("#define KEY%d 0x%016xULL" % (i, secrets.randbits(64)))
    try:
        with path.open("x", encoding="ascii") as out:
            out.write(chr(10).join(lines) + chr(10))
    except FileExistsError:
        parser.error("Pair already configured. Back up and move pair_key.h before rekeying.")
    print("Pair configured. Keep pair_key.h private and flash the same build to both boards.")


if __name__ == "__main__":
    main()
