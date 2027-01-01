/*
 * Driver de som de Platinum: executa os comandos que a biblioteca SND do jogo
 * manda ao ARM7, mistura os 16 canais e publica o estado que o jogo consulta.
 *
 * Adaptado de sdk/arm7/snd_driver.c do eidos (GPLv3, ver
 * third_party/eidos/ORIGEM.md). O sequenciador e o hardware de canais são os
 * do eidos, sem mudança de comportamento; aqui os ponteiros são endereços da
 * memória do DS. Falta: alarmes (só usados por áudio em streaming).
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#include "sound.h"
#include "settings.h"
#include "audio.h"
#include "snd_hw.h"
#include "snd_seq.h"

enum {
    CMD_START_SEQ, CMD_STOP_SEQ, CMD_PREPARE_SEQ, CMD_START_PREPARED_SEQ,
    CMD_PAUSE_SEQ, CMD_SKIP_SEQ, CMD_PLAYER_PARAM, CMD_TRACK_PARAM,
    CMD_MUTE_TRACK, CMD_ALLOCATABLE_CHANNEL, CMD_PLAYER_LOCAL_VAR,
    CMD_PLAYER_GLOBAL_VAR, CMD_START_TIMER, CMD_STOP_TIMER,
    CMD_SETUP_CHANNEL_PCM, CMD_SETUP_CHANNEL_PSG, CMD_SETUP_CHANNEL_NOISE,
    CMD_SETUP_CAPTURE, CMD_SETUP_ALARM, CMD_CHANNEL_TIMER,
    CMD_CHANNEL_VOLUME, CMD_CHANNEL_PAN, CMD_SURROUND_DECAY,
    CMD_MASTER_VOLUME, CMD_MASTER_PAN, CMD_OUTPUT_SELECTOR, CMD_LOCK_CHANNEL,
    CMD_UNLOCK_CHANNEL, CMD_STOP_UNLOCKED_CHANNEL, CMD_SHARED_WORK,
    CMD_INVALIDATE_SEQ, CMD_INVALIDATE_BANK, CMD_INVALIDATE_WAVE,
    CMD_READ_DRIVER_INFO
};

#define PLAYERS   BW_SNDSEQ_PLAYERS
#define BUS_HZ    33513982u
#define FRAME_UNITS ((uint64_t)BW_SNDSEQ_FRAME_CYCLES * BW_AUDIO_RATE)
#define VBLANK_CYCLES 560190u
#define SHARED_SIZE 640u

uint8_t *mem_main(uint32_t address, size_t *avail);   /* runtime/memory.c */

static struct {
    SDL_mutex *mutex;
    SDL_AudioDeviceID device;
    uint64_t seq_units, video_units;
    uint32_t shared;                      /* SNDSharedWork, endereço do DS */
    FILE *dump;
    uint32_t dumped;
    int trace;
} snd;

static void lock(void)   { if (snd.mutex) SDL_LockMutex(snd.mutex); }
static void unlock(void) { if (snd.mutex) SDL_UnlockMutex(snd.mutex); }

static uint8_t *guest(uint32_t address, size_t need, size_t *avail)
{
    size_t n = 0;
    uint8_t *p = mem_main(address, &n);

    if (avail) *avail = p ? n : 0;
    return p && n >= need ? p : NULL;
}

/* Onda carregada sozinha (SNDWaveData): cabeçalho SWAV seguido das amostras. */
int plat_snd_loose_wave(uint32_t address, BwSwav *out)
{
    size_t avail, total;
    const uint8_t *d = guest(address, 12, &avail);

    memset(out, 0, sizeof *out);
    if (!d) return -1;
    out->wave_type            = d[0];
    out->loop_flag            = d[1];
    out->sample_rate          = bw_rd16(d + 2);
    out->timer_val            = bw_rd16(d + 4);
    out->loop_offset_words    = bw_rd16(d + 6);
    out->nonloop_length_words = bw_rd32(d + 8);
    total = ((size_t)out->loop_offset_words + out->nonloop_length_words) * 4;
    if (total > avail - 12) return -1;
    out->sample_data = d + 12;
    out->sample_bytes = total;
    return 0;
}

static int file_blob(uint32_t address, const char *magic, BwBlob *out)
{
    size_t avail;
    const uint8_t *h = guest(address, 0x3C, &avail);
    uint32_t size;

    out->data = NULL;
    out->size = 0;
    if (!h || memcmp(h, magic, 4) != 0) return -1;
    size = bw_rd32(h + 8);
    if (size < 0x3C) return -1;
    out->data = h;
    out->size = size > avail ? avail : size;
    return 0;
}

/* seqBase costuma apontar 0x1C bytes para dentro do SSEQ carregado. */
static int seq_blob(uint32_t address, BwBlob *out)
{
    size_t avail;
    const uint8_t *h = guest(address, 1, &avail);

    out->data = NULL;
    out->size = 0;
    if (!h) return -1;
    if (avail > 256u * 1024u) avail = 256u * 1024u;
    if (guest(address - 0x1C, 0x1C, NULL) && memcmp(h - 0x1C, "SSEQ", 4) == 0 &&
        bw_rd32(h - 4) == 0x1C && bw_rd32(h - 0x1C + 8) > 0x1C) {
        uint32_t size = bw_rd32(h - 0x1C + 8) - 0x1C;
        if (size < avail) avail = size;
    }
    out->data = h;
    out->size = avail;
    return 0;
}

static int bank_of(uint32_t address, BwSndSeqBank *bank)
{
    memset(bank, 0, sizeof *bank);
    if (!address) return 0;
    if (file_blob(address, "SBNK", &bank->sbnk) != 0) return -1;
    for (int i = 0; i < 4; i++) {
        uint32_t arc = bw_rd32(bank->sbnk.data + 0x18 + 8 * i);
        if (arc) (void)file_blob(arc, "SWAR", &bank->arc[i]);
    }
    return 0;
}

static int player_no(uint32_t v) { return v < PLAYERS ? (int)v : -1; }

static void prepare(const uint32_t *arg, int start)
{
    int n = player_no(arg[0]);
    BwSndSeqBank bank;
    BwBlob seq;

    if (n < 0) return;
    if (seq_blob(arg[1], &seq) != 0 || arg[2] >= seq.size || bank_of(arg[3], &bank) != 0) {
        fprintf(stderr, "[som] sequência ou banco inválido (%08X, %08X)\n", arg[1], arg[3]);
        bw_sndseq_stop(n);
        return;
    }
    if (snd.trace) fprintf(stderr, "[som] sequência no player %d (%08X+%X)\n", n, arg[1], arg[2]);
    bw_sndseq_prepare(n, seq, arg[2], &bank);
    if (start) bw_sndseq_start(n);
}

static void invalidate(int kind, uint32_t begin, uint32_t end)
{
    size_t avail;
    const uint8_t *h = guest(begin, 1, &avail);
    uintptr_t lo, hi;

    if (!h || end <= begin) return;
    lo = (uintptr_t)h;
    hi = lo + (end - begin < avail ? end - begin : avail);
    bw_sndseq_invalidate(kind, lo, hi);
    if (kind != 2) return;
    for (int ch = 0; ch < BW_SNDHW_CHANNELS; ch++) {  /* canais diretos */
        size_t n;
        const uint8_t *src = bw_sndhw_source(ch, &n);
        if (src && (uintptr_t)src < hi && lo < (uintptr_t)src + n &&
            (bw_sndseq_locked() >> ch & 1))
            bw_sndhw_stop(ch);
    }
}

static void execute(uint32_t id, const uint32_t *a)
{
    size_t avail;

    switch (id) {
    case CMD_START_SEQ:          prepare(a, 1); break;
    case CMD_PREPARE_SEQ:        prepare(a, 0); break;
    case CMD_START_PREPARED_SEQ: bw_sndseq_start(player_no(a[0])); break;
    case CMD_STOP_SEQ:           bw_sndseq_stop(player_no(a[0])); break;
    case CMD_PAUSE_SEQ:          bw_sndseq_pause(player_no(a[0]), a[1] != 0); break;
    case CMD_SKIP_SEQ:           bw_sndseq_skip(player_no(a[0]), a[1]); break;
    case CMD_PLAYER_PARAM:
        bw_sndseq_player_param(player_no(a[0]), a[1], a[2], a[3]);
        break;
    case CMD_TRACK_PARAM:
        bw_sndseq_track_param(player_no(a[0] & 0xFFFFFFu), a[1], a[2], a[3], a[0] >> 24);
        break;
    case CMD_MUTE_TRACK:         bw_sndseq_mute(player_no(a[0]), a[1], (int)a[2]); break;
    case CMD_ALLOCATABLE_CHANNEL:
        bw_sndseq_allocatable(player_no(a[0]), a[1], a[2]);
        break;
    case CMD_PLAYER_LOCAL_VAR:
        if (a[1] < 16) bw_sndseq_set_var(player_no(a[0]), (int)a[1], (int16_t)a[2]);
        break;
    case CMD_PLAYER_GLOBAL_VAR:
        if (a[0] < 16) bw_sndseq_set_var(0, 16 + (int)a[0], (int16_t)a[1]);
        break;
    case CMD_START_TIMER:
    case CMD_STOP_TIMER:
        for (int i = 0; i < BW_SNDHW_CHANNELS; i++)
            if (a[0] >> i & 1) {
                if (id == CMD_START_TIMER) bw_sndhw_start(i); else bw_sndhw_stop(i);
            }
        for (int i = 0; i < BW_SNDHW_CAPTURES; i++)
            if (a[1] >> i & 1) {
                if (id == CMD_START_TIMER) bw_sndhw_capture_start(i);
                else bw_sndhw_capture_stop(i);
            }
        break;
    case CMD_SETUP_CHANNEL_PCM: {
        int ch = (int)(a[0] & 0xFFFFu);
        const uint8_t *data = guest(a[1], 1, &avail);
        if (snd.trace) fprintf(stderr, "[som] canal direto %d (%08X)%s\n", ch, a[1],
                               data ? "" : " inválido");
        if (ch < BW_SNDHW_CHANNELS)
            bw_sndhw_setup_pcm(ch, (int)(a[3] >> 24 & 3), data, avail,
                               (int)(a[3] >> 26 & 3), a[3] & 0xFFFFu, a[2] & 0x3FFFFFu,
                               (int)(a[2] >> 24 & 0x7F), (int)(a[2] >> 22 & 3),
                               a[0] >> 16, (int)(a[3] >> 16 & 0x7F));
        break;
    }
    case CMD_SETUP_CHANNEL_PSG:
        bw_sndhw_setup_psg((int)a[0], (int)a[3], (int)(a[1] & 0x7F), (int)(a[1] >> 8 & 3),
                           a[2] >> 8 & 0xFFFFu, (int)(a[2] & 0x7F));
        break;
    case CMD_SETUP_CHANNEL_NOISE:
        bw_sndhw_setup_noise((int)a[0], (int)(a[1] & 0x7F), (int)(a[1] >> 8 & 3),
                             a[2] >> 8 & 0xFFFFu, (int)(a[2] & 0x7F));
        break;
    case CMD_SETUP_CAPTURE: {
        uint8_t *dst = guest(a[1], 1, &avail);
        bw_sndhw_setup_capture((int)(a[0] >> 31), (int)(a[0] >> 30 & 1), dst, avail, a[2],
                               (int)(a[0] >> 29 & 1), (int)(a[0] >> 28 & 1),
                               (int)(a[0] >> 27 & 1));
        break;
    }
    case CMD_SETUP_ALARM: {
        static int warned;
        if (!warned++) fprintf(stderr, "[som] alarme de áudio ainda sem suporte\n");
        break;
    }
    case CMD_CHANNEL_TIMER:
        for (int i = 0; i < BW_SNDHW_CHANNELS; i++)
            if (a[0] >> i & 1) bw_sndhw_set_timer(i, a[1] & 0xFFFFu);
        break;
    case CMD_CHANNEL_VOLUME:
        for (int i = 0; i < BW_SNDHW_CHANNELS; i++)
            if (a[0] >> i & 1) bw_sndhw_set_volume(i, (int)(a[1] & 0x7F), (int)(a[2] & 3));
        break;
    case CMD_CHANNEL_PAN:
        for (int i = 0; i < BW_SNDHW_CHANNELS; i++)
            if (a[0] >> i & 1) bw_sndhw_set_pan(i, (int)(a[1] & 0x7F));
        break;
    case CMD_SURROUND_DECAY:   bw_sndhw_set_surround_decay((int)(a[0] & 0x7F)); break;
    case CMD_MASTER_VOLUME:    bw_sndhw_set_master_volume(a[0] > 127 ? 127 : (int)a[0]); break;
    case CMD_MASTER_PAN:       bw_sndhw_set_master_pan((int32_t)a[0]); break;
    case CMD_OUTPUT_SELECTOR:
        bw_sndhw_set_output((int)a[0], (int)a[1], a[2] != 0, a[3] != 0);
        break;
    case CMD_LOCK_CHANNEL:     bw_sndseq_lock(a[0] & 0xFFFFu); break;
    case CMD_UNLOCK_CHANNEL:   bw_sndseq_unlock(a[0] & 0xFFFFu); break;
    case CMD_STOP_UNLOCKED_CHANNEL: bw_sndseq_stop_unlocked(a[0] & 0xFFFFu); break;
    case CMD_SHARED_WORK:
        snd.shared = guest(a[0], SHARED_SIZE, NULL) ? a[0] : 0;
        break;
    case CMD_INVALIDATE_SEQ:
    case CMD_INVALIDATE_BANK:
    case CMD_INVALIDATE_WAVE:
        invalidate((int)(id - CMD_INVALIDATE_SEQ), a[0], a[1]);
        break;
    default: break;
    }
}

/* O que o ARM9 consulta: players e canais ocupados, ticks e variáveis. */
static void publish(void)
{
    uint32_t channels = 0, captures = 0;
    int16_t vars[PLAYERS][16], globals[16];

    if (!snd.shared) return;
    for (int i = 0; i < BW_SNDHW_CHANNELS; i++)
        if (bw_sndhw_busy(i)) channels |= 1u << i;
    for (int i = 0; i < BW_SNDHW_CAPTURES; i++)
        if (bw_sndhw_capture_busy(i)) captures |= 1u << i;
    bw_sndseq_vars(vars, globals);
    mem_w32(snd.shared + 4, bw_sndseq_status());
    mem_w16(snd.shared + 8, (uint16_t)channels);
    mem_w16(snd.shared + 10, (uint16_t)captures);
    for (int i = 0; i < PLAYERS; i++) {
        uint32_t base = snd.shared + 32 + (uint32_t)i * 36;
        for (int v = 0; v < 16; v++)
            mem_w16(base + 2u * (uint32_t)v, (uint16_t)vars[i][v]);
        mem_w32(base + 32, (uint32_t)bw_sndseq_player_tick(i));
    }
    for (int v = 0; v < 16; v++)
        mem_w16(snd.shared + 608 + 2u * (uint32_t)v, (uint16_t)globals[v]);
}

void plat_sound_list(uint32_t command, uint32_t lists)
{
    lock();
    /* struct SNDCommand no DS: next, id, arg[4] */
    for (unsigned n = 0; command && n < 4096; n++) {
        uint32_t arg[4];
        for (int k = 0; k < 4; k++) arg[k] = mem_r32(command + 8 + 4u * (uint32_t)k);
        execute(mem_r32(command + 4), arg);
        command = mem_r32(command);
    }
    publish();
    if (snd.shared) mem_w32(snd.shared, lists);
    unlock();
}

/* Avança o sequenciador a cada 64 * 2728 ciclos do barramento e mistura. */
static void render(int16_t *out, uint32_t frames)
{
    uint32_t done = 0;

    while (done < frames) {
        uint64_t need;
        uint32_t n = frames - done;

        if (snd.seq_units >= FRAME_UNITS) {
            snd.seq_units -= FRAME_UNITS;
            bw_sndseq_frame();
        }
        need = (FRAME_UNITS - snd.seq_units + BUS_HZ - 1) / BUS_HZ;
        if (n > need) n = (uint32_t)need;
        bw_sndhw_mix(out ? out + (size_t)done * 2 : NULL, n);
        snd.seq_units += (uint64_t)n * BUS_HZ;
        done += n;
    }
}

static void callback(void *user, Uint8 *stream, int bytes)
{
    (void)user;
    lock();
    render((int16_t *)stream, (uint32_t)bytes / 4);
    unlock();
    int volume = plat_setting(PLAT_SET_VOLUME);   /* volume do port */
    for (int i = 0; volume < 10 && i < bytes / 2; i++)
        ((int16_t *)stream)[i] = (int16_t)(((int16_t *)stream)[i] * volume / 10);
}

static void wav_header(FILE *f, uint32_t frames)
{
    uint32_t data = frames * 4, riff = data + 36, fmt = 16, rate = BW_AUDIO_RATE,
             byte_rate = rate * 4;
    uint16_t pcm = 1, ch = 2, align = 4, bits = 16;

    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    fwrite(&fmt, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f);
    fwrite(&rate, 4, 1, f); fwrite(&byte_rate, 4, 1, f); fwrite(&align, 2, 1, f);
    fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
}

void plat_sound_init(int headless)
{
    const char *dump = getenv("PLAT_AUDIO_DUMP");

    bw_sndhw_reset();
    bw_sndseq_reset();
    snd.seq_units = FRAME_UNITS;
    snd.trace = getenv("PLAT_AUDIO_TRACE") != NULL;
    snd.mutex = SDL_CreateMutex();
    if (headless) {
        if (dump && (snd.dump = fopen(dump, "wb")) != NULL) wav_header(snd.dump, 0);
    } else if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
        SDL_AudioSpec want = { 0 }, have;
        want.freq = BW_AUDIO_RATE;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 1024;
        want.callback = callback;
        snd.device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (snd.device) SDL_PauseAudioDevice(snd.device, 0);
    }
    if (!headless && !snd.device)
        fprintf(stderr, "[som] sem dispositivo de áudio: %s\n", SDL_GetError());
}

void plat_sound_frame(void)
{
    int16_t out[1200];
    uint32_t n;

    lock();
    if (!snd.device) {      /* sem saída: o tempo do som segue os quadros */
        snd.video_units += (uint64_t)VBLANK_CYCLES * BW_AUDIO_RATE;
        n = (uint32_t)(snd.video_units / BUS_HZ);
        snd.video_units %= BUS_HZ;
        render(out, n);
        if (snd.dump) snd.dumped += (uint32_t)fwrite(out, 4, n, snd.dump);
    }
    publish();
    unlock();
}

void plat_sound_shutdown(void)
{
    if (snd.device) SDL_CloseAudioDevice(snd.device);
    snd.device = 0;
    if (snd.dump) {
        wav_header(snd.dump, snd.dumped);
        fclose(snd.dump);
        snd.dump = NULL;
    }
}
