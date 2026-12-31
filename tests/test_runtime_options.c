#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "camera.h"
#include "quality.h"
#include "hw3d.h"

static s32 last_kx, last_ky;
static u32 last_scale;

void g3d_hw_set_view_scale(s32 kx, s32 ky)
{
    last_kx = kx;
    last_ky = ky;
}

void g3d_hw_set_scale(u32 scale)
{
    last_scale = scale;
}

int main(void)
{
    assert(setenv("PLAT_CAMERA", "wide", 1) == 0);
    plat_camera_init();
    plat_camera_apply(1);
    assert(last_kx == 3072 && last_ky == 4096);
    assert(last_kx * 4 == last_ky * 3);

    plat_camera_cycle();
    plat_camera_apply(1);
    assert(last_kx == 2765 && last_ky == 3686);
    assert(last_kx * 4 >= last_ky * 3 - 3);
    assert(last_kx * 4 <= last_ky * 3 + 3);

    plat_camera_cycle();
    plat_camera_apply(1);
    assert(last_kx == 3379 && last_ky == 4506);
    assert(last_kx * 4 >= last_ky * 3 - 3);
    assert(last_kx * 4 <= last_ky * 3 + 3);

    plat_camera_apply(0);
    assert(last_kx == 4096 && last_ky == 4096);

    assert(setenv("PLAT_3D_SCALE", "2", 1) == 0);
    plat_quality_init();
    assert(plat_quality_scale() == 2 && last_scale == 2);
    plat_quality_cycle();
    assert(plat_quality_scale() == 1 && last_scale == 1);
    plat_quality_cycle();
    assert(plat_quality_scale() == 2 && last_scale == 2);

    assert(setenv("PLAT_3D_SCALE", "99", 1) == 0);
    plat_quality_init();
    assert(plat_quality_scale() == 1 && last_scale == 1);

    puts("camera and render quality presets test: PASS");
    return 0;
}
