#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "ui.h"

#define TEST_W 512
#define TEST_H 384

int main(void)
{
    static uint8_t top[TEST_W * TEST_H * 4];
    static uint8_t bottom[TEST_W * TEST_H * 4];
    const uint8_t *frame;
    int width = 0, height = 0;
    int touch_x = 0, touch_y = 0, touch_w = 0, touch_h = 0;
    int initial_mode;
    size_t world_pixel, panel_pixel, edge_pixel;
    size_t i;

    for (i = 0; i < sizeof top; i += 4) {
        top[i] = 200; top[i + 1] = 80; top[i + 2] = 40; top[i + 3] = 255;
        bottom[i] = 20; bottom[i + 1] = 190; bottom[i + 2] = 230; bottom[i + 3] = 255;
    }

    initial_mode = plat_ui_single_enabled();
    plat_ui_toggle();
    assert(plat_ui_single_enabled() != initial_mode);
    plat_ui_toggle();
    assert(plat_ui_single_enabled() == initial_mode);

    frame = plat_ui_compose(top, bottom, 1, 0, &width, &height,
                            &touch_x, &touch_y, &touch_w, &touch_h);
    assert(frame != NULL);
    assert(width == 512 && height == 288);
    assert(touch_x == 300 && touch_y == 128);
    assert(touch_w == 192 && touch_h == 144);

    world_pixel = ((size_t)96 * (size_t)width + 128u) * 4u;
    assert(frame[world_pixel] == 200);
    assert(frame[world_pixel + 1] == 80);
    assert(frame[world_pixel + 2] == 40);

    panel_pixel = ((size_t)200 * (size_t)width + 400u) * 4u;
    assert(frame[panel_pixel] == 20);
    assert(frame[panel_pixel + 1] == 190);
    assert(frame[panel_pixel + 2] == 230);

    edge_pixel = ((size_t)10 * (size_t)width + 10u) * 4u;
    assert(frame[edge_pixel] == 200);
    assert(frame[edge_pixel + 1] == 80);
    assert(frame[edge_pixel + 2] == 40);

    frame = plat_ui_compose(top, bottom, 2, 0, &width, &height,
                            &touch_x, &touch_y, &touch_w, &touch_h);
    assert(frame != NULL);
    assert(width == 1024 && height == 576);
    assert(touch_x == 600 && touch_y == 256);
    assert(touch_w == 384 && touch_h == 288);

    world_pixel = ((size_t)192 * (size_t)width + 256u) * 4u;
    assert(frame[world_pixel] == 200);
    assert(frame[world_pixel + 1] == 80);
    assert(frame[world_pixel + 2] == 40);

    panel_pixel = ((size_t)400 * (size_t)width + 800u) * 4u;
    assert(frame[panel_pixel] == 20);
    assert(frame[panel_pixel + 1] == 190);
    assert(frame[panel_pixel + 2] == 230);


    frame = plat_ui_compose(top, bottom, 1, 1, &width, &height,
                            &touch_x, &touch_y, &touch_w, &touch_h);
    assert(frame != NULL);
    assert(width == 512 && height == 288);
    assert(touch_x == 266 && touch_y == 96);
    assert(touch_w == 230 && touch_h == 172);
    frame = plat_ui_compose(top, bottom, 2, 1, &width, &height,
                            &touch_x, &touch_y, &touch_w, &touch_h);
    assert(frame != NULL);
    assert(width == 1024 && height == 576);
    assert(touch_x == 532 && touch_y == 192);
    assert(touch_w == 460 && touch_h == 344);

    assert(plat_ui_compose(NULL, bottom, 1, 0, NULL, NULL, NULL, NULL, NULL, NULL) == NULL);
    puts("widescreen composition 1x/2x test: PASS");
    return 0;
}
