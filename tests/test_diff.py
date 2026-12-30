#!/usr/bin/env python3
"""Teste diferencial: C recompilado x CPU ARM946 emulada (Unicorn).

1. instruções aleatórias ARM e Thumb (não precisa de ROM);
2. com --extract DIR, funções-folha reais do ARM9 do jogo.
Requer: pip install unicorn
"""
import argparse
import ctypes as C
import json
import random
import subprocess
import sys
import tempfile
from pathlib import Path

from unicorn import Uc, UcError, UC_ARCH_ARM, UC_MODE_ARM, UC_MODE_THUMB, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_HOOK_CODE
from unicorn.arm_const import *

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "recompiler"))
import arm2c          # noqa: E402
import recompile      # noqa: E402

RAM, RAM_SIZE = 0x02000000, 0x400000
SCRATCH, SCRATCH_SIZE = 0x02380000, 0x10000
MAGIC = 0x02300000   # endereço de retorno
REGS = [UC_ARM_REG_R0 + i for i in range(13)] + [UC_ARM_REG_SP, UC_ARM_REG_LR]


class Cpu(C.Structure):
    _fields_ = [("r", C.c_uint32 * 16)] + [(f, C.c_uint32) for f in "n z c v q pc thumb halted".split()]


HARNESS = r"""
#include <string.h>
#include "rt.h"
static uint8_t ram[0x400000];
uint32_t bad_access;
static uint8_t *at(uint32_t a, unsigned n) {
    static uint8_t sink[4];
    if (a < 0x02000000u || a + n > 0x02400000u || (a & (n - 1))) { bad_access = 1; memset(sink, 0, 4); return sink; }
    return ram + (a - 0x02000000u);
}
uint8_t *ram_ptr(void) { return ram; }
uint8_t  mem_r8(uint32_t a)  { return *at(a, 1); }
uint16_t mem_r16(uint32_t a) { uint16_t v; memcpy(&v, at(a, 2), 2); return v; }
uint32_t mem_r32(uint32_t a) { uint32_t v; memcpy(&v, at(a, 4), 4); return v; }
void mem_w8(uint32_t a, uint8_t v)   { *at(a, 1) = v; }
void mem_w16(uint32_t a, uint16_t v) { memcpy(at(a, 2), &v, 2); }
void mem_w32(uint32_t a, uint32_t v) { memcpy(at(a, 4), &v, 4); }
void rt_swi(Cpu *s, uint32_t n) { (void)n; s->halted = RT_HALT_STOP; }
uint32_t rt_mrc(Cpu *s, uint32_t i) { (void)s; (void)i; return 0; }
void rt_mcr(Cpu *s, uint32_t i, uint32_t v) { (void)s; (void)i; (void)v; }
uint32_t rt_mrs(Cpu *s, int p) { (void)s; (void)p; return 0; }
void rt_msr(Cpu *s, int p, uint32_t m, uint32_t v) { (void)s; (void)p; (void)m; (void)v; }
"""


def build(functions, tmp):
    """Compila as funções geradas numa biblioteca carregável."""
    src = tmp / "cases.c"
    src.write_text(HARNESS + "\n".join(functions))
    lib = tmp / "cases.so"
    subprocess.run(["gcc", "-std=c11", "-O1", "-shared", "-fPIC", f"-I{ROOT / 'runtime'}",
                    str(src), "-o", str(lib)], check=True)
    return C.CDLL(str(lib))


class Bench:
    def __init__(self, lib, image):
        self.lib, self.image = lib, image
        lib.ram_ptr.restype = C.c_void_p
        self.ram = lib.ram_ptr()
        self.bad = C.c_uint32.in_dll(lib, "bad_access")

    def run(self, name, mode, pc, code, regs, flags, scratch, inside, entries=()):
        """Roda nos dois lados. Devolve None (caso inválido), True ou uma descrição da diferença.

        O emulador para no primeiro endereço fora de `inside` (saída da função),
        e o C tem de sair exatamente para o mesmo endereço e modo."""
        uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB if mode else UC_MODE_ARM)
        uc.ctl_set_cpu_model(UC_CPU_ARM_946)
        uc.mem_map(RAM, RAM_SIZE)
        uc.mem_write(RAM, bytes(self.image))
        uc.mem_write(SCRATCH, scratch)
        uc.mem_write(pc, code)
        bad, left = [], []

        def check(u, access, addr, size, value, data):
            if addr & (size - 1):
                bad.append(addr)

        def step(u, addr, size, data):
            if addr not in inside:
                left.append(addr)
                u.emu_stop()
        uc.hook_add(UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, check)
        uc.hook_add(UC_HOOK_CODE, step)
        cpsr = (uc.reg_read(UC_ARM_REG_CPSR) & 0x07FFFFFF) | sum(f << (31 - i) for i, f in enumerate(flags))
        uc.reg_write(UC_ARM_REG_CPSR, cpsr)
        for reg, val in zip(REGS, regs):
            uc.reg_write(reg, val)
        try:
            uc.emu_start(pc | mode, 0xFFFFFFFC, count=20000)
        except UcError:
            # saída para um endereço não mapeado (ex.: ITCM) falha na busca
            if uc.reg_read(UC_ARM_REG_PC) in inside:
                return None
            left.append(uc.reg_read(UC_ARM_REG_PC))
        if bad or not left:
            return None

        C.memmove(self.ram, bytes(self.image), RAM_SIZE)
        C.memmove(self.ram + SCRATCH - RAM, scratch, SCRATCH_SIZE)
        C.memmove(self.ram + pc - RAM, code, len(code))
        cpu = Cpu()
        for i, val in enumerate(regs):
            cpu.r[i] = val
        cpu.n, cpu.z, cpu.c, cpu.v = flags[:4]
        cpu.pc, cpu.thumb = pc, mode
        self.bad.value = 0
        getattr(self.lib, name)(C.byref(cpu))
        for _ in range(2000):   # como o despachante: reentra em casos de switch
            if cpu.halted or cpu.thumb != mode or cpu.pc not in entries:
                break
            getattr(self.lib, name)(C.byref(cpu))
        if self.bad.value:
            return None
        if inside != {pc}:   # funções: conferir o destino da saída
            exit_state = (left[0], uc.reg_read(UC_ARM_REG_CPSR) >> 5 & 1)
            if cpu.halted or (cpu.pc, cpu.thumb) != exit_state:
                return f"saída: emu={exit_state[0]:#x}/{exit_state[1]} c={cpu.pc:#x}/{cpu.thumb} halted={cpu.halted}"

        cpsr = uc.reg_read(UC_ARM_REG_CPSR)
        want = [uc.reg_read(r) for r in REGS] + [cpsr >> b & 1 for b in (31, 30, 29, 28, 27)]
        got = list(cpu.r[:15]) + [cpu.n, cpu.z, cpu.c, cpu.v, cpu.q]
        if want != got:
            names = [f"r{i}" for i in range(15)] + list("NZCVQ")
            return ", ".join(f"{n}: emu={a:#x} c={b:#x}" for n, a, b in zip(names, want, got) if a != b)
        mine = C.string_at(self.ram + SCRATCH - RAM, SCRATCH_SIZE)
        if bytes(uc.mem_read(SCRATCH, SCRATCH_SIZE)) != mine:
            return "memória diferente"
        return True


# ---------------------------------------------------- casos por instrução ----

def random_arm(rng):
    """Instrução ARM válida e previsível, sem PC nem desvios."""
    reg = lambda: rng.randrange(13)
    cond = rng.choice([14] * 6 + list(range(14)))
    kind = rng.choice("dp_imm dp_shift dp_reg mul mull dsp qadd clz ldr ldrr half dual ldm".split())
    rn, rd, rs, rm = reg(), reg(), reg(), reg()
    bits = lambda n: rng.getrandbits(n)
    mem = {}
    if kind.startswith("dp"):
        op, s = rng.randrange(16), bits(1)
        if 8 <= op <= 11:
            s = 1
        w = op << 21 | s << 20 | rn << 16 | rd << 12
        if kind == "dp_imm":
            w |= 1 << 25 | bits(12)
        elif kind == "dp_shift":
            w |= bits(5) << 7 | bits(2) << 5 | rm
        else:
            w |= rs << 8 | bits(2) << 5 | 0x10 | rm
    elif kind == "mul":
        w = bits(2) << 20 | rn << 16 | rd << 12 | rs << 8 | 0x90 | rm
    elif kind == "mull":
        rd, rn = rng.sample(range(13), 2)
        w = 0x00800000 | bits(3) << 20 | rn << 16 | rd << 12 | rs << 8 | 0x90 | rm
    elif kind == "dsp":
        rd, rn = rng.sample(range(13), 2)
        w = 0x01000080 | bits(2) << 21 | rn << 16 | rd << 12 | rs << 8 | bits(2) << 5 | rm
    elif kind == "qadd":
        w = 0x01000050 | bits(2) << 21 | rn << 16 | rd << 12 | rm
    elif kind == "clz":
        w = 0x016F0F10 | rd << 12 | rm
    else:
        rn, rm, rd = rng.sample(range(0, 12, 2), 3)
        mem[rn] = SCRATCH + 0x8000 + rng.randrange(-64, 64) * 4
        mem[rm] = rng.randrange(0, 64) * 4
        p, u, wb = bits(1), bits(1), bits(1)
        if not p:
            wb = 0
        load = bits(1)
        if kind in ("ldr", "ldrr"):
            b = bits(1)
            w = 0x04000000 | p << 24 | u << 23 | b << 22 | wb << 21 | load << 20 | rn << 16 | rd << 12
            off = rng.randrange(0, 1024) * 4 + (rng.randrange(4) if b else 0)
            w |= off if kind == "ldr" else 1 << 25 | rng.choice([0, 1, 2]) << 7 | rm
        elif kind == "half":
            sh = rng.choice([1, 2, 3]) if load else 1
            w = p << 24 | u << 23 | wb << 21 | load << 20 | rn << 16 | rd << 12 | 0x90 | sh << 5
            off = rng.randrange(0, 60) * 4
            w |= 1 << 22 | (off >> 4) << 8 | off & 15 if bits(1) else rm
        elif kind == "dual":
            off = rng.randrange(0, 30) * 4
            w = p << 24 | u << 23 | 1 << 22 | wb << 21 | rn << 16 | rd << 12 | 0xD0 | bits(1) << 5
            w |= (off >> 4) << 8 | off & 15
        else:
            regs = rng.getrandbits(13) & ~(1 << rn) or 1 << ((rn + 1) % 13)
            w = 0x08000000 | p << 24 | u << 23 | bits(1) << 21 | load << 20 | rn << 16 | regs
    return (cond << 28 | w) & 0xFFFFFFFF, mem


def random_thumb(rng):
    """Instrução Thumb sem desvios, com endereços de memória válidos."""
    while True:
        h = rng.getrandbits(16)
        top5 = h >> 11
        if top5 >= 0x1A or h >> 8 == 0x47 or h >> 8 == 0xBD:   # desvios, BL, SWI
            continue
        if h >> 12 == 11 and not (h >> 8 == 0xB0 or h & 0xF600 == 0xB400):
            continue
        if h >> 8 in (0x44, 0x46) and (h & 0x87) == 0x87:       # ADD/MOV PC
            continue
        if h >> 10 == 0x11 and ((h >> 3 & 15) == 15 or (h & 7 | h >> 4 & 8) == 15):
            continue
        if h >> 8 == 0x45 and not (h & 0x80 or h & 0x40):       # CMP baixo/baixo: imprevisível
            continue
        mem = {}
        if h >> 12 == 5:
            rb, ro = h >> 3 & 7, h >> 6 & 7
            if rb == ro:
                continue
            mem = {rb: SCRATCH + 0x8000, ro: rng.randrange(64) * 4}
        elif h >> 13 == 3 or h >> 12 == 8:
            mem = {h >> 3 & 7: SCRATCH + 0x8000}
        elif h >> 12 == 12:
            rb = h >> 8 & 7
            if not h & 0xFF or h >> rb & 1:
                continue
            mem = {rb: SCRATCH + 0x8000}
        elif h & 0xF600 == 0xB400 and not h & 0x1FF:
            continue
        return h, mem


def test_instructions(count, seed, tmp):
    rng = random.Random(seed)
    cases, funcs = [], []
    pc = 0x02001000
    for mode in (0, 1):
        for i in range(count):
            word, mem = (random_thumb if mode else random_arm)(rng)
            ins = arm2c.thumb(pc, word) if mode else arm2c.arm(pc, word)
            if ins.undefined:
                continue
            name = f"t{mode}_{i}"
            funcs.append(f"void {name}(Cpu *s) {{ {ins.code or ';'} }}")
            cases.append((name, mode, word, mem, ins.size))
    bench = Bench(build(funcs, tmp), bytearray(RAM_SIZE))
    ran, failures = 0, []
    for name, mode, word, mem, size in cases:
        regs = [rng.choice([0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, rng.getrandbits(32)]) for _ in range(15)]
        regs[13] = SCRATCH + 0xC000
        for r, v in mem.items():
            regs[r] = v
        flags = [rng.getrandbits(1) for _ in range(4)] + [0]
        result = bench.run(name, mode, pc, word.to_bytes(size, "little"), regs, flags,
                           rng.randbytes(SCRATCH_SIZE), {pc})
        if result is None:
            continue
        ran += 1
        if result is not True:
            failures.append(f"{'thumb' if mode else 'arm'} {word:#010x}: {result}")
    return ran, failures


# ------------------------------------------------ funções reais do jogo ----

def test_functions(extract, limit, seed, tmp):
    rng = random.Random(seed)
    manifest = json.loads((extract / "manifest.json").read_text())
    segs = [recompile.Segment(m["name"], m["addr"], (extract / m["file"]).read_bytes(), m)
            for m in manifest["segments"] if m["kind"] == "static"]
    funcs = recompile.analyze(segs, segs)
    arm9 = next(s for s in segs if s.name == "arm9")
    image = bytearray(RAM_SIZE)
    image[arm9.addr - RAM:arm9.end - RAM] = arm9.data

    leaves = [(a, mode, ins, ent) for (a, mode), (ins, ent) in funcs["arm9"].items()
              if len(ins) > 3 and not any(i.calls or i.returns_to or i.undefined or "rt_m" in i.code for i in ins.values())]
    rng.shuffle(leaves)
    leaves = leaves[:limit]
    bench = Bench(build([recompile.emit_function(f"f_{a:08X}_{m}", m, ins, ent).replace("static void", "void")
                         for a, m, ins, ent in leaves], tmp), image)
    ran, tested, failures = 0, 0, []
    for a, mode, ins, ent in leaves:
        hit = False
        for _ in range(6):
            regs = [rng.choice([0, 1, 2, 7, 100, SCRATCH + rng.randrange(0x1000, 0xE000, 4)]) for _ in range(15)]
            regs[13], regs[14] = SCRATCH + 0xF000, MAGIC | mode
            scratch = b"".join(rng.choice([rng.randrange(256), SCRATCH + rng.randrange(0x1000, 0xE000, 4)])
                               .to_bytes(4, "little") for _ in range(SCRATCH_SIZE // 4))
            result = bench.run(f"f_{a:08X}_{mode}", mode, a, arm9.data[a - arm9.addr:a - arm9.addr + 2],
                               regs, [0, 0, 0, 0, 0], scratch, set(ins), ent - {a})
            if result is None:
                continue
            ran += 1
            hit = True
            if result is not True:
                failures.append(f"função {a:#010x} ({'thumb' if mode else 'arm'}): {result}")
                break
        tested += hit
    return tested, ran, failures


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--count", type=int, default=5000, help="instruções por modo")
    ap.add_argument("--functions", type=int, default=1500)
    ap.add_argument("--extract", type=Path)
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()
    failures = []
    with tempfile.TemporaryDirectory() as d:
        ran, bad = test_instructions(args.count, args.seed, Path(d))
        print(f"instruções: {ran} casos comparados, {len(bad)} diferenças")
        failures += bad
    if args.extract:
        with tempfile.TemporaryDirectory() as d:
            tested, ran, bad = test_functions(args.extract, args.functions, args.seed, Path(d))
            print(f"funções do jogo: {tested} funções, {ran} execuções comparadas, {len(bad)} diferenças")
            failures += bad
    for f in failures[:25]:
        print("  " + f)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
