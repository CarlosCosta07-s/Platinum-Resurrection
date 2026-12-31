/* Estado da CPU e operações que o C recompilado usa. */
#ifndef PLAT_RT_H
#define PLAT_RT_H
#include <stdint.h>

typedef struct Cpu {
    uint32_t r[16];           /* r[15] só é usado como destino de desvio */
    uint32_t n, z, c, v, q;   /* flags, cada uma 0 ou 1 */
    uint32_t pc;              /* próximo endereço a executar */
    uint32_t thumb;           /* 1 = modo Thumb */
    uint32_t halted;          /* != 0 para o despachante (RT_HALT_*) */
    uint32_t ctrl;            /* CPSR sem as flags: modo, T, F, I */
    uint32_t bank[6][3];      /* r13, r14 e SPSR de cada modo */
} Cpu;

enum { RT_HALT_STOP = 1, RT_HALT_UNKNOWN_PC, RT_HALT_UNDEFINED };

/* Fornecidas pelo hospedeiro (memória e hardware do DS). */
uint8_t  mem_r8(uint32_t a);
uint16_t mem_r16(uint32_t a);
uint32_t mem_r32(uint32_t a);
void mem_w8(uint32_t a, uint8_t v);
void mem_w16(uint32_t a, uint16_t v);
void mem_w32(uint32_t a, uint32_t v);
void rt_swi(Cpu *cpu, uint32_t number);
uint32_t rt_mrc(Cpu *cpu, uint32_t insn);
void rt_mcr(Cpu *cpu, uint32_t insn, uint32_t value);
uint32_t rt_mrs(Cpu *cpu, int spsr);
void rt_msr(Cpu *cpu, int spsr, uint32_t mask, uint32_t value);

static inline uint32_t ror32(uint32_t x, uint32_t n) { n &= 31; return n ? (x >> n) | (x << (32 - n)) : x; }
static inline uint32_t clz32(uint32_t x) { uint32_t n = 0; if (!x) return 32; while (!(x & 0x80000000u)) { x <<= 1; n++; } return n; }
static inline uint32_t ldr_rot(uint32_t a) { return ror32(mem_r32(a & ~3u), (a & 3) * 8); }

static inline void set_nz(Cpu *s, uint32_t x) { s->n = x >> 31; s->z = x == 0; }
static inline uint32_t adc_f(Cpu *s, uint32_t a, uint32_t b, uint32_t cin) {
    uint64_t wide = (uint64_t)a + b + cin;
    uint32_t r = (uint32_t)wide;
    s->c = (uint32_t)(wide >> 32);
    s->v = (~(a ^ b) & (a ^ r)) >> 31;
    set_nz(s, r);
    return r;
}

/* Deslocamentos por registrador (amount = byte baixo); atualizam *carry. */
static inline uint32_t lsl_r(uint32_t x, uint32_t n, uint32_t *carry) {
    if (n == 0) return x;
    if (n < 32) { *carry = (x >> (32 - n)) & 1; return x << n; }
    *carry = n == 32 ? x & 1 : 0; return 0;
}
static inline uint32_t lsr_r(uint32_t x, uint32_t n, uint32_t *carry) {
    if (n == 0) return x;
    if (n < 32) { *carry = (x >> (n - 1)) & 1; return x >> n; }
    *carry = n == 32 ? x >> 31 : 0; return 0;
}
static inline uint32_t asr_r(uint32_t x, uint32_t n, uint32_t *carry) {
    if (n == 0) return x;
    if (n < 32) { *carry = (x >> (n - 1)) & 1; return (uint32_t)((int32_t)x >> n); }
    *carry = x >> 31; return (uint32_t)((int32_t)x >> 31);
}
static inline uint32_t ror_r(uint32_t x, uint32_t n, uint32_t *carry) {
    if (n == 0) return x;
    x = ror32(x, n); *carry = x >> 31; return x;
}

static inline uint32_t sat32(Cpu *s, int64_t x) {
    if (x > INT32_MAX) { s->q = 1; return 0x7FFFFFFFu; }
    if (x < INT32_MIN) { s->q = 1; return 0x80000000u; }
    return (uint32_t)x;
}
/* Soma que só marca Q em caso de estouro (SMLAxy / SMLAWy). */
static inline uint32_t add_q(Cpu *s, uint32_t a, uint32_t b) {
    uint32_t r = a + b;
    if ((~(a ^ b) & (a ^ r)) >> 31) s->q = 1;
    return r;
}
#endif
