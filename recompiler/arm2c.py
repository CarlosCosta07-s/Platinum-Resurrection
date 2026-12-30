"""Tradução de instruções ARMv5TE (ARM e Thumb) para C.

Cada função de tradução devolve um `Insn`: o código C e como o fluxo continua.
Desvios que saem da função escrevem cpu->pc e retornam ao despachante.
"""
from dataclasses import dataclass, field


@dataclass
class Insn:
    code: str
    size: int
    falls: bool = True                 # pode continuar na próxima instrução
    branches: list = field(default_factory=list)   # destinos locais (mesma função)
    calls: list = field(default_factory=list)      # (destino, thumb) de outras funções
    returns_to: int = None             # endereço de retorno de uma chamada
    undefined: bool = False


CONDS = ["s->z", "!s->z", "s->c", "!s->c", "s->n", "!s->n", "s->v", "!s->v",
         "(s->c && !s->z)", "(!s->c || s->z)", "(s->n == s->v)", "(s->n != s->v)",
         "(!s->z && s->n == s->v)", "(s->z || s->n != s->v)"]


def U(x):
    return f"0x{x & 0xFFFFFFFF:08X}u"


def sext(x, bits):
    return x - (1 << bits) if x >> (bits - 1) & 1 else x


def undefined(addr, size, word):
    return Insn(f"s->pc = {U(addr)}; s->halted = RT_HALT_UNDEFINED; return; /* {word:#x} */",
                size, falls=False, undefined=True)


def interwork(expr):
    """Desvio para endereço calculado; o bit 0 escolhe Thumb."""
    return f"{{ uint32_t t = {expr}; s->thumb = t & 1; s->pc = t & ~1u; return; }}"


def jump_same_mode(expr, mask):
    return f"{{ s->pc = ({expr}) & {mask}; return; }}"


def call(target_expr, ret, thumb_ret, exchange):
    lr = ret | thumb_ret
    if exchange:  # alvo em registrador: ler antes de sobrescrever LR
        return f"{{ uint32_t t = {target_expr}; s->r[14] = {U(lr)}; s->thumb = t & 1; s->pc = t & ~1u; return; }}"
    return f"s->r[14] = {U(lr)}; {target_expr} return;"


def block_transfer(rn, regs, load, pre, up, wb, pc_value):
    """LDM/STM (e PUSH/POP). `regs` é a máscara de 16 bits."""
    idx = [i for i in range(16) if regs >> i & 1]
    n = len(idx) * 4 if idx else 0x40
    start = (4 if pre else 0) if up else (-n + (0 if pre else 4))
    out = [f"uint32_t base = s->r[{rn}];",
           f"uint32_t a = (base + {U(start)}) & ~3u;",
           f"uint32_t nb = base {'+' if up else '-'} {n}u;"]
    pc_load = False
    for i in idx:
        if load:
            if i == 15:
                out.append("uint32_t newpc = mem_r32(a); a += 4;")
                pc_load = True
            else:
                out.append(f"s->r[{i}] = mem_r32(a); a += 4;")
        else:
            val = U(pc_value) if i == 15 else ("base" if i == rn else f"s->r[{i}]")
            out.append(f"mem_w32(a, {val}); a += 4;")
    if wb:
        in_list = bool(regs >> rn & 1)
        # ARMv5: em LDM com a base na lista, o writeback só vale se ela for o
        # único registrador ou não for o último.
        if not load or not in_list or regs == 1 << rn or (regs >> (rn + 1)):
            out.append(f"s->r[{rn}] = nb;")
    out.append("(void)nb;")
    if pc_load:
        out.append(interwork("newpc"))
    return "{ " + " ".join(out) + " }", pc_load


# ------------------------------------------------------------------ ARM ----

def arm(addr, w):
    cond = w >> 28
    if cond == 15:
        if w & 0x0E000000 == 0x0A000000:  # BLX imediato
            target = (addr + 8 + (sext(w & 0xFFFFFF, 24) << 2) + ((w >> 23) & 2)) & 0xFFFFFFFF
            code = call(f"s->thumb = 1; s->pc = {U(target)};", addr + 4, 0, False)
            return Insn(code, 4, falls=False, calls=[(target, 1)], returns_to=addr + 4)
        if w & 0x0D70F000 == 0x0550F000:   # PLD
            return Insn("", 4)
        return undefined(addr, 4, w)
    ins = arm_body(addr, w, cond)
    if cond != 14 and not ins.undefined:
        ins.code = f"if ({CONDS[cond]}) {{ {ins.code} }}"
        ins.falls = True
    return ins


def arm_body(addr, w, cond):
    rn, rd, rs, rm = w >> 16 & 15, w >> 12 & 15, w >> 8 & 15, w & 15
    pc = addr + 8

    def R(i, pcv=pc):
        return U(pcv) if i == 15 else f"s->r[{i}]"

    top = w >> 25 & 7

    if top == 5:  # B / BL
        target = (pc + (sext(w & 0xFFFFFF, 24) << 2)) & 0xFFFFFFFF
        if w >> 24 & 1:
            code = call(f"s->pc = {U(target)};", addr + 4, 0, False)
            return Insn(code, 4, falls=False, calls=[(target, 0)], returns_to=addr + 4)
        return Insn(f"goto L_{target:08X};", 4, falls=False, branches=[target])

    if top == 4:  # LDM / STM
        if w >> 22 & 1:           # variantes com bit S (só em código de exceção)
            return undefined(addr, 4, w)
        load = w >> 20 & 1
        code, pc_load = block_transfer(rn, w & 0xFFFF, load, w >> 24 & 1, w >> 23 & 1, w >> 21 & 1, addr + 8)
        return Insn(code, 4, falls=not pc_load)

    if top in (2, 3):  # LDR / STR
        if top == 3 and w & 0x10:
            return undefined(addr, 4, w)
        p, up, byte, wbit, load = (w >> b & 1 for b in (24, 23, 22, 21, 20))
        if top == 2:
            off = U(w & 0xFFF)
        else:
            off = shifter_imm(R(rm), w >> 5 & 3, w >> 7 & 31)[0]
        return single(addr, rn, rd, off, p, up, wbit, load, "b" if byte else "w", R(rn))

    if top == 7:
        if w >> 24 & 1:
            return Insn(f"rt_swi(s, {w & 0xFFFFFF:#x}); if (s->halted) {{ s->pc = {U(addr + 4)}; return; }}", 4)
        if w & 0x10:
            if w >> 20 & 1:
                if rd == 15:
                    return Insn(f"{{ uint32_t t = rt_mrc(s, {U(w)}); s->n = t >> 31; s->z = t >> 30 & 1; "
                                "s->c = t >> 29 & 1; s->v = t >> 28 & 1; }", 4)
                return Insn(f"s->r[{rd}] = rt_mrc(s, {U(w)});", 4)
            return Insn(f"rt_mcr(s, {U(w)}, {R(rd, addr + 12)});", 4)
        return undefined(addr, 4, w)

    if top == 6:
        return undefined(addr, 4, w)

    # top 0 e 1: processamento de dados e extensões
    if top == 0 and w & 0x90 == 0x90:
        return mul_or_extra(addr, w, rn, rd, rs, rm, R)

    op = w >> 21 & 15
    sbit = w >> 20 & 1
    if 8 <= op <= 11 and not sbit:
        return misc(addr, w, top, rn, rd, rs, rm, R)

    carry_stmt = ""
    if top == 1:
        imm, rot = w & 0xFF, (w >> 8 & 15) * 2
        val = ((imm >> rot) | (imm << (32 - rot))) & 0xFFFFFFFF if rot else imm
        op2 = U(val)
        cexpr = str(val >> 31) if rot else "s->c"
    elif w & 0x10:  # deslocamento por registrador: PC vale +12
        fn = ["lsl_r", "lsr_r", "asr_r", "ror_r"][w >> 5 & 3]
        carry_stmt = f"uint32_t co = s->c; uint32_t op2 = {fn}({R(rm, addr + 12)}, {R(rs, addr + 12)} & 0xFF, &co); "
        op2, cexpr, pc = "op2", "co", addr + 12
    else:
        op2, cexpr = shifter_imm(R(rm), w >> 5 & 3, w >> 7 & 31)
    return data_proc(op, sbit, rd, R(rn, pc), op2, cexpr, carry_stmt)


def shifter_imm(v, kind, amount):
    """(valor, carry) para deslocamento por imediato."""
    if kind == 0:
        return (v, "s->c") if amount == 0 else (f"({v} << {amount})", f"(({v} >> {32 - amount}) & 1)")
    if kind == 1:
        if amount == 0:
            return "0u", f"({v} >> 31)"
        return f"({v} >> {amount})", f"(({v} >> {amount - 1}) & 1)"
    if kind == 2:
        if amount == 0:
            return f"((uint32_t)((int32_t){v} >> 31))", f"({v} >> 31)"
        return f"((uint32_t)((int32_t){v} >> {amount}))", f"(({v} >> {amount - 1}) & 1)"
    if amount == 0:  # RRX
        return f"((s->c << 31) | ({v} >> 1))", f"({v} & 1)"
    return f"ror32({v}, {amount})", f"(({v} >> {amount - 1}) & 1)"


def data_proc(op, sbit, rd, a, b, carry, pre):
    test = 8 <= op <= 11
    logical = op in (0, 1, 8, 9, 12, 13, 14, 15)
    body = f"{pre}uint32_t a = {a}, b = {b}; (void)a; "
    if logical:
        expr = {0: "a & b", 1: "a ^ b", 8: "a & b", 9: "a ^ b", 12: "a | b",
                13: "b", 14: "a & ~b", 15: "~b"}[op]
        if sbit:
            body += f"uint32_t nc = {carry}; "
        body += f"uint32_t r = {expr}; "
        if sbit:
            body += "set_nz(s, r); s->c = nc; "
    else:
        args = {2: ("a", "~b", "1u"), 3: ("b", "~a", "1u"), 4: ("a", "b", "0u"),
                5: ("a", "b", "s->c"), 6: ("a", "~b", "s->c"), 7: ("b", "~a", "s->c"),
                10: ("a", "~b", "1u"), 11: ("a", "b", "0u")}[op]
        x, y, c = args
        body += (f"uint32_t r = adc_f(s, {x}, {y}, {c}); " if sbit
                 else f"uint32_t r = {x} + {y} + {c}; ")
    falls = True
    if test:
        body += "(void)r;"
    elif rd == 15:
        if sbit:
            return Insn("s->halted = RT_HALT_UNDEFINED; return;", 4, falls=False, undefined=True)
        body += jump_same_mode("r", "~3u")
        falls = False
    else:
        body += f"s->r[{rd}] = r;"
    return Insn("{ " + body + " }", 4, falls=falls)


def single(addr, rn, rd, off, p, up, wbit, load, width, base):
    """LDR/STR de um registrador, todos os modos de endereçamento."""
    sign = "+" if up else "-"
    out = [f"uint32_t base = {base};", f"uint32_t off = {off};"]
    out.append(f"uint32_t a = {'base ' + sign + ' off' if p else 'base'};")
    wb = (not p) or wbit
    newbase = f"base {sign} off"
    falls = True
    if load:
        fn = {"w": "ldr_rot(a)", "b": "mem_r8(a)", "h": "mem_r16(a & ~1u)",
              "sb": "(uint32_t)(int32_t)(int8_t)mem_r8(a)",
              "sh": "(uint32_t)(int32_t)(int16_t)mem_r16(a & ~1u)"}[width]
        out.append(f"uint32_t val = {fn};")
        if wb:
            out.append(f"s->r[{rn}] = {newbase};")
        if rd == 15:
            out.append(interwork("val"))
            falls = False
        else:
            out.append(f"s->r[{rd}] = val;")
    else:
        val = U(addr + 12) if rd == 15 else f"s->r[{rd}]"
        store = {"w": f"mem_w32(a & ~3u, {val});", "b": f"mem_w8(a, (uint8_t){val});",
                 "h": f"mem_w16(a & ~1u, (uint16_t){val});"}[width]
        out.append(store)
        if wb:
            out.append(f"s->r[{rn}] = {newbase};")
    return Insn("{ " + " ".join(out) + " }", 4, falls=falls)


def mul_or_extra(addr, w, rn, rd, rs, rm, R):
    sh = w >> 5 & 3
    if sh == 0:
        op = w >> 21 & 7
        sbit = w >> 20 & 1
        if w >> 24 & 1:  # SWP / SWPB
            if w & 0x00B00F00:
                return undefined(addr, 4, w)
            a = R(rn)
            if w >> 22 & 1:
                return Insn(f"{{ uint32_t a = {a}; uint32_t t = mem_r8(a); mem_w8(a, (uint8_t){R(rm)}); s->r[{rd}] = t; }}", 4)
            return Insn(f"{{ uint32_t a = {a}; uint32_t t = ldr_rot(a); mem_w32(a & ~3u, {R(rm)}); s->r[{rd}] = t; }}", 4)
        d = w >> 16 & 15   # em multiplicações: Rd em 19-16, Rn em 15-12
        if op in (0, 1):
            expr = f"s->r[{rm}] * s->r[{rs}]" + (f" + s->r[{rd}]" if op else "")
            nz = " set_nz(s, r);" if sbit else ""
            return Insn(f"{{ uint32_t r = {expr};{nz} s->r[{d}] = r; }}", 4)
        if op >= 4:
            signed, acc = op >= 6, op & 1
            cast = "(int64_t)(int32_t)" if signed else "(uint64_t)"
            code = f"{{ uint64_t r = (uint64_t)({cast}s->r[{rm}] * {cast}s->r[{rs}]); "
            if acc:
                code += f"r += ((uint64_t)s->r[{d}] << 32) | s->r[{rd}]; "
            code += f"s->r[{rd}] = (uint32_t)r; s->r[{d}] = (uint32_t)(r >> 32); "
            if sbit:
                code += "s->n = (uint32_t)(r >> 63); s->z = r == 0; "
            return Insn(code + "}", 4)
        return undefined(addr, 4, w)
    p, up, imm, wbit, load = (w >> b & 1 for b in (24, 23, 22, 21, 20))
    off = U((rs << 4) | rm) if imm else R(rm)
    if load:
        width = {1: "h", 2: "sb", 3: "sh"}[sh]
        return single(addr, rn, rd, off, p, up, wbit, 1, width, R(rn))
    if sh == 1:
        return single(addr, rn, rd, off, p, up, wbit, 0, "h", R(rn))
    # LDRD (sh=2) / STRD (sh=3)
    if rd & 1 or rd == 14:
        return undefined(addr, 4, w)
    sign = "+" if up else "-"
    out = [f"uint32_t base = {R(rn)};", f"uint32_t off = {off};",
           f"uint32_t a = {'base ' + sign + ' off' if p else 'base'};"]
    wb = f"s->r[{rn}] = base {sign} off;" if (not p or wbit) else ""
    if sh == 2:
        out += ["uint32_t lo = mem_r32(a & ~3u), hi = mem_r32((a & ~3u) + 4);",
                wb, f"s->r[{rd}] = lo; s->r[{rd + 1}] = hi;"]
    else:
        out += [f"mem_w32(a & ~3u, s->r[{rd}]); mem_w32((a & ~3u) + 4, s->r[{rd + 1}]);", wb]
    return Insn("{ " + " ".join(x for x in out if x) + " }", 4)


def misc(addr, w, top, rn, rd, rs, rm, R):
    """Espaço dos opcodes de teste sem S: MRS/MSR, BX, CLZ, DSP."""
    op = w >> 21 & 3
    low = w >> 4 & 15
    spsr = w >> 22 & 1
    if top == 1:
        if not w >> 21 & 1:
            return undefined(addr, 4, w)
        imm, rot = w & 0xFF, (w >> 8 & 15) * 2
        val = ((imm >> rot) | (imm << (32 - rot))) & 0xFFFFFFFF if rot else imm
        return Insn(f"rt_msr(s, {spsr}, {rn}u, {U(val)});", 4)
    if low == 0:
        if w >> 21 & 1:
            return Insn(f"rt_msr(s, {spsr}, {rn}u, {R(rm)});", 4)
        return Insn(f"s->r[{rd}] = rt_mrs(s, {spsr});", 4)
    if low == 1 and op == 1:  # BX
        if rm == 15:
            return Insn(interwork(U(addr + 8)), 4, falls=False)
        return Insn(interwork(f"s->r[{rm}]"), 4, falls=False)
    if low == 1 and op == 3:
        return Insn(f"s->r[{rd}] = clz32(s->r[{rm}]);", 4)
    if low == 3 and op == 1:  # BLX registrador
        return Insn(call(f"s->r[{rm}]", addr + 4, 0, True), 4, falls=False, returns_to=addr + 4)
    if low == 5:  # QADD, QSUB, QDADD, QDSUB
        b = f"(int64_t)(int32_t)s->r[{rn}]"
        if op & 2:
            b = f"(int64_t)(int32_t)sat32(s, 2 * {b})"
        sign = "-" if op & 1 else "+"
        return Insn(f"s->r[{rd}] = sat32(s, (int64_t)(int32_t)s->r[{rm}] {sign} {b});", 4)
    if low & 9 == 8:  # multiplicações 16 bits; Rd em 19-16
        x, y = w >> 5 & 1, w >> 6 & 1
        d = rn
        half = lambda reg, top_: f"(int32_t)(int16_t)(s->r[{reg}] >> {16 if top_ else 0})"
        bx, by = half(rm, x), half(rs, y)
        if op == 0:
            return Insn(f"s->r[{d}] = add_q(s, (uint32_t)({bx} * {by}), s->r[{rd}]);", 4)
        if op == 1:
            prod = f"(uint32_t)(((int64_t)(int32_t)s->r[{rm}] * {by}) >> 16)"
            if x:
                return Insn(f"s->r[{d}] = {prod};", 4)
            return Insn(f"s->r[{d}] = add_q(s, {prod}, s->r[{rd}]);", 4)
        if op == 2:
            return Insn(f"{{ uint64_t r = (((uint64_t)s->r[{d}] << 32) | s->r[{rd}]) + (uint64_t)(int64_t)({bx} * {by}); "
                        f"s->r[{rd}] = (uint32_t)r; s->r[{d}] = (uint32_t)(r >> 32); }}", 4)
        return Insn(f"s->r[{d}] = (uint32_t)({bx} * {by});", 4)
    return undefined(addr, 4, w)


# ---------------------------------------------------------------- Thumb ----

def thumb(addr, h, h2=None):
    pc = addr + 4
    rd, rs = h & 7, h >> 3 & 7
    top = h >> 11

    def R(i):
        return U(pc) if i == 15 else f"s->r[{i}]"

    def I(code, **kw):
        return Insn(code, 2, **kw)

    def alu(op, d, a, b, carry="s->c", pre=""):
        ins = data_proc(op, 1, d, a, b, carry, pre)
        ins.size = 2
        return ins

    def mem(load, width, d, base, off):
        ins = single(addr, -1, d, off, 1, 1, 0, load, width, base)
        ins.size = 2
        return ins

    if top < 3:  # LSL/LSR/ASR imediato
        val, carry = shifter_imm(f"s->r[{rs}]", top, h >> 6 & 31)
        return alu(13, rd, "0u", val, carry)
    if top == 3:  # ADD/SUB registrador ou imediato de 3 bits
        b = U(h >> 6 & 7) if h >> 10 & 1 else f"s->r[{h >> 6 & 7}]"
        return alu(2 if h >> 9 & 1 else 4, rd, f"s->r[{rs}]", b)
    if top < 8:  # MOV/CMP/ADD/SUB imediato de 8 bits
        d, imm = h >> 8 & 7, U(h & 0xFF)
        return alu([13, 10, 4, 2][top - 4], d, f"s->r[{d}]", imm)
    if h >> 10 == 0x10:  # ALU
        op = h >> 6 & 15
        a, b = f"s->r[{rd}]", f"s->r[{rs}]"
        if op in (2, 3, 4, 7):
            fn = {2: "lsl_r", 3: "lsr_r", 4: "asr_r", 7: "ror_r"}[op]
            pre = f"uint32_t co = s->c; uint32_t v2 = {fn}({a}, {b} & 0xFF, &co); "
            return alu(13, rd, "0u", "v2", "co", pre)
        if op == 9:
            return alu(3, rd, b, "0u")          # NEG = 0 - Rs
        if op == 13:
            return I(f"{{ uint32_t r = {a} * {b}; set_nz(s, r); s->r[{rd}] = r; }}")
        arm_op = {0: 0, 1: 1, 5: 5, 6: 6, 8: 8, 10: 10, 11: 11, 12: 12, 14: 14, 15: 15}[op]
        return alu(arm_op, rd, a, b)
    if h >> 10 == 0x11:  # registradores altos, BX, BLX
        op = h >> 8 & 3
        d = rd | (h >> 4 & 8)
        m = h >> 3 & 15
        if op == 3:
            if h & 0x80:
                return I(call(R(m), addr + 2, 1, True), falls=False, returns_to=addr + 2)
            return I(interwork(R(m)), falls=False)
        if op == 1:
            return alu(10, 0, R(d), R(m))
        expr = f"{R(d)} + {R(m)}" if op == 0 else R(m)
        if d == 15:
            return I(jump_same_mode(expr, "~1u"), falls=False)
        return I(f"s->r[{d}] = {expr};")
    if top == 9:  # LDR relativo ao PC
        a = (pc & ~3) + (h & 0xFF) * 4
        return I(f"s->r[{h >> 8 & 7}] = mem_r32({U(a)});")
    if h >> 12 == 5:  # load/store com offset em registrador
        width, load = [("w", 0), ("h", 0), ("b", 0), ("sb", 1), ("w", 1), ("h", 1), ("b", 1), ("sh", 1)][h >> 9 & 7]
        return mem(load, width, rd, f"s->r[{rs}]", f"s->r[{h >> 6 & 7}]")
    if h >> 13 == 3:  # LDR/STR(B) offset imediato
        byte, load, imm = h >> 12 & 1, h >> 11 & 1, h >> 6 & 31
        return mem(load, "b" if byte else "w", rd, f"s->r[{rs}]", U(imm if byte else imm * 4))
    if h >> 12 == 8:
        return mem(h >> 11 & 1, "h", rd, f"s->r[{rs}]", U((h >> 6 & 31) * 2))
    if h >> 12 == 9:
        return mem(h >> 11 & 1, "w", h >> 8 & 7, "s->r[13]", U((h & 0xFF) * 4))
    if h >> 12 == 10:  # ADD Rd, PC/SP, #imm
        base = "s->r[13]" if h >> 11 & 1 else U(pc & ~3)
        return I(f"s->r[{h >> 8 & 7}] = {base} + {(h & 0xFF) * 4}u;")
    if h >> 8 == 0xB0:
        return I(f"s->r[13] {'-' if h & 0x80 else '+'}= {(h & 0x7F) * 4}u;")
    if h & 0xF600 == 0xB400:  # PUSH / POP
        load = h >> 11 & 1
        regs = h & 0xFF
        if h >> 8 & 1:
            regs |= 1 << (15 if load else 14)
        code, pc_load = block_transfer(13, regs, load, 0 if load else 1, 1 if load else 0, 1, 0)
        return I(code, falls=not pc_load)
    if h >> 12 == 12:  # LDMIA / STMIA
        load, base, regs = h >> 11 & 1, h >> 8 & 7, h & 0xFF
        wb = not (load and regs >> base & 1)
        code, _ = block_transfer(base, regs, load, 0, 1, wb, 0)
        return I(code)
    if h >> 12 == 13:
        cond = h >> 8 & 15
        if cond == 15:
            return I(f"rt_swi(s, {h & 0xFF:#x}); if (s->halted) {{ s->pc = {U(addr + 2)}; return; }}")
        if cond == 14:
            return undefined(addr, 2, h)
        t = (pc + sext(h & 0xFF, 8) * 2) & 0xFFFFFFFF
        return I(f"if ({CONDS[cond]}) goto L_{t:08X};", branches=[t])
    if top == 0x1C:
        t = (pc + sext(h & 0x7FF, 11) * 2) & 0xFFFFFFFF
        return I(f"goto L_{t:08X};", falls=False, branches=[t])
    if top == 0x1E and h2 is not None and h2 >> 11 in (0x1F, 0x1D):  # BL / BLX (par)
        base = pc + (sext(h & 0x7FF, 11) << 12)
        target = (base + (h2 & 0x7FF) * 2) & 0xFFFFFFFF
        mode = 1
        if h2 >> 11 == 0x1D:
            target &= ~3
            mode = 0
        code = call(f"s->thumb = {mode}; s->pc = {U(target)};", addr + 4, 1, False)
        return Insn(code, 4, falls=False, calls=[(target, mode)], returns_to=addr + 4)
    return undefined(addr, 2, h)
