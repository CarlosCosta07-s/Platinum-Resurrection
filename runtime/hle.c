/*
 * Versões nativas de partes do sistema do DS: BIOS (SWI), modos da CPU, troca
 * de contexto e a conversa com o ARM7. Identificadas pelo nome do símbolo.
 */
#include <stdlib.h>
#include <string.h>
#include "host.h"

unsigned long hle_frames;
static uint8_t *hle_rom;
static uint32_t hle_rom_size;

static unsigned bank_of(uint32_t mode)
{
    switch (mode & 31) {
    case 0x11: return 1; case 0x12: return 2; case 0x13: return 3;
    case 0x17: return 4; case 0x1B: return 5; default: return 0;
    }
}

static void set_mode(Cpu *s, uint32_t ctrl)
{
    unsigned from = bank_of(s->ctrl), to = bank_of(ctrl);
    if (from != to) {
        s->bank[from][0] = s->r[13]; s->bank[from][1] = s->r[14];
        s->r[13] = s->bank[to][0]; s->r[14] = s->bank[to][1];
    }
    s->ctrl = ctrl & 0xFF;
}

uint32_t rt_mrs(Cpu *s, int spsr)
{
    if (spsr) return s->bank[bank_of(s->ctrl)][2];
    return (s->n << 31) | (s->z << 30) | (s->c << 29) | (s->v << 28) | (s->q << 27) | s->ctrl;
}

void rt_msr(Cpu *s, int spsr, uint32_t fields, uint32_t value)
{
    if (spsr) { s->bank[bank_of(s->ctrl)][2] = value; return; }
    if (fields & 8) {
        s->n = value >> 31; s->z = value >> 30 & 1; s->c = value >> 29 & 1;
        s->v = value >> 28 & 1; s->q = value >> 27 & 1;
    }
    if (fields & 1) set_mode(s, value);
}

void rt_swi(Cpu *s, uint32_t n)
{
    uint32_t *r = s->r;
    switch (n) {
    case 0x03: r[0] = 0; return;                                  /* WaitByLoop */
    case 0x04: case 0x05: case 0x06: hle_frames++; return;        /* esperas */
    case 0x09: {                                                  /* Div */
        int32_t a = (int32_t)r[0], b = (int32_t)r[1];
        int32_t q = !b ? (a < 0 ? -1 : 1) : (a == INT32_MIN && b == -1) ? a : a / b;
        int32_t m = !b ? a : (a == INT32_MIN && b == -1) ? 0 : a % b;
        r[0] = (uint32_t)q; r[1] = (uint32_t)m; r[3] = (uint32_t)(q < 0 ? -(uint32_t)q : (uint32_t)q);
        return;
    }
    case 0x0B: case 0x0C: {                                       /* CpuSet / CpuFastSet */
        uint32_t src = r[0], dst = r[1], ctl = r[2], count = ctl & 0x1FFFFF;
        uint32_t word = n == 0x0C || (ctl >> 26 & 1), fill = ctl >> 24 & 1;
        for (uint32_t i = 0; i < count; i++) {
            if (word) mem_w32(dst + 4 * i, mem_r32(fill ? src : src + 4 * i));
            else mem_w16(dst + 2 * i, mem_r16(fill ? src : src + 2 * i));
        }
        return;
    }
    case 0x0D: {                                                  /* Sqrt */
        uint32_t v = r[0], root = 0, bit = 1u << 30;
        while (bit > v) bit >>= 2;
        for (; bit; bit >>= 2) {
            if (v >= root + bit) { v -= root + bit; root = (root >> 1) + bit; }
            else root >>= 1;
        }
        r[0] = root;
        return;
    }
    case 0x0F: r[0] = 0; return;                                  /* IsDebugger */
    default:
        fprintf(stderr, "[swi] BIOS %#x ainda não implementada\n", n);
        s->halted = RT_HALT_STOP;
    }
}

/* ---------------------------------------------------------------- ganchos */

static void ret(Cpu *s, uint32_t value)
{
    s->r[0] = value;
    s->thumb = s->r[14] & 1;
    s->pc = s->r[14] & ~1u;
}

/* OSContext: cpsr, r0..r12, sp, lr, pc+4, sp_svc */
static void os_save_context(Cpu *s)
{
    uint32_t ctx = s->r[0];
    mem_w32(ctx, (rt_mrs(s, 0) & ~0x20u) | ((s->r[14] & 1) << 5));
    mem_w32(ctx + 4, 1);                        /* r0 ao retomar */
    for (int i = 1; i < 13; i++) mem_w32(ctx + 4 + 4 * i, s->r[i]);
    mem_w32(ctx + 56, s->r[13]);
    mem_w32(ctx + 60, s->r[14]);
    mem_w32(ctx + 64, (s->r[14] & ~1u) + 4);
    ret(s, 0);
}

static void os_load_context(Cpu *s)
{
    uint32_t ctx = s->r[0], cpsr = mem_r32(ctx);
    rt_msr(s, 0, 9, cpsr & ~0x20u);
    for (int i = 0; i < 13; i++) s->r[i] = mem_r32(ctx + 4 + 4 * i);
    s->r[13] = mem_r32(ctx + 56);
    s->r[14] = mem_r32(ctx + 60);
    s->thumb = cpsr >> 5 & 1;
    s->pc = mem_r32(ctx + 64) - 4;
}

/* O ARM7 não é executado: seu lado do aperto de mãos é dado como feito. */
static void return_zero(Cpu *s) { ret(s, 0); }
static void return_one(Cpu *s) { ret(s, 1); }

/* CARDi_ReadRom(dma, origem, destino, tamanho, callback, arg, assíncrono) */
static void card_read_rom(Cpu *s)
{
    uint32_t src = s->r[1], dst = s->r[2], len = s->r[3];
    uint32_t callback = mem_r32(s->r[13]), arg = mem_r32(s->r[13] + 4);
    for (uint32_t i = 0; i < len; i++)
        mem_w8(dst + i, src + i < hle_rom_size ? hle_rom[src + i] : 0xFF);
    ret(s, 0);
    if (callback) {                  /* chama callback(arg), que volta ao chamador */
        s->r[0] = arg;
        s->thumb = callback & 1;
        s->pc = callback & ~1u;
    }
}

int hle_load_rom(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 0; }
    hle_rom = malloc(0x10000000);
    if (hle_rom) hle_rom_size = (uint32_t)fread(hle_rom, 1, 0x10000000, f);
    fclose(f);
    return hle_rom_size > 0;
}

/*
 * Interrupções. O jogo "dorme" em OS_Halt; aí avançamos um quadro, chamamos o
 * tratador de VBlank registrado pelo jogo e acordamos quem esperava por ele.
 * Faz o papel de OS_IrqHandler e OS_IrqHandler_ThreadSwitch.
 */
#define IRQ_TABLE  0x027E0000u
#define IRQ_QUEUE  0x027E0060u
#define IRQ_RETURN 0xFFFF0000u
static Cpu interrupted;
static uint32_t wake_thread;

static void os_halt(Cpu *s)
{
    uint32_t handler = mem_r32(IRQ_TABLE);          /* bit 0: VBlank */
    interrupted = *s;
    hle_frames++;
    if (!(mem_r32(0x04000208u) & 1) || !(mem_r32(0x04000210u) & 1) || !handler) {
        ret(s, 0);                                  /* VBlank desligado */
        return;
    }
    mem_w32(IRQ_TABLE + 0x3FF8u, mem_r32(IRQ_TABLE + 0x3FF8u) | 1);
    set_mode(s, 0xD2);
    s->r[14] = IRQ_RETURN;
    s->thumb = handler & 1;
    s->pc = handler & ~1u;
}

static void irq_return(Cpu *s)
{
    set_mode(s, interrupted.ctrl);
    memcpy(s->r, interrupted.r, sizeof s->r);
    s->n = interrupted.n; s->z = interrupted.z; s->c = interrupted.c; s->v = interrupted.v;
    ret(s, 0);                                      /* sai de OS_Halt */
    if (mem_r32(IRQ_QUEUE)) {                       /* há threads esperando */
        s->r[0] = IRQ_QUEUE;
        s->thumb = wake_thread & 1;
        s->pc = wake_thread & ~1u;
    }
}

/* Só observa: ativa o overlay e deixa a função original do jogo rodar. */
static uint32_t start_overlay;

static void overlay_started(uint32_t info)
{
    char name[8];
    uint32_t id = mem_r32(info);
    snprintf(name, sizeof name, "ov%03u", (unsigned)(id % 1000));
    rt_load_overlay(name);
    printf("overlay %u carregado no quadro %lu\n", (unsigned)id, hle_frames);
}

/* Toque: por enquanto a caneta nunca encosta. TPData = x, y, touch, validity. */
static void tp_wait_result(Cpu *s)
{
    for (int i = 0; i < 4; i++) mem_w16(s->r[0] + 2 * i, 0);
    ret(s, 0);
}

/* MI_SendGXCommandAsync(dma, origem, bytes, callback, arg): envia tudo já.
 * O motor 3D ainda não existe, então os comandos são descartados pela porta. */
static void send_gx_command(Cpu *s)
{
    uint32_t src = s->r[1], len = s->r[2], callback = s->r[3], arg = mem_r32(s->r[13]);
    for (uint32_t i = 0; i + 4 <= len; i += 4) mem_w32(0x04000400u, mem_r32(src + i));
    ret(s, 0);
    if (callback) {
        s->r[0] = arg;
        s->thumb = callback & 1;
        s->pc = callback & ~1u;
    }
}

static struct { const char *name; void (*fn)(Cpu *); uint32_t addr; } hooks[] = {
    { "OS_SaveContext", os_save_context, 0 },
    { "OS_LoadContext", os_load_context, 0 },
    { "PXI_InitFifo", return_zero, 0 },
    { "PXI_IsCallbackReady", return_one, 0 },
    { "PXI_SendWordByFifo", return_zero, 0 },
    { "CARDi_ReadRom", card_read_rom, 0 },
    { "TP_RequestSamplingAsync", return_zero, 0 },
    { "TP_WaitRawResult", tp_wait_result, 0 },
    { "CARDi_Request", return_one, 0 },       /* chip de save (ARM7): ainda vazio */
    { "OS_Halt", os_halt, 0 },
    { "SND_WaitForCommandProc", return_zero, 0 },   /* som (ARM7): ainda mudo */
    { "SND_IsFinishedCommandTag", return_one, 0 },
    { "MI_SendGXCommandAsync", send_gx_command, 0 },
    { "PM_GetBackLight", return_zero, 0 },
    { "PM_SetBackLight", return_zero, 0 },
    { "DWC_Init", return_zero, 0 },             /* Wi-Fi fora do escopo */
    { "PMi_ReadRegister", return_zero, 0 },    /* chip de energia (ARM7) */
    { "PMi_WriteRegister", return_zero, 0 },
};

void hle_init(void)
{
    wake_thread = sym_addr("OS_WakeupThread");
    start_overlay = sym_addr("FS_StartOverlay");
    for (size_t i = 0; i < sizeof hooks / sizeof hooks[0]; i++) {
        hooks[i].addr = sym_addr(hooks[i].name);
        if (!hooks[i].addr) fprintf(stderr, "[hle] símbolo ausente: %s\n", hooks[i].name);
    }
}

int hle_dispatch(Cpu *s)
{
    if (s->pc == IRQ_RETURN) { irq_return(s); return 1; }
    if (s->pc == start_overlay) overlay_started(s->r[0]);
    for (size_t i = 0; i < sizeof hooks / sizeof hooks[0]; i++)
        if (hooks[i].addr == s->pc) { hooks[i].fn(s); return 1; }
    return 0;
}
