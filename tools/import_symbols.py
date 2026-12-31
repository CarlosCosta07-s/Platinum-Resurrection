#!/usr/bin/env python3
"""Lê o xMAP publicado pelo pret/pokeplatinum e grava extract/symbols.json.

O mapa não é copiado para este repositório. Baixe-o com:
  git clone --depth 1 -b xmap https://github.com/pret/pokeplatinum pret-xmap
Uso: python tools/import_symbols.py pret-xmap/platinumus.xMAP -o extract/symbols.json
"""
import argparse
import bisect
import json
import re
from pathlib import Path

SYMBOL = re.compile(r"^  ([0-9A-F]{8}) ([0-9A-F]{8}) (\S+)\s+(\S+)\s+\(")
OVERLAY_ID = re.compile(r"^#>([0-9A-F]{8})\s+SDK_OVERLAY_(\w+)_ID\b")
STATIC = {"main": "arm9", "ITCM": "itcm", "DTCM": "dtcm"}


def parse(text):
    sections, ids, section = {}, {}, None
    for line in text.splitlines():
        if line.startswith("# ."):
            section = line[3:].strip()
            continue
        m = OVERLAY_ID.match(line)
        if m:
            ids[m.group(2)] = int(m.group(1), 16)
            continue
        m = SYMBOL.match(line)
        if m and section and not section.endswith(".bss"):
            addr, size, _, name = m.groups()
            sec = sections.setdefault(section, {"map": {}, "funcs": [], "bare": {}})
            if name in ("$a", "$t", "$d"):
                sec["map"][int(addr, 16)] = name[1]
            elif m.group(3) in (".text", ".itcm") and name[0] not in ".$@" and name != "SecureAreaStart":
                if int(size, 16):
                    sec["funcs"].append([int(addr, 16), int(size, 16), name])
                else:                   # rótulos de assembly não têm tamanho
                    sec["bare"].setdefault(int(addr, 16), name)
    out = {}
    for name, sec in sections.items():
        key = STATIC.get(name) or (f"ov{ids[name]:03d}" if name in ids else None)
        if key:
            # um rótulo sem tamanho vai até o próximo símbolo (dados no meio são pulados)
            sized = {f[0] for f in sec["funcs"]}
            cuts = sorted(sized | sec["bare"].keys() | {max(sec["map"], default=0)})
            for a, name in sec["bare"].items():
                i = bisect.bisect_right(cuts, a)
                if a not in sized and i < len(cuts):
                    sec["funcs"].append([a, cuts[i] - a, name])
            out[key] = {"map": sorted(sec["map"].items()), "funcs": sorted(sec["funcs"])}
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("xmap", type=Path)
    ap.add_argument("-o", "--out", type=Path, default=Path("extract/symbols.json"))
    args = ap.parse_args()
    symbols = parse(args.xmap.read_text(errors="replace"))
    args.out.write_text(json.dumps(symbols))
    print(f"{len(symbols)} segmentos, {sum(len(s['funcs']) for s in symbols.values())} símbolos")


if __name__ == "__main__":
    main()
