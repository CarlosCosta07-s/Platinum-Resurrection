#include <stdlib.h>
#include <string.h>

#include "camera.h"
#include "hw3d.h"

/*
 * O clip matrix do motor Eidos altera a projeção usada tanto pelos vértices
 * quanto pelos testes GX de visibilidade. kx/ky preservam a proporção 16:9:
 * kx = 3/4 de ky. O fator conjunto controla o enquadramento sem deformar
 * personagens nem cenários quando o quadro 4:3 é apresentado em 16:9.
 */
enum {
    CAMERA_WIDE = 0,
    CAMERA_WIDE_RELAXED,
    CAMERA_WIDE_CLOSE,
    CAMERA_PRESET_COUNT
};

static unsigned g_preset = CAMERA_WIDE;

void plat_camera_init(void)
{
    const char *value = getenv("PLAT_CAMERA");

    if (value == NULL || strcmp(value, "wide") == 0) {
        g_preset = CAMERA_WIDE;
    } else if (strcmp(value, "relaxed") == 0) {
        g_preset = CAMERA_WIDE_RELAXED;
    } else if (strcmp(value, "close") == 0) {
        g_preset = CAMERA_WIDE_CLOSE;
    } else {
        g_preset = CAMERA_WIDE;
    }
}

void plat_camera_apply(int single_screen)
{
    static const int kx[CAMERA_PRESET_COUNT] = { 3072, 2765, 3379 };
    static const int ky[CAMERA_PRESET_COUNT] = { 4096, 3686, 4506 };

    if (!single_screen) {
        g3d_hw_set_view_scale(4096, 4096);
        return;
    }
    g3d_hw_set_view_scale(kx[g_preset], ky[g_preset]);
}

void plat_camera_cycle(void)
{
    g_preset = (g_preset + 1u) % CAMERA_PRESET_COUNT;
}

const char *plat_camera_name(void)
{
    static const char *const names[CAMERA_PRESET_COUNT] = {
        "Widescreen", "Widescreen amplo", "Widescreen aproximado"
    };
    return names[g_preset];
}
