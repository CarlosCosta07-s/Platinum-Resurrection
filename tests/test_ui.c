#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "ui.h"

int main(void)
{
    static uint8_t top[256 * 192 * 4];
    static uint8_t bottom[256 * 192 * 4];
    const uint8_t *frame;
    int width = 0, height = 0;
    int touch_x = 0, touch_y = 0, touch_w = 0, touch_h = 0;
    int initial_mode;
    size_t world_pixel, panel_pixel, side_pixel;

    for (size_t i = 0; i < sizeof top; i += 4) {
        top[i] = 200; top[i + 1] = 80; top[i + 2] = 40; top[i + 3] = 255;
        bottom[i] = 20; bottom[i + 1] = 190; bottom[i + 2] = 230; bottom[i + 3] = 255;
    }

    initial_mode = plat_ui_single_enabled();
    plat_ui_toggle();
    assert(plat_ui_single_enabled() != initial_mode);
    plat_ui_toggle();
    assert(plat_ui_single_enabled() == initial_mode);

    frame = plat_ui_compose(top, bottom, &width, &height,
                            &touch_x, &touch_y, &touch_w, &touch_h);
    assert(frame != NULL);
    assert(width == 512 && height == 288);
    assert(touch_x == 300 && touch_y == 128);
    assert(touch_w == 192 && touch_h == 144);

    world_pixel = ((size_t)96 * width + 128) * 4;
    assert(frame[world_pixel] == 200);
    assert(frame[world_pixel + 1] == 80);
    assert(frame[world_pixel + 2] == 40);

    panel_pixel = ((size_t)200 * width + 400) * 4;
    assert(frame[panel_pixel] == 20);
    assert(frame[panel_pixel + 1] == 190);
    assert(frame[panel_pixel + 2] == 230);

    side_pixel = ((size_t)10 * width + 10) * 4;
    assert(frame[side_pixel] == (uint8_t)(200u * 82u / 255u));

    assert(plat_ui_compose(NULL, bottom, NULL, NULL, NULL, NULL, NULL, NULL) == NULL);
    puts("one-screen composition test: PASS");
    return 0;
}
