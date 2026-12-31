#!/usr/bin/env python3
"""Validate Pokémon Platinum's NitroFS and native 3D asset containers.

This reads the user's ROM in place. It does not extract, copy, or write any
ROM data. Intended for checking that BMD0 models and BTX0 texture archives
have structurally valid G3D blocks before debugging the renderer.
"""
import argparse
import hashlib
import os
import struct
from collections import Counter
from pathlib import Path

EXPECTED_SHA1 = "0862ec35b24de5c7e2dcb88c9eea0873110d755c"


def u16(data, offset):
    return struct.unpack_from("<H", data, offset)[0]


def u32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


def require_range(data, offset, size, label):
    if offset < 0 or size < 0 or offset + size > len(data):
        raise ValueError(f"{label}: range {offset:#x}+{size:#x} exceeds {len(data):#x}")


def nitrofs_files(rom):
    fnt_offset, fnt_size = u32(rom, 0x40), u32(rom, 0x44)
    fat_offset, fat_size = u32(rom, 0x48), u32(rom, 0x4C)
    require_range(rom, fnt_offset, fnt_size, "FNT")
    require_range(rom, fat_offset, fat_size, "FAT")

    directory_count = u16(rom, fnt_offset + 6)
    if directory_count == 0 or directory_count * 8 > fnt_size:
        raise ValueError("invalid NitroFS directory table")
    if fat_size % 8:
        raise ValueError("FAT size is not a multiple of eight")

    directories = [
        struct.unpack_from("<IHH", rom, fnt_offset + i * 8)
        for i in range(directory_count)
    ]
    file_count = fat_size // 8
    files = []

    def walk(directory_id, prefix="", active=()):
        index = directory_id - 0xF000
        if index < 0 or index >= len(directories):
            raise ValueError(f"invalid directory id {directory_id:#06x}")
        if index in active:
            raise ValueError(f"directory cycle at {directory_id:#06x}")

        subtable_offset, first_file_id, _parent = directories[index]
        pos = fnt_offset + subtable_offset
        limit = fnt_offset + fnt_size
        file_id = first_file_id

        while pos < limit:
            kind = rom[pos]
            pos += 1
            if kind == 0:
                return
            name_length = kind & 0x7F
            require_range(rom, pos, name_length, "FNT name")
            name = rom[pos:pos + name_length].decode("ascii", "replace")
            pos += name_length
            if not name:
                raise ValueError("empty NitroFS name")

            if kind & 0x80:
                require_range(rom, pos, 2, "FNT child id")
                child_id = u16(rom, pos)
                pos += 2
                walk(child_id, prefix + name + "/", active + (index,))
            else:
                if file_id >= file_count:
                    raise ValueError(f"FNT file id {file_id} outside FAT")
                start, end = struct.unpack_from("<II", rom, fat_offset + file_id * 8)
                if start > end or end > len(rom):
                    raise ValueError(f"FAT range invalid for {prefix + name}")
                files.append((prefix + name, start, end))
                file_id += 1

        raise ValueError(f"unterminated directory table: {prefix or '/'}")

    walk(0xF000)
    return files, directory_count, file_count


def g3d_blocks(member, expected_magic):
    if len(member) < 0x10 or member[:4] != expected_magic:
        raise ValueError("bad G3D container header")
    file_size = u32(member, 8)
    header_size = u16(member, 0x0C)
    block_count = u16(member, 0x0E)
    if file_size < 0x10 or file_size > len(member):
        raise ValueError("G3D file size outside member")
    if block_count == 0 or block_count > 8 or header_size + block_count * 4 > file_size:
        raise ValueError("invalid G3D block table")

    blocks = []
    for i in range(block_count):
        offset = u32(member, header_size + i * 4)
        if offset + 8 > file_size:
            raise ValueError(f"G3D block {i} starts outside container")
        magic = member[offset:offset + 4].decode("ascii", "replace")
        size = u32(member, offset + 4)
        if size < 8 or offset + size > file_size:
            raise ValueError(f"G3D block {magic} has invalid size")
        blocks.append(magic)

    if expected_magic == b"BMD0" and "MDL0" not in blocks:
        raise ValueError("BMD0 has no MDL0 model block")
    if expected_magic == b"BTX0" and "TEX0" not in blocks:
        raise ValueError("BTX0 has no TEX0 texture block")
    return tuple(blocks)


def narc_members(data):
    if len(data) < 0x10 or data[:4] != b"NARC":
        raise ValueError("not a NARC archive")
    file_size = u32(data, 8)
    header_size = u16(data, 0x0C)
    block_count = u16(data, 0x0E)
    if file_size > len(data) or header_size < 0x10 or header_size > file_size:
        raise ValueError("invalid NARC header")
    if block_count == 0 or block_count > 8:
        raise ValueError("invalid NARC block count")

    blocks = {}
    offset = header_size
    for _ in range(block_count):
        require_range(data, offset, 8, "NARC block header")
        magic = data[offset:offset + 4]
        size = u32(data, offset + 4)
        if size < 8 or offset + size > file_size:
            raise ValueError(f"invalid NARC block {magic!r}")
        blocks[magic] = (offset, size)
        offset += size

    fat = blocks.get(b"BTAF")
    image = blocks.get(b"GMIF")
    if fat is None or image is None:
        raise ValueError("NARC is missing BTAF or GMIF")
    fat_offset, fat_size = fat
    image_offset, image_size = image
    if fat_size < 12:
        raise ValueError("short BTAF block")
    count = u16(data, fat_offset + 8)
    if 12 + count * 8 > fat_size:
        raise ValueError("BTAF entries exceed block size")

    image_data = image_offset + 8
    image_end = image_offset + image_size
    members = []
    for i in range(count):
        start, end = struct.unpack_from("<II", data, fat_offset + 12 + i * 8)
        if start > end or image_data + end > image_end:
            raise ValueError(f"NARC member {i} exceeds GMIF")
        members.append(data[image_data + start:image_data + end])
    return members


def inspect(rom):
    files, directory_count, fat_file_count = nitrofs_files(rom)
    archives = 0
    skipped_non_narc = 0
    models = 0
    textures = 0
    errors = []
    layouts = Counter()
    archive_rows = []

    for name, start, end in files:
        if not name.lower().endswith(".narc"):
            continue
        raw = rom[start:end]
        if raw[:4] != b"NARC":
            skipped_non_narc += 1
            continue
        archives += 1
        try:
            members = narc_members(raw)
        except ValueError as exc:
            errors.append((name, str(exc)))
            continue

        local_models = 0
        local_textures = 0
        for index, member in enumerate(members):
            magic = member[:4]
            if magic not in (b"BMD0", b"BTX0"):
                continue
            try:
                blocks = g3d_blocks(member, magic)
            except ValueError as exc:
                errors.append((f"{name} member {index} ({magic.decode()})", str(exc)))
                continue
            layouts[(magic.decode(), "+".join(blocks))] += 1
            if magic == b"BMD0":
                models += 1
                local_models += 1
            else:
                textures += 1
                local_textures += 1
        if local_models or local_textures:
            archive_rows.append((name, len(members), local_models, local_textures))

    return {
        "files": len(files),
        "directories": directory_count,
        "fat_entries": fat_file_count,
        "narc_archives": archives,
        "non_narc_extensions": skipped_non_narc,
        "models": models,
        "textures": textures,
        "layouts": layouts,
        "archives": archive_rows,
        "errors": errors,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    args = parser.parse_args()

    digest = hashlib.sha1(args.rom.read_bytes()).hexdigest()
    if digest != EXPECTED_SHA1:
        raise SystemExit(
            f"ROM não suportada (SHA-1 {digest}); esperado Pokémon Platinum USA Rev 1"
        )

    # Read once after the hash check; all analysis stays in memory.
    rom = args.rom.read_bytes()
    result = inspect(rom)
    print("Pokémon Platinum USA Rev 1 — 3D asset integrity")
    print(f"NitroFS: {result['files']} arquivos, {result['directories']} diretórios, "
          f"{result['fat_entries']} entradas FAT")
    print(f"NARC: {result['narc_archives']} arquivos válidos; "
          f"{result['non_narc_extensions']} extensões .narc não-NARC ignoradas")
    print(f"G3D: {result['models']} BMD0 (modelos), {result['textures']} BTX0 (texturas)")
    print("Layouts:", ", ".join(
        f"{kind} [{blocks}] = {count}"
        for (kind, blocks), count in sorted(result["layouts"].items())
    ))
    print("Arquivos de maior interesse:")
    for name, members, model_count, texture_count in sorted(
        result["archives"], key=lambda row: row[2] + row[3], reverse=True
    )[:12]:
        print(f"  {name}: {members} membros, {model_count} modelos, {texture_count} texturas")

    if result["errors"]:
        print(f"ERROS: {len(result['errors'])}")
        for name, error in result["errors"][:20]:
            print(f"  {name}: {error}")
        raise SystemExit(1)
    print("Resultado: todos os contêineres NARC/BMD0/BTX0 reconhecidos passaram.")


if __name__ == "__main__":
    main()
