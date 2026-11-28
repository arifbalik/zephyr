#!/usr/bin/env python3
#
# Copyright The Zephyr Project Contributors
#
# SPDX-License-Identifier: Apache-2.0

"""Prepend the STM32MP1 image header (unsigned) to a binary.

The Boot ROM and the first stage boot loaders of the STM32MP1 series run an
image only behind this header. Version 2.0, used on STM32MP13, is 512 bytes:
a 128-byte main header followed by a 384-byte padding extension header. The
layout is the one written by TF-A's stm32image tool and by STM32CubeMP13's
Stm32ImageAddHeader.py. Version 1.0, used on STM32MP15, is a 256-byte
header with the same fields up to the load address; it is not implemented.
"""

import argparse
import struct

from elftools.elf.elffile import ELFFile

MAGIC = b"STM\x32"
HEADER_VERSION = 0x00020000
EXT_FLAG_PADDING = 1 << 31
EXT_PADDING_MAGIC = b"ST\xff\xff"
BINARY_TYPE_FSBL = 0x10
HEADER_SIZE = 512
MAIN_HEADER_SIZE = 128
EXT_HEADERS_LENGTH = HEADER_SIZE - MAIN_HEADER_SIZE

# magic, signature, checksum, version, length, entry, reserved, load,
# reserved, image version, extension flags, extension headers length,
# binary type, pad; then the padding extension header: magic, length, pad.
HEADER_FORMAT = "<4s64sIIIIIIIIIII16s4sI376s"


def stm32_header(payload, load, entry, binary_type):
    """Return the 512-byte header for payload."""
    header = struct.pack(
        HEADER_FORMAT,
        MAGIC,
        bytes(64),
        sum(payload) & 0xFFFFFFFF,
        HEADER_VERSION,
        len(payload),
        entry,
        0,
        load,
        0,
        0,
        EXT_FLAG_PADDING,
        EXT_HEADERS_LENGTH,
        binary_type,
        bytes(16),
        EXT_PADDING_MAGIC,
        EXT_HEADERS_LENGTH,
        bytes(376),
    )
    assert len(header) == HEADER_SIZE
    return header


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--elf", required=True, help="ELF file; its entry point is used")
    parser.add_argument("--bin", required=True, help="binary image of the ELF file")
    parser.add_argument(
        "--load-address", required=True, type=lambda s: int(s, 0), help="address of the binary"
    )
    parser.add_argument(
        "--binary-type",
        type=lambda s: int(s, 0),
        default=BINARY_TYPE_FSBL,
        help="binary type field (default: 0x10, first stage boot loader)",
    )
    parser.add_argument(
        "--header-version",
        choices=["2.0"],
        default="2.0",
        help="header version (default: 2.0, as on STM32MP13)",
    )
    parser.add_argument("-o", "--output", required=True, help="output file")
    args = parser.parse_args()

    with open(args.elf, "rb") as f:
        entry = ELFFile(f).header["e_entry"]
    with open(args.bin, "rb") as f:
        payload = f.read()

    with open(args.output, "wb") as f:
        f.write(stm32_header(payload, args.load_address, entry, args.binary_type))
        f.write(payload)


if __name__ == "__main__":
    main()
