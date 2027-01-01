#define _POSIX_C_SOURCE 200809L   /* setenv/unsetenv */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"

static uint8_t top[256 * 192 * 4], bottom[256 * 192 * 4];

static int is(const uint8_t *frame, int x, int y, int r)
{
    return frame[((size_t)y * PLAT_UI_SINGLE_WIDTH + (size_t)x) * 4u] == r;
}

int main(void)
{
    PlatLayout l;
    const uint8_t *f;

    memset(top, 200, sizeof top);
    memset(bottom, 20, sizeof bottom);
    unsetenv("PLAT_LAYOUT");
    assert(plat_ui_single_enabled());          /* tela única é o padrão */
    plat_ui_set_single(0);
    assert(!plat_ui_single_enabled());
    plat_ui_set_single(1);
    assert(plat_ui_single_enabled());
    plat_ui_toggle();
    assert(!plat_ui_single_enabled());

    /* Campo: mundo em tela cheia, sem nada por cima. */
    l = plat_ui_layout(1, 0);
    assert(l.bottom_w == 0);
    f = plat_ui_compose(top, bottom, 1, &l);
    assert(is(f, 0, 0, 200) && is(f, 1279, 719, 200) && is(f, 1000, 500, 200));

    /* Campo com a tela de toque pedida. */
    l = plat_ui_layout(1, 1);
    f = plat_ui_compose(top, bottom, 1, &l);
    assert(l.bottom_w == 512 && is(f, l.bottom_x, l.bottom_y, 20));

    /* Fora do campo: lado a lado, escala inteira e sem sobreposição. */
    l = plat_ui_layout(0, 0);
    assert(l.top_w % 256 == 0 && l.bottom_w % 256 == 0);
    assert(l.top_x + l.top_w <= l.bottom_x);
    assert(l.bottom_x + l.bottom_w <= PLAT_UI_SINGLE_WIDTH);
    f = plat_ui_compose(top, bottom, 1, &l);
    assert(is(f, l.top_x, l.top_y, 200) && is(f, l.bottom_x, l.bottom_y, 20));

    assert(plat_ui_compose(NULL, bottom, 1, &l) == NULL);
    puts("single-screen layout test: PASS");
    return 0;
}
