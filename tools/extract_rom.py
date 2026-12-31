#!/usr/bin/env python3
"""Extrai o código de uma ROM de Pokémon Platinum (USA Rev 1) fornecida pelo usuário.

Uso: python tools/extract_rom.py sua_rom.nds [-o extract]
Gera os segmentos já descomprimidos (ARM9, ITCM, DTCM, ARM7, overlays) e um
manifest.json que o recompilador consome. A saída é derivada da ROM: não a
distribua nem a coloque no git.
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path

EXPECTED_SHA1 = "0862ec35b24de5c7e2dcb88c9eea0873110d755c"  # CPUE rev 1
NITROCODE = struct.pack("<II", 0xDEC00621, 0x2106C0DE)


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def blz_decompress(data: bytes) -> bytes:
    """Descompressão LZ "de trás para frente" usada pelo SDK da Nintendo."""
    if len(data) < 8:
        raise ValueError("bloco BLZ curto demais")
    lengths, extra = u32(data, len(data) - 8), u32(data, len(data) - 4)
    if extra == 0:
        return bytes(data)
    header, packed = lengths >> 24, lengths & 0xFFFFFF
    out = bytearray(data) + bytearray(extra)
    src = len(data) - header
    dst = len(out)
    stop = len(data) - packed
    while src > stop:
        src -= 1
        flags = out[src]
        for _ in range(8):
            if flags & 0x80:
                src -= 2
                pair = out[src] | (out[src + 1] << 8)
                count, disp = (pair >> 12) + 3, (pair & 0xFFF) + 3
                for _ in range(count):
                    dst -= 1
                    out[dst] = out[dst + disp]
            else:
                src -= 1
                dst -= 1
                out[dst] = out[src]
            flags <<= 1
            if src <= stop:
                break
    return bytes(out)


def extract(rom: bytes, outdir: Path):
    outdir.mkdir(parents=True, exist_ok=True)
    segments = []

    def save(name, data, addr, **extra):
        (outdir / f"{name}.bin").write_bytes(data)
        segments.append(dict(name=name, file=f"{name}.bin", addr=addr, size=len(data), **extra))

    (outdir / "header.bin").write_bytes(rom[:0x200])   # o firmware deixa uma cópia na RAM

    a9_off, a9_entry, a9_ram, a9_size = struct.unpack_from("<4I", rom, 0x20)
    arm9 = rom[a9_off:a9_off + a9_size]
    pos = arm9.find(NITROCODE)
    if pos < 28:
        raise ValueError("parâmetros do módulo ARM9 não encontrados")
    params = pos - 28
    al_start, al_end, al_data, _, _, comp_end = struct.unpack_from("<6I", arm9, params)
    if comp_end:
        cut = comp_end - a9_ram
        arm9 = bytearray(blz_decompress(arm9[:cut]) + arm9[cut:])
        struct.pack_into("<I", arm9, params + 20, 0)   # já descomprimido: o crt0 não deve repetir
        arm9 = bytes(arm9)

    # Blocos de autoload (ITCM/DTCM): o crt0 os copia para fora do ARM9.
    src = al_data - a9_ram
    for entry in range(al_start - a9_ram, al_end - a9_ram, 12):
        addr, size, bss = struct.unpack_from("<3I", arm9, entry)
        name = "itcm" if addr < 0x02000000 else "dtcm"
        save(name, arm9[src:src + size], addr, bss=bss, kind="static")
        src += size
    save("arm9", arm9, a9_ram, entry=a9_entry, kind="static")

    a7_off, a7_entry, a7_ram, a7_size = struct.unpack_from("<4I", rom, 0x30)
    save("arm7", rom[a7_off:a7_off + a7_size], a7_ram, entry=a7_entry, kind="arm7")

    ovt_off, ovt_size = struct.unpack_from("<2I", rom, 0x50)
    fat_off = u32(rom, 0x48)
    for o in range(ovt_off, ovt_off + ovt_size, 32):
        ov_id, addr, size, bss, si_start, si_end, file_id, comp = struct.unpack_from("<8I", rom, o)
        start, end = struct.unpack_from("<2I", rom, fat_off + 8 * file_id)
        data = rom[start:end]
        if comp >> 24 & 1:
            data = blz_decompress(data[:comp & 0xFFFFFF])
        if len(data) != size:
            raise ValueError(f"overlay {ov_id}: {len(data)} bytes, esperado {size}")
        save(f"ov{ov_id:03d}", data, addr, bss=bss, sinit=[si_start, si_end], kind="overlay")

    (outdir / "manifest.json").write_text(json.dumps({"segments": segments}, indent=1))
    return segments


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("rom", type=Path)
    ap.add_argument("-o", "--out", type=Path, default=Path("extract"))
    args = ap.parse_args()
    rom = args.rom.read_bytes()
    digest = hashlib.sha1(rom).hexdigest()
    if digest != EXPECTED_SHA1:
        raise SystemExit(f"ROM não suportada (SHA-1 {digest}); esperado Platinum USA Rev 1")
    segments = extract(rom, args.out)
    print(f"{len(segments)} segmentos, {sum(s['size'] for s in segments)} bytes em {args.out}/")


if __name__ == "__main__":
    main()
