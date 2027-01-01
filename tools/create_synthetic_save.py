#!/usr/bin/env python3
"""Create a deterministic, erased Pokémon Platinum Flash image in PRSV format.

This is a new-game bootstrap fixture, not a progressed game save. The 512 KiB
payload is filled with 0xFF so Pokémon Platinum follows its own normal
new-game initialization path. The outer PRSV header is the native
Platinum Resurrection save-store container.
"""

from __future__ import annotations

import argparse
import os
import struct
import tempfile
import zlib
from pathlib import Path

FLASH_SIZE = 0x80000
HEADER_SIZE = 32
FORMAT_VERSION = 1
SLOT_IDS = {"1": 1, "2": 2, "3": 3, "4": 4, "autosave": 5}


def build_container(slot_id: int, payload: bytes, generation: int = 1) -> bytes:
    if slot_id not in range(1, 6):
        raise ValueError("slot_id must be between 1 and 5")
    if len(payload) != FLASH_SIZE:
        raise ValueError(f"payload must be exactly {FLASH_SIZE} bytes")
    if generation < 1:
        raise ValueError("generation must be >= 1")

    header = bytearray(HEADER_SIZE)
    header[0:4] = b"PRSV"
    struct.pack_into("<HH", header, 4, FORMAT_VERSION, HEADER_SIZE)
    header[8] = slot_id
    struct.pack_into("<I", header, 12, len(payload))
    struct.pack_into("<Q", header, 16, generation)
    struct.pack_into("<I", header, 24, zlib.crc32(payload) & 0xFFFFFFFF)
    struct.pack_into("<I", header, 28, zlib.crc32(header[:28]) & 0xFFFFFFFF)
    return bytes(header) + payload


def verify_container(data: bytes, expected_slot_id: int) -> None:
    if len(data) != HEADER_SIZE + FLASH_SIZE:
        raise ValueError("container length mismatch")
    header, payload = data[:HEADER_SIZE], data[HEADER_SIZE:]
    if header[:4] != b"PRSV":
        raise ValueError("bad PRSV magic")
    version, header_size = struct.unpack_from("<HH", header, 4)
    slot_id = header[8]
    payload_size = struct.unpack_from("<I", header, 12)[0]
    generation = struct.unpack_from("<Q", header, 16)[0]
    payload_crc = struct.unpack_from("<I", header, 24)[0]
    header_crc = struct.unpack_from("<I", header, 28)[0]

    if version != FORMAT_VERSION or header_size != HEADER_SIZE:
        raise ValueError("unsupported PRSV header version")
    if slot_id != expected_slot_id or payload_size != FLASH_SIZE or generation < 1:
        raise ValueError("PRSV metadata mismatch")
    if zlib.crc32(header[:28]) & 0xFFFFFFFF != header_crc:
        raise ValueError("PRSV header CRC mismatch")
    if zlib.crc32(payload) & 0xFFFFFFFF != payload_crc:
        raise ValueError("PRSV payload CRC mismatch")
    if payload.count(0xFF) != FLASH_SIZE:
        raise ValueError("fixture is not an erased Flash image")


def atomic_write(path: Path, data: bytes, overwrite: bool) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists() and not overwrite:
        raise FileExistsError(
            f"{path} already exists; use --overwrite only when replacing a test fixture"
        )

    fd, temporary_name = tempfile.mkstemp(prefix=f".{path.name}.", dir=path.parent)
    temporary = Path(temporary_name)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        temporary.replace(path)
    except Exception:
        temporary.unlink(missing_ok=True)
        raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--slot", choices=tuple(SLOT_IDS), default="1",
        help="manual save slot (1-4) or autosave; default: 1",
    )
    parser.add_argument(
        "--output", type=Path,
        help="output .prsave path; default: build/test-saves/<slot filename>",
    )
    parser.add_argument(
        "--overwrite", action="store_true",
        help="replace an existing output file (never use on a real save)",
    )
    args = parser.parse_args()

    slot_id = SLOT_IDS[args.slot]
    filename = "autosave.prsave" if args.slot == "autosave" else f"slot_{args.slot}.prsave"
    output = args.output or (Path(__file__).resolve().parents[1] / "build" / "test-saves" / filename)

    payload = b"\xFF" * FLASH_SIZE
    container = build_container(slot_id, payload)
    verify_container(container, slot_id)
    atomic_write(output, container, args.overwrite)

    print(f"Synthetic save created: {output}")
    print(f"Container: {len(container)} bytes (PRSV v{FORMAT_VERSION})")
    print(f"Flash payload: {FLASH_SIZE} bytes, all 0xFF (erased/new-game state)")
    print(f"Store slot ID: {slot_id}")
    print("CRC32 header and payload: OK")
    print("Note: this is not a progressed save with trainer/team/badges.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
