#!/usr/bin/env python3
"""Recompilador estático: segmentos extraídos da ROM -> C.

Uso: python recompiler/recompile.py extract -o generated

Cada segmento (ARM9, ITCM, cada overlay) é analisado por descida recursiva. Uma
função C cobre as instruções alcançáveis a partir de uma entrada; chamadas e
desvios indiretos voltam ao despachante (runtime/dispatch.c).
"""
import argparse
import bisect
import json
import struct
from pathlib import Path

import arm2c

MAX_INSNS = 20000


class Segment:
    def __init__(self, name, addr, data, meta=None):
        self.name, self.addr, self.data = name, addr, data
        self.end = addr + len(data)
        self.meta = meta or {}

    def has(self, a, n=2):
        return self.addr <= a and a + n <= self.end

    def u16(self, a):
        return struct.unpack_from("<H", self.data, a - self.addr)[0]

    def u32(self, a):
        return struct.unpack_from("<I", self.data, a - self.addr)[0]

    def decode(self, a, mode):
        if mode:
            h = self.u16(a)
            h2 = self.u16(a + 2) if self.has(a + 2) else None
            return arm2c.thumb(a, h, h2)
        return arm2c.arm(a, self.u32(a))


def jump_table(seg, addr, mode, seen):
    """Destinos das tabelas de `switch` geradas pelo compilador (mwcc)."""
    out = []

    def bound(start):
        # procura "cmp rX, #N" logo antes do salto
        step = 2 if mode else 4
        for k in range(1, 10):
            a = start - k * step
            if a not in seen:
                continue
            if mode:
                h = seg.u16(a)
                # "cmp rX, #0; blt" é só o limite de baixo de um switch que
                # começa em zero; o tamanho está no "cmp" anterior.
                if h & 0xF800 == 0x2800 and h & 0xFF:
                    return (h & 0xFF) + 1
            else:
                w = seg.u32(a)
                if w & 0x0FF00000 == 0x03500000 and (w >> 8 & 15) == 0:
                    return (w & 0xFF) + 1
        return None

    if mode:
        h = seg.u16(addr)
        # add rX,rX ; add rX,pc ; ldrh rX,[rX,#6] ; lsl ; asr ; add pc,rX
        if h & 0xFF87 == 0x4487 and seg.has(addr - 10, 12) and seg.u16(addr - 6) & 0xFFC0 == 0x88C0:
            n = bound(addr - 10)
            table = addr + 2
            # a tabela acaba no primeiro código conhecido depois dela, seja um
            # destino da própria tabela ou de um desvio anterior (o "default").
            # O "cmp" sozinho engana em switches de busca binária.
            end = min((t for i in seen.values() for t in i.branches if t >= table), default=None)
            for i in range(n or 512):
                entry = table + 2 * i
                if not seg.has(entry) or (end is not None and entry >= end):
                    break
                dest = (addr + 4 + arm2c.sext(seg.u16(entry), 16)) & ~1
                out.append(dest)
                if dest > table:
                    end = dest if end is None else min(end, dest)
    else:
        w = seg.u32(addr)
        if w & 0x0FFFFFF0 == 0x008FF100:          # addXX pc, pc, rX, lsl #2
            branches = 0                 # a tabela costuma ser uma fila de "b"
            while seg.has(addr + 8 + 4 * branches, 4) and seg.u32(addr + 8 + 4 * branches) >> 24 == 0xEA:
                branches += 1
            out = [addr + 8 + 4 * i for i in range(max(bound(addr) or 0, branches))]
    return [t for t in out if seg.has(t)]


def walk(seg, entry, mode):
    """Instruções alcançáveis dentro da função: {endereço: Insn}."""
    insns, entries, calls = {}, {entry}, []
    work = [entry]
    while work and len(insns) < MAX_INSNS:
        a = work.pop()
        while a not in insns and seg.has(a, 2 if mode else 4):
            ins = seg.decode(a, mode)
            insns[a] = ins
            calls += ins.calls
            if ins.returns_to is not None:
                entries.add(ins.returns_to)
                work.append(ins.returns_to)
            for t in ins.branches:
                work.append(t)
            table = jump_table(seg, a, mode, insns)
            entries.update(table)
            work += table
            if not ins.falls:
                break
            a += ins.size
            if len(insns) >= MAX_INSNS:
                break
    return insns, entries, calls


def looks_like_prologue(seg, a, mode):
    if mode:
        return seg.has(a) and seg.u16(a) & 0xFF00 == 0xB500          # push {..., lr}
    return seg.has(a, 4) and seg.u32(a) & 0xFFFF4000 == 0xE92D4000   # stmdb sp!, {..., lr}


def pointer_seeds(source, target):
    """Ponteiros de função guardados em dados (callbacks, tabelas)."""
    for off in range(0, len(source.data) - 3, 4):
        w = struct.unpack_from("<I", source.data, off)[0]
        mode, a = w & 1, w & ~1
        if not mode and a & 3:
            continue
        if target.has(a, 4) and looks_like_prologue(target, a, mode):
            yield a, mode


def analyze(segments, statics):
    """Descobre funções em todos os segmentos até não surgir nada novo."""
    seeds = {s.name: set() for s in segments}
    for s in segments:
        if "entry" in s.meta:
            seeds[s.name].add((s.meta["entry"] & ~1, s.meta["entry"] & 1))
        lo, hi = s.meta.get("sinit", (0, 0))
        for p in range(lo, hi, 4):
            if s.has(p, 4) and s.u32(p):
                w = s.u32(p)
                seeds[s.name].add((w & ~1, w & 1))
    for src in segments:
        for dst in segments:
            # um overlay só aponta para si mesmo ou para o código fixo
            if dst is src or dst in statics:
                seeds[dst.name].update(pointer_seeds(src, dst))

    funcs = {s.name: {} for s in segments}
    pending = [(s, a, m) for s in segments for a, m in sorted(seeds[s.name]) if s.has(a, 2)]
    while pending:
        seg, a, mode = pending.pop()
        if (a, mode) in funcs[seg.name]:
            continue
        insns, entries, calls = walk(seg, a, mode)
        if not insns:
            continue
        funcs[seg.name][(a, mode)] = (insns, entries)
        for target, tmode in calls:
            owner = seg if seg.has(target) else next((s for s in statics if s.has(target)), None)
            if owner is not None:
                pending.append((owner, target, tmode))
    return funcs


def analyze_symbols(segments, symbols):
    """Com o mapa de símbolos não há heurística: cada função é traduzida inteira."""
    funcs = {s.name: {} for s in segments}
    outside = []
    for seg in segments:
        table = symbols.get(seg.name)
        if not table:
            continue
        marks = [(a, k) for a, k in table["map"]]
        starts = [a for a, _ in marks]
        for addr, size, name in table["funcs"]:
            i = bisect.bisect_right(starts, addr) - 1
            if i < 0 or marks[i][1] == "d" or not seg.has(addr):
                continue
            mode = 1 if marks[i][1] == "t" else 0
            kind = marks[i][1]
            insns, entries, a, end = {}, {addr}, addr, addr + size
            computed = False
            while a < end and seg.has(a, 2 if mode else 4):
                j = bisect.bisect_right(starts, a) - 1
                if marks[j][1] != kind:          # piscina de literais / dados
                    if j + 1 >= len(marks):
                        break
                    a = marks[j + 1][0]
                    continue
                ins = seg.decode(a, mode)
                insns[a] = ins
                if ins.returns_to is not None:
                    entries.add(ins.returns_to)
                dests = jump_table(seg, a, mode, insns)
                entries.update(dests)
                if not dests and "{ s->pc = (" in ins.code:
                    computed = True     # salto calculado sem tabela (ex.: divisão)
                a += ins.size
                if mode and dests:          # a tabela de 16 bits fica logo após o salto
                    a += 2 * len(dests)
            if computed:            # pode entrar em qualquer instrução
                entries.update(insns)
            funcs[seg.name][(addr, mode)] = (insns, entries)
            outside += [(seg.name, t, mode) for x in insns.values() for t in x.branches if t not in insns]
    # chamadas para código sem símbolo (pontes criadas pelo linker): descobrir
    statics = [s for s in segments if s.meta.get("kind") == "static"]
    by_name = {s.name: s for s in segments}
    covered = {(n, a, m) for n, fs in funcs.items() for (_, m), (i, _) in fs.items() for a in i}
    pending = [(by_name[n], t, m) for n, fs in funcs.items() for i, _ in fs.values()
               for x in i.values() for t, m in x.calls]
    while pending:
        seg, target, mode = pending.pop()
        owner = seg if seg.has(target) else next((s for s in statics if s.has(target)), None)
        if owner is None or (owner.name, target, mode) in covered:
            continue
        insns, entries, calls = walk(owner, target, mode)
        if insns:
            funcs[owner.name][(target, mode)] = (insns, entries)
            covered.update((owner.name, a, mode) for a in insns)
            pending += [(owner, t, m) for t, m in calls]
    # desvios para o meio de outra função viram entradas dela
    owners = {}
    for seg_name, by_key in funcs.items():
        for (_, mode), (insns, entries) in by_key.items():
            for a in insns:
                owners.setdefault((seg_name, a, mode), entries)
    outside += [(n, t, m) for n, fs in funcs.items() for i, _ in fs.values()
                for x in i.values() for t, m in x.calls]
    for key in outside:
        if key in owners:
            owners[key].add(key[1])
    return funcs


def lost_branches(segments, funcs):
    """Desvios para endereços não traduzidos em lugar nenhum (deve ser zero)."""
    covered = {s.name: {(a, m) for (_, m), (i, _) in funcs[s.name].items() for a in i} for s in segments}
    static = set().union(*(covered[s.name] for s in segments if s.meta.get("kind") == "static"))
    return [(s.name, start, t) for s in segments for (start, m), (insns, _) in funcs[s.name].items()
            for ins in insns.values() for t in ins.branches
            if t not in insns and (t, m) not in covered[s.name] and (t, m) not in static]


def emit_function(name, mode, insns, entries):
    lines = [f"static void {name}(Cpu *s)", "{", "    switch (s->pc) {"]
    lines += [f"    case 0x{e:08X}u: goto L_{e:08X};" for e in sorted(entries) if e in insns]
    lines += ["    default: s->halted = RT_HALT_UNKNOWN_PC; return;", "    }"]
    labels = set(entries) | continuation_labels(insns)
    for ins in insns.values():
        labels.update(ins.branches)
    order = sorted(insns)
    for i, a in enumerate(order):
        ins = insns[a]
        label = f"L_{a:08X}: " if a in labels else ""
        lines.append(f"    {label}{ins.code or ';'}")
        nxt = a + ins.size
        if ins.falls and (i + 1 == len(order) or order[i + 1] != nxt):
            if nxt in insns:
                lines.append(f"    goto L_{nxt:08X};")
            else:
                lines.append(f"    s->pc = 0x{nxt:08X}u; return;")
    missing = sorted({t for ins in insns.values() for t in ins.branches} - insns.keys())
    lines += [f"    L_{t:08X}: s->pc = 0x{t:08X}u; return;" for t in missing]
    lines.append("}")
    return "\n".join(lines) + "\n"


def continuation_labels(insns):
    """Endereços que precisam de rótulo porque a ordem não é contígua."""
    order = sorted(insns)
    return {a + insns[a].size for i, a in enumerate(order)
            if insns[a].falls and (i + 1 == len(order) or order[i + 1] != a + insns[a].size)
            and a + insns[a].size in insns}


def emit_segment(seg, funcs, outdir, per_file=400):
    table, files, chunk, part = {}, [], [], 0
    items = sorted(funcs.items())

    def flush():
        nonlocal chunk, part
        if not chunk:
            return
        fname = f"{seg.name}_{part:02d}.c"
        body = "".join(t for _, t, _ in chunk)
        rows = "".join(f"    {{0x{a:08X}u, {m}, {fn}}},\n" for fn, _, ents in chunk for a, m in ents)
        (outdir / fname).write_text(
            f'#include "rt_dispatch.h"\n\n{body}\n'
            f"const RtEntry rt_{seg.name}_{part:02d}[] = {{\n{rows}}};\n"
            f"const unsigned rt_{seg.name}_{part:02d}_n = sizeof rt_{seg.name}_{part:02d} / sizeof(RtEntry);\n")
        files.append(f"{seg.name}_{part:02d}")
        chunk, part = [], part + 1

    for (a, mode), (insns, entries) in items:
        fn = f"f_{seg.name}_{a:08X}_{'t' if mode else 'a'}"
        ents = []
        for e in sorted(entries):
            if e in insns and (e, mode) not in table:
                table[(e, mode)] = fn
                ents.append((e, mode))
        chunk.append((fn, emit_function(fn, mode, insns, entries), ents))
        if len(chunk) >= per_file:
            flush()
    flush()
    return files


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("extract", type=Path)
    ap.add_argument("-o", "--out", type=Path, default=Path("generated"))
    ap.add_argument("-s", "--symbols", type=Path, help="JSON de tools/import_symbols.py")
    args = ap.parse_args()
    manifest = json.loads((args.extract / "manifest.json").read_text())
    segments = []
    for m in manifest["segments"]:
        if m["kind"] == "arm7":   # o ARM7 (som, touch, Wi-Fi) será substituído pelo runtime
            continue
        meta = dict(m)
        segments.append(Segment(m["name"], m["addr"], (args.extract / m["file"]).read_bytes(), meta))
    statics = [s for s in segments if s.meta["kind"] == "static"]
    if args.symbols:
        symbols = json.loads(args.symbols.read_text())
        funcs = analyze_symbols(segments, symbols)
    else:
        symbols = {}
        funcs = analyze(segments, statics)

    args.out.mkdir(parents=True, exist_ok=True)
    for old in args.out.glob("*.c"):
        old.unlink()
    files, stats = [], {}
    for s in segments:
        files += emit_segment(s, funcs[s.name], args.out)
        covered = {a + i for insns, _ in funcs[s.name].values() for a, ins in insns.items() for i in range(ins.size)}
        stats[s.name] = dict(functions=len(funcs[s.name]), code_bytes=len(covered), size=len(s.data),
                             undefined=sum(ins.undefined for i, _ in funcs[s.name].values() for ins in i.values()))
    index = ['#include "rt_dispatch.h"', ""]
    index += [f"extern const RtEntry rt_{f}[];\nextern const unsigned rt_{f}_n;" for f in files]
    index += ["", "const RtChunk rt_chunks[] = {"]
    for f in files:
        seg = next(s for s in segments if s.name == f.rsplit("_", 1)[0])
        index.append(f'    {{"{seg.name}", 0x{seg.addr:08X}u, 0x{seg.end:08X}u, rt_{f}, &rt_{f}_n}},')
    index += ["};", "const unsigned rt_chunk_count = sizeof rt_chunks / sizeof rt_chunks[0];"]
    (args.out / "segments.c").write_text("\n".join(index) + "\n")
    files.append("segments")
    rows = sorted((a, seg, n) for seg, t in symbols.items() for a, _, n in t["funcs"])
    lines = ['#include "host.h"', "", "const RtSym rt_syms[] = {"]
    lines += [f'    {{0x{a:08X}u, {int(seg.startswith("ov"))}, "{n}"}},' for a, seg, n in rows]
    lines += ["    {0xFFFFFFFFu, 1, \"\"},", "};", f"const unsigned rt_sym_count = {len(rows)};"]
    (args.out / "names.c").write_text("\n".join(lines) + "\n")
    files.append("names")
    (args.out / "names.tsv").write_text("".join(f"{a:08X}\t{seg}\t{n}\n" for a, seg, n in rows))
    (args.out / "files.txt").write_text("".join(f + ".c\n" for f in files))
    (args.out / "stats.json").write_text(json.dumps(stats, indent=1))
    total = {k: sum(v[k] for v in stats.values()) for k in ("functions", "code_bytes", "size", "undefined")}
    print(f"{total['functions']} funções, {total['code_bytes']} bytes de código cobertos "
          f"de {total['size']} (o resto inclui dados), {total['undefined']} instruções não reconhecidas, "
          f"{len(files)} arquivos C")
    lost = lost_branches(segments, funcs)
    print(f"{len(lost)} desvios sem destino")
    for name, start, target in lost[:20]:
        print(f"  {name}: {start:08X} -> {target:08X}")


if __name__ == "__main__":
    main()
