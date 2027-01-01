#include "card.h"

#include <string.h>

#include "native_menu.h"
#include "rt.h"

#define APP_STATE 20u
#define APP_ARGS 24u
#define STATE_MAIN 1u
#define STATE_EXIT 2u
#define CASE_SIZE 104u                    /* até o fim de badges[8] */
#define REG_MASTER_A 0x0400006Cu
#define REG_MASTER_B 0x0400106Cu

static uint32_t entry, data, state;
static uint64_t frame_number = 100, seen_frame;
static uint8_t portrait[PLAT_PORTRAIT_W * PLAT_PORTRAIT_H * 4];
static uint8_t leaders[8 * PLAT_LEADER * PLAT_LEADER * 4];
static int have_art;

static int in_ram(uint32_t a, uint32_t size)
{
    return a >= 0x02000000u && a < 0x02400000u && size <= 0x02400000u - a;
}

void plat_card_init(uint32_t trainer_case_main)
{
    entry = trainer_case_main;
    data = 0;
}

void plat_card_observe(uint32_t pc, uint32_t app_manager)
{
    uint32_t args;

    if (!pc || pc != entry || !in_ram(app_manager, APP_ARGS + 4u)) return;
    args = mem_r32(app_manager + APP_ARGS);
    if (!in_ram(args, CASE_SIZE)) return;
    if (frame_number - seen_frame > 3u) have_art = 0;
    data = args;
    state = mem_r32(app_manager + APP_STATE);
    seen_frame = frame_number;
}

static int active(void) { return data && frame_number - seen_frame <= 3u; }

int plat_card_is_active(void) { return active(); }

uint16_t plat_card_filter(uint16_t pressed)
{
    return active() ? (uint16_t)(pressed & ~1u) : pressed;
}

static void crop(const uint8_t *screen, unsigned scale, int x, int y,
                 int w, int h, uint8_t *out)
{
    for (int yy = 0; yy < h; yy++)
        for (int xx = 0; xx < w; xx++)
            memcpy(out + (size_t)(yy * w + xx) * 4u,
                   screen + ((size_t)(y + yy) * scale * 256u * scale +
                             (size_t)(x + xx) * scale) * 4u, 4u);
}

/* Só recorta com a ficha parada e sem esmaecimento. */
static void capture(const uint8_t *top, const uint8_t *bottom, unsigned scale)
{
    static const int lx[4] = {24, 80, 136, 192}, ly[2] = {32, 88};
    uint8_t key[3];

    if (state != STATE_MAIN || (mem_r16(REG_MASTER_A) & 31u) ||
        (mem_r16(REG_MASTER_B) & 31u) || !top || !bottom)
        return;
    crop(top, scale, 168, 54, PLAT_PORTRAIT_W, PLAT_PORTRAIT_H, portrait);
    memcpy(key, portrait, 3);                       /* fundo da moldura */
    for (int i = 0; i < PLAT_PORTRAIT_W * PLAT_PORTRAIT_H; i++)
        portrait[i * 4 + 3] = memcmp(portrait + i * 4, key, 3) ? 255 : 0;
    for (int i = 0; i < 8; i++)
        crop(bottom, scale, lx[i % 4], ly[i / 4], PLAT_LEADER, PLAT_LEADER,
             leaders + (size_t)i * PLAT_LEADER * PLAT_LEADER * 4u);
    have_art = 1;
}

void plat_card_view(PlatCard *v, const uint8_t *top, const uint8_t *bottom,
                    unsigned scale)
{
    uint32_t playtime;
    unsigned flags, i;

    memset(v, 0, sizeof *v);
    if (!active() || state == STATE_EXIT) return;
    capture(top, bottom, scale);
    v->show = 1;
    v->stars = mem_r8(data + 3u);
    flags = mem_r8(data + 4u);
    v->female = (flags >> 2) & 1;
    v->pokedex = (flags >> 3) & 1;
    for (i = 0; i < 7u; i++) {
        uint16_t code = mem_r16(data + 8u + i * 2u);
        if (code == 0xFFFFu) break;
        v->name[i] = plat_decode_char(code);
    }
    playtime = mem_r32(data + 24u);
    if (in_ram(playtime, 4u)) {
        v->hours = mem_r16(playtime);
        v->minutes = mem_r8(playtime + 2u);
    }
    v->money = mem_r32(data + 28u);
    v->seen = mem_r32(data + 32u);
    v->score = mem_r32(data + 36u);
    v->id = mem_r16(data + 40u);
    v->started_year = mem_r8(data + 47u);
    v->started_month = mem_r8(data + 48u);
    v->started_day = mem_r8(data + 49u);
    v->hof_year = mem_r8(data + 50u);
    v->hof_month = mem_r8(data + 51u);
    v->hof_day = mem_r8(data + 52u);
    v->hof_minute = mem_r8(data + 53u);
    v->hof_hour = mem_r16(data + 44u);
    v->link_wins = mem_r32(data + 60u);
    v->link_losses = mem_r32(data + 64u);
    v->trades = mem_r32(data + 68u);
    for (i = 0; i < 8u; i++) v->badge[i] = mem_r32(data + 72u + i * 4u) & 1u;
    v->have_art = have_art;
    v->portrait = portrait;
    v->leaders = leaders;
}

void plat_card_advance_frame(void) { frame_number++; }
