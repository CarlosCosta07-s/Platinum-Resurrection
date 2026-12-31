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

static void fill_projection(G3dMtx *m)
{
    unsigned row;

    for (row = 0; row < 4u; row++) {
        m->m[row * 4u] = (fx32)(row + 1u) * FX32_ONE;
        m->m[row * 4u + 1u] = (fx32)(row + 5u) * FX32_ONE;
        m->m[row * 4u + 2u] = (fx32)(row + 9u) * FX32_ONE;
        m->m[row * 4u + 3u] = (fx32)(row + 13u) * FX32_ONE;
    }
}

static void assert_projection_scaled(const G3dMtx *m,
                                     fx32 horizontal, fx32 vertical)
{
    unsigned row;

    for (row = 0; row < 4u; row++) {
        assert(m->m[row * 4u] == (fx32)(row + 1u) * horizontal);
        assert(m->m[row * 4u + 1u] == (fx32)(row + 5u) * vertical);
        assert(m->m[row * 4u + 2u] == (fx32)(row + 9u) * FX32_ONE);
        assert(m->m[row * 4u + 3u] == (fx32)(row + 13u) * FX32_ONE);
    }
}

int main(void)
{
    G3dMtx clip;

    assert(setenv("PLAT_CAMERA", "wide", 1) == 0);
    plat_camera_init();
    plat_camera_apply(1);
    assert(invalidations == 1);

    fill_projection(&clip);
    plat_camera_adjust_clip(&clip);
    assert_projection_scaled(&clip, 3072, 4096);
    plat_camera_adjust_clip(NULL);

    plat_camera_cycle();
    plat_camera_apply(1);
    assert(invalidations == 2);
    fill_projection(&clip);
    plat_camera_adjust_clip(&clip);
    assert_projection_scaled(&clip, 2765, 3686);

    plat_camera_cycle();
    plat_camera_apply(1);
    assert(invalidations == 3);
    fill_projection(&clip);
    plat_camera_adjust_clip(&clip);
    assert_projection_scaled(&clip, 3379, 4506);

    plat_camera_apply(0);
    assert(invalidations == 4);
    fill_projection(&clip);
    plat_camera_adjust_clip(&clip);
    assert_projection_scaled(&clip, FX32_ONE, FX32_ONE);
    plat_camera_apply(0);
    assert(invalidations == 4);

    /* Um valor inválido deve voltar ao preset padrão, sem estado residual. */
    assert(setenv("PLAT_CAMERA", "not-a-preset", 1) == 0);
    plat_camera_init();
    plat_camera_apply(1);
    assert(invalidations == 5);
    fill_projection(&clip);
    plat_camera_adjust_clip(&clip);
    assert_projection_scaled(&clip, 3072, 4096);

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
    assert(setenv("PLAT_3D_SCALE", "2junk", 1) == 0);
    plat_quality_init();
    assert(plat_quality_scale() == 1 && last_scale == 1);
    assert(setenv("PLAT_3D_SCALE", "", 1) == 0);
    plat_quality_init();
    assert(plat_quality_scale() == 1 && last_scale == 1);

    puts("project camera and render quality tests: PASS");
    return 0;
}
