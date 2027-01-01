/*
 * Versões nativas de partes do sistema do DS: BIOS (SWI), modos da CPU, troca
 * de contexto e a conversa com o ARM7. Identificadas pelo nome do símbolo.
 */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "host.h"
#include "save_compat.h"
#include "options.h"
#include "card.h"
#include "dialog.h"
#include "native_menu.h"
#include "settings.h"
#include "autorun.h"
#include "field_control.h"
#include "interaction_buffer.h"
#include "map_flow.h"
#include "hw3d.h"

unsigned long hle_frames;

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


/* O jogo usa estas três rotinas para o armazenamento. O formato dos dados
 * continua sendo o de Platinum; a persistência passa a ser feita pelo host. */
static void save_card_backup_type(Cpu *s) { ret(s, save_compat_card_backup_type()); }
static void save_card_load(Cpu *s) { ret(s, save_compat_card_load(s->r[0], s->r[1], s->r[2])); }
static void save_card_save(Cpu *s) { ret(s, save_compat_card_save(s->r[0], s->r[1], s->r[2])); }
/* O menu Salvar grava em etapas: Init dispara a escrita e Main espera o fim.
 * Aqui a escrita é imediata e Main só devolve o resultado. */
static uint32_t save_async_ok;
static void save_card_save_init(Cpu *s)
{
    save_async_ok = save_compat_card_save(s->r[0], s->r[1], s->r[2]);
    ret(s, 0);                                   /* lockID */
}
static void save_card_save_main(Cpu *s)
{
    if (s->r[2]) mem_w32(s->r[2], save_async_ok);
    ret(s, 1);
}

static unsigned busy;           /* trabalho (em desvios) desde o último VBlank */

/*
 * Relógio. No DS o ARM7 lê o chip de hora e avisa por um callback; aqui a hora
 * é a do computador. PLAT_TIME=segundos (Unix) fixa o relógio para testes.
 */
#define CALL_DONE 0xFFFF0004u
static uint32_t call_return;    /* para onde voltar depois do callback */

static const struct tm *now_local(void)
{
    const char *fixed = getenv("PLAT_TIME");
    time_t t = fixed ? (time_t)strtoll(fixed, 0, 10) : time(NULL);
    static struct tm zero = { .tm_mday = 1, .tm_year = 100 };
    const struct tm *tm = localtime(&t);
    return tm ? tm : &zero;
}

static void put_date(uint32_t at, const struct tm *t)      /* RTCDate */
{
    mem_w32(at, (uint32_t)t->tm_year % 100u);
    mem_w32(at + 4, (uint32_t)t->tm_mon + 1);
    mem_w32(at + 8, (uint32_t)t->tm_mday);
    mem_w32(at + 12, (uint32_t)t->tm_wday);
}

static void put_time(uint32_t at, const struct tm *t)      /* RTCTime */
{
    mem_w32(at, (uint32_t)t->tm_hour);
    mem_w32(at + 4, (uint32_t)t->tm_min);
    mem_w32(at + 8, (uint32_t)(t->tm_sec > 59 ? 59 : t->tm_sec));
}

/* chama callback(resultado, arg) e devolve RTC_RESULT_SUCCESS ao chamador */
static void rtc_answer(Cpu *s, uint32_t callback, uint32_t arg)
{
    if (!callback) { ret(s, 0); return; }
    call_return = s->r[14];
    s->r[0] = 0;
    s->r[1] = arg;
    s->r[14] = CALL_DONE;
    s->thumb = callback & 1;
    s->pc = callback & ~1u;
}

static void rtc_date_time(Cpu *s)   /* (date, time, callback, arg) */
{
    const struct tm *t = now_local();
    put_date(s->r[0], t);
    put_time(s->r[1], t);
    rtc_answer(s, s->r[2], s->r[3]);
}

static void rtc_date(Cpu *s) { put_date(s->r[0], now_local()); rtc_answer(s, s->r[1], s->r[2]); }
static void rtc_time(Cpu *s) { put_time(s->r[0], now_local()); rtc_answer(s, s->r[1], s->r[2]); }

/* CARDi_ReadRom(dma, origem, destino, tamanho, callback, arg, assíncrono) */
static void card_read_rom(Cpu *s)
{
    uint32_t src = s->r[1], dst = s->r[2], len = s->r[3];
    uint32_t callback = mem_r32(s->r[13]), arg = mem_r32(s->r[13] + 4);
    for (uint32_t i = 0; i < len; i++)
        mem_w8(dst + i, src + i < rom_size ? rom_data[src + i] : 0xFF);
    busy += 3000 + len / 2;          /* o cartucho é lento: o VBlank passa */
    ret(s, 0);
    if (callback) {                  /* chama callback(arg), que volta ao chamador */
        s->r[0] = arg;
        s->thumb = callback & 1;
        s->pc = callback & ~1u;
    }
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
/* No DS o VBlank interrompe o jogo mesmo no meio de um carregamento longo. Sem
 * isso, filas esvaziadas no VBlank enchem e descartam trabalho (ex.: a cópia das
 * imagens dos personagens para a VRAM). Sem relógio de ciclos, o sinal chega
 * depois de tantos desvios sem que o jogo pare para esperar por ele. */
#define VBLANK_EVERY 60000u
static int preempted;           /* o VBlank atual interrompeu código rodando */

/*
 * Entrada roteirizada, para testar sem janela:
 * PLAT_KEYS="9000:START,9600:A,9700:T128/82" (quadro:botão ou toque x/y na
 * tela de baixo). Cada entrada dura 8 quadros.
 */
static unsigned touch_x, touch_y, touching;
static int suppress_a_until_release;

static void keys_update(unsigned long frame)
{
    static const char *names[] = { "A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L" };
    static const char *p;
    static unsigned long at;
    static char button[16];
    uint16_t keys = 0x03FF;                      /* 0 = apertado */
    if (!p) { p = getenv("PLAT_KEYS"); if (!p) p = ""; }
    while (!button[0] || frame >= at + 8) {      /* o roteiro está em ordem */
        char *end;
        size_t n = 0;
        if (!*p) { button[0] = 0; break; }
        at = strtoul(p, &end, 10);
        if (*end == ':') end++;
        while (*end && *end != ',' && n < sizeof button - 1) button[n++] = *end++;
        button[n] = 0;
        p = *end == ',' ? end + 1 : end;
    }
    touching = host_input.touching;
    touch_x = host_input.x;
    touch_y = host_input.y;
    uint16_t pressed = host_input.keys & 0x0FFF;
    if (button[0] && frame >= at) {
        if (sscanf(button, "T%u/%u", &touch_x, &touch_y) == 2) touching = 1;
        for (int i = 0; i < 10; i++)
            if (!strcmp(button, names[i])) pressed |= (uint16_t)(1u << i);
        if (!strcmp(button, "X")) pressed |= 0x0400u;
        if (!strcmp(button, "Y")) pressed |= 0x0800u;
        if (!strcmp(button, "F1") && frame == at) plat_options_toggle();
    }
    /* A tela de opções e a ficha continuam bloqueando a entrada original. */
    pressed = plat_card_filter(plat_options_filter(pressed));
    {
        int field_active = plat_field_control_can_move(hle_frames);
        int menu_active = plat_native_menu_is_active() || plat_options_is_open();
        int dialog_active = plat_dialog_is_open();
        int card_active = plat_card_is_active();
        const char *buffer_override = getenv("PLAT_INTERACT_BUFFER");
        int interaction_buffer_enabled =
            !buffer_override || strcmp(buffer_override, "0") != 0;
        int map_transitioning = plat_map_flow_is_transitioning();
        int gameplay_field_active = field_active && !map_transitioning;

        /*
         * Não deixe uma tecla A mantida durante o descarregamento do mapa
         * virar uma interação involuntária assim que o próximo mapa assumir.
         * O bloqueio termina somente depois da soltura física do botão.
         */
        if (map_transitioning && (pressed & 1u)) {
            suppress_a_until_release = 1;
        } else if (!map_transitioning && suppress_a_until_release) {
            if (pressed & 1u) pressed &= (uint16_t)~1u;
            else suppress_a_until_release = 0;
        }

        pressed = plat_autorun_apply(
            pressed, plat_setting(PLAT_SET_AUTO_RUN), gameplay_field_active,
            menu_active, dialog_active, card_active);
        pressed = plat_interaction_buffer_apply(
            pressed, interaction_buffer_enabled, gameplay_field_active &&
            !menu_active && !dialog_active && !card_active, hle_frames);
    }
    if (plat_options_is_open()) touching = 0;
    keys &= (uint16_t)~(pressed & 0x03FF);
    /* X e Y passam pelo ARM7, numa palavra da memória compartilhada */
    mem_w16(0x027FFFA8u, (uint16_t)(0x2C00 & ~(pressed & 0x0C00)));
    mem_w16(0x04000130u, keys);
}

/* TPData = x, y, touch, validity. Já devolvemos coordenadas de tela... */
static void tp_wait_result(Cpu *s)
{
    uint16_t v[4] = { touching ? touch_x : 0, touching ? touch_y : 0, touching, 0 };
    for (int i = 0; i < 4; i++) mem_w16(s->r[0] + 2 * i, v[i]);
    ret(s, 0);
}

/* ...por isso a calibração só copia a leitura. */
static void tp_calibrated_point(Cpu *s)
{
    for (int i = 0; i < 4; i++) mem_w16(s->r[0] + 2 * i, mem_r16(s->r[1] + 2 * i));
    ret(s, 0);
}

static void enter_vblank(Cpu *s, uint32_t handler)
{
    mem_w32(IRQ_TABLE + 0x3FF8u, mem_r32(IRQ_TABLE + 0x3FF8u) | 1);
    set_mode(s, 0xD2);
    s->r[14] = IRQ_RETURN;
    s->thumb = handler & 1;
    s->pc = handler & ~1u;
}

/* VBlank no meio do código, se as interrupções estiverem ligadas. */
static int preempt(Cpu *s)
{
    uint32_t handler = mem_r32(IRQ_TABLE), mode = s->ctrl & 0x1F;
    if ((s->ctrl & 0x80) || (mode != 0x1F && mode != 0x10) || !handler ||
        !(mem_r32(0x04000208u) & 1) || !(mem_r32(0x04000210u) & 1))
        return 0;
    interrupted = *s;
    preempted = 1;
    busy = 0;
    hle_frames++;
    enter_vblank(s, handler);
    return 1;
}

static void os_halt(Cpu *s)
{
    uint32_t handler = mem_r32(IRQ_TABLE);          /* bit 0: VBlank */
    interrupted = *s;
    preempted = 0;
    busy = 0;
    hle_frames++;
    if (!(mem_r32(0x04000208u) & 1) || !(mem_r32(0x04000210u) & 1) || !handler) {
        video_frame(hle_frames);                    /* a janela não pode travar */
        keys_update(hle_frames);
        ret(s, 0);                                  /* VBlank desligado */
        return;
    }
    enter_vblank(s, handler);
}

static void irq_return(Cpu *s)
{
    video_frame(hle_frames);
    keys_update(hle_frames);
    set_mode(s, interrupted.ctrl);
    memcpy(s->r, interrupted.r, sizeof s->r);
    s->n = interrupted.n; s->z = interrupted.z; s->c = interrupted.c; s->v = interrupted.v;
    if (preempted) {                /* volta exatamente para onde estava */
        s->pc = interrupted.pc;
        s->thumb = interrupted.thumb;
        return;                     /* as threads acordam no próximo OS_Halt */
    }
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

/* MI_SendGXCommandAsync(dma, origem, bytes, callback, arg): entrega a lista ao FIFO GX.
 * O hardware virtual processa cada palavra na mesma ordem do DS. */
static void send_gx_command(Cpu *s)
{
    uint32_t src = s->r[1], len = s->r[2], callback = s->r[3], arg = mem_r32(s->r[13]);
    for (uint32_t i = 0; i + 4 <= len; i += 4) g3d_hw_fifo_write(mem_r32(src + i));
    ret(s, 0);
    if (callback) {
        s->r[0] = arg;
        s->thumb = callback & 1;
        s->pc = callback & ~1u;
    }
}


/*
 * Som: o jogo manda listas de comandos ao ARM7 (canal 7 da FIFO) e espera o
 * contador de listas concluídas avançar. Sem áudio, cada lista conta na hora.
 */
static uint32_t sound_lists_done;

static void pxi_send(Cpu *s)
{
    if (s->r[0] == 7 && s->r[1] >= 0x02000000u) sound_lists_done++;
    ret(s, 0);
}

static void snd_finished_tag(Cpu *s) { ret(s, sound_lists_done); }

static struct { const char *name; void (*fn)(Cpu *); uint32_t addr; } hooks[] = {
    { "OS_SaveContext", os_save_context, 0 },
    { "OS_LoadContext", os_load_context, 0 },
    { "PXI_InitFifo", return_zero, 0 },
    { "PXI_IsCallbackReady", return_one, 0 },
    { "PXI_SendWordByFifo", pxi_send, 0 },
    { "SNDi_GetFinishedCommandTag", snd_finished_tag, 0 },
    { "CARDi_ReadRom", card_read_rom, 0 },
    { "TP_RequestSamplingAsync", return_zero, 0 },
    { "TP_WaitBusy", return_zero, 0 },
    { "TP_CheckError", return_zero, 0 },
    { "TP_WaitRawResult", tp_wait_result, 0 },
    { "TP_GetCalibratedPoint", tp_calibrated_point, 0 },
    { "SaveData_CardBackupType", save_card_backup_type, 0 },
    { "SaveData_CardLoad", save_card_load, 0 },
    { "SaveData_CardSave", save_card_save, 0 },
    { "SaveData_CardSave_Init", save_card_save_init, 0 },
    { "SaveData_CardSave_Main", save_card_save_main, 0 },
    { "CARDi_Request", return_one, 0 },       /* fallback de baixo nível; Platinum usa os adaptadores acima */
    { "OS_Halt", os_halt, 0 },
    { "RTC_GetDateTimeAsync", rtc_date_time, 0 },
    { "RTC_GetDateAsync", rtc_date, 0 },
    { "RTC_GetTimeAsync", rtc_time, 0 },
    { "MI_SendGXCommandAsync", send_gx_command, 0 },
    { "PM_GetBackLight", return_zero, 0 },
    { "PM_SetBackLight", return_zero, 0 },
    { "DWC_Init", return_zero, 0 },             /* Wi-Fi fora do escopo */
    { "PMi_ReadRegister", return_zero, 0 },    /* chip de energia (ARM7) */
    { "PMi_WriteRegister", return_zero, 0 },
};

void hle_init(void)
{
    suppress_a_until_release = 0;
    plat_interaction_buffer_reset();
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
    if (s->pc == CALL_DONE) {
        s->r[0] = 0;
        s->thumb = call_return & 1;
        s->pc = call_return & ~1u;
        return 1;
    }
    if (++busy >= VBLANK_EVERY && preempt(s)) return 1;
    if (s->pc == start_overlay) overlay_started(s->r[0]);
    for (size_t i = 0; i < sizeof hooks / sizeof hooks[0]; i++)
        if (hooks[i].addr == s->pc) { hooks[i].fn(s); return 1; }
    return 0;
}
