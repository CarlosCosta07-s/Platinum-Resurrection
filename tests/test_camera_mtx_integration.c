#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "camera.h"
#include "g3d.h"

static void expect_clip_scale(const G3dMtx *clip, fx32 horizontal, fx32 vertical)
{
    fx32 expected[16] = { 0 };

    expected[0] = horizontal;
    expected[5] = vertical;
    expected[10] = FX32_ONE;
    expected[15] = FX32_ONE;

    for (unsigned i = 0; i < 16u; i++) {
        if (clip->m[i] != expected[i]) {
            fprintf(stderr,
                    "camera GX integration: matrix[%u] expected %d, got %d\\n",
                    i, (int)expected[i], (int)clip->m[i]);
            exit(1);
        }
    }
}

int main(void)
{
    G3dMtxStack stack;
    const G3dMtx *clip;

    assert(setenv("PLAT_CAMERA", "wide", 1) == 0);
    plat_camera_init();

    g3d_mtx_stack_init(&stack);
    plat_camera_apply(0);
    g3d_mtx_stack_set_mode(&stack, G3D_MTX_MODE_PROJECTION);
    g3d_mtx_stack_load_identity(&stack);
    g3d_mtx_stack_set_mode(&stack, G3D_MTX_MODE_POSITION);
    g3d_mtx_stack_load_identity(&stack);

    /* DS layout: the cached clip matrix must remain the original identity. */
    clip = g3d_mtx_stack_clip(&stack);
    expect_clip_scale(clip, FX32_ONE, FX32_ONE);

    /* Widescreen: the runtime camera hook must be applied by the GX matrix stack. */
    plat_camera_apply(1);
    clip = g3d_mtx_stack_clip(&stack);
    expect_clip_scale(clip, 3072, 4096);

    /* Generic GX view scaling and the port camera must compose, not replace. */
    g3d_mtx_set_view_scale(2048, 6144);
    clip = g3d_mtx_stack_clip(&stack);
    expect_clip_scale(clip, FX_MUL(2048, 3072), 6144);

    g3d_mtx_set_view_scale(FX32_ONE, FX32_ONE);
    plat_camera_cycle();
    plat_camera_apply(1);
    clip = g3d_mtx_stack_clip(&stack);
    expect_clip_scale(clip, 2765, 3686);

    plat_camera_cycle();
    plat_camera_apply(1);
    clip = g3d_mtx_stack_clip(&stack);
    expect_clip_scale(clip, 3379, 4506);

    /* Returning to DS mode must invalidate the widescreen clip matrix. */
    plat_camera_apply(0);
    clip = g3d_mtx_stack_clip(&stack);
    expect_clip_scale(clip, FX32_ONE, FX32_ONE);

    puts("camera and GX matrix integration tests: PASS");
    return 0;
}
