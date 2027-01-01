#include "dialog.h"

#include <string.h>

#include "rt.h"

static uint32_t draw_entry, erase_entry, remove_entry, current;
static uint32_t info_draw, info_erase, info_object;

/* SaveInfoWindow.window */
#define SAVE_INFO_WINDOW_PTR 16u

static int read_window(uint32_t window, PlatDialog *out);

static int in_ram(uint32_t a, uint32_t size)
{
    return a >= 0x02000000u && a < 0x02400000u && size <= 0x02400000u - a;
}

void plat_dialog_init(uint32_t draw, uint32_t erase, uint32_t remove)
{
    draw_entry = draw;
    erase_entry = erase;
    remove_entry = remove;
    current = 0;
}

void plat_dialog_observe(uint32_t pc, uint32_t window)
{
    if (!pc) return;
    if (pc == draw_entry) current = window;
    else if ((pc == erase_entry || pc == remove_entry) && window == current)
        current = 0;
    if (pc == info_draw) info_object = window;
    else if (pc == info_erase) info_object = 0;
}

void plat_dialog_init_save_info(uint32_t draw, uint32_t erase)
{
    info_draw = draw;
    info_erase = erase;
    info_object = 0;
}

void plat_dialog_reset(void) { current = info_object = 0; }

int plat_dialog_read(PlatDialog *out)
{
    return current && read_window(current, out);
}

int plat_dialog_is_open(void)
{
    return current != 0u;
}

int plat_dialog_read_save_info(PlatDialog *out)
{
    if (!info_object || !in_ram(info_object, SAVE_INFO_WINDOW_PTR + 4u)) return 0;
    return read_window(mem_r32(info_object + SAVE_INFO_WINDOW_PTR), out);
}

/* Window: bgConfig, bgLayer@4, left@5, top@6, width@7, height@8, pixels@12. */
static int read_window(uint32_t window, PlatDialog *out)
{
    unsigned layer, w, h;
    uint32_t pixels;

    if (!in_ram(window, 16u) || !mem_r32(window)) return 0;
    layer = mem_r8(window + 4u);
    w = mem_r8(window + 7u);
    h = mem_r8(window + 8u);
    pixels = mem_r32(window + 12u);
    if (layer > 3u || w < 4u || w > 30u || h < 2u || h > 13u ||
        w * h * 64u > sizeof out->index ||
        !in_ram(pixels, w * h * 32u))
        return 0;
    out->width = w * 8u;
    out->height = h * 8u;
    out->x = (int)mem_r8(window + 5u) * 8;
    out->y = (int)mem_r8(window + 6u) * 8;
    for (unsigned y = 0; y < out->height; y++) {
        for (unsigned x = 0; x < out->width; x++) {
            uint32_t at = pixels + ((y / 8u) * w + x / 8u) * 32u +
                          (y % 8u) * 4u + (x % 8u) / 2u;
            uint8_t byte = mem_r8(at);
            out->index[y * out->width + x] = (x & 1u) ? byte >> 4 : byte & 15u;
        }
    }
    return 1;
}
