#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "camera.h"
#include "quality.h"
#include "g3d.h"

static unsigned invalidations;
static u32 last_scale;

void g3d_mtx_view_invalidate(void)
{
    invalidations++;
}

void g3d_hw_set_scale(u32 scale)
{
    last_scale = scale;
}

static void identity(G3dMtx *m)
{
    memset(m, 0, sizeof(*m));
    m->m[0] = m->m[5] = m->m[10] = m->m[15] = FX32_ONE;
}

int main(void)
{
    G3dMtx clip;

    assert(setenv("PLAT_CAMERA", "wide", 1) == 0);
    plat_camera_init();
    plat_camera_apply(1);
    assert(invalidations == 1);
    identity(&clip);
    plat_camera_adjust_clip(&clip);
    assert(clip.m[0] == 3072 && clip.m[5] == 4096);
    assert(clip.m[10] == 4096 && clip.m[15] == 4096);

    plat_camera_cycle();
    plat_camera_apply(1);
    assert(invalidations == 2);
    identity(&clip);
    plat_camera_adjust_clip(&clip);
    assert(clip.m[0] == 2765 && clip.m[5] == 3686);

    plat_camera_cycle();
    plat_camera_apply(1);
    assert(invalidations == 3);
    identity(&clip);
    plat_camera_adjust_clip(&clip);
    assert(clip.m[0] == 3379 && clip.m[5] == 4506);

    plat_camera_apply(0);
    assert(invalidations == 4);
    identity(&clip);
    plat_camera_adjust_clip(&clip);
    assert(clip.m[0] == FX32_ONE && clip.m[5] == FX32_ONE);
    plat_camera_apply(0);
    assert(invalidations == 4);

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

    puts("project camera and render quality tests: PASS");
    return 0;
}
