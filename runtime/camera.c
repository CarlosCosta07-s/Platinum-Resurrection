#include <stdlib.h>
#include <string.h>

#include "camera.h"
#include "g3d.h"

/*
 * Câmera PC do Platinum Resurrection.
 *
 * Esta política é implementada pelo próprio port: escolhe um enquadramento
 * 16:9 e aplica a correção diretamente ao clip matrix derivado da matriz de
 * projeção do jogo. Não substitui a câmera de gameplay nem altera as matrizes
 * enviadas pelo código original; o ajuste é aplicado somente ao quadro final
 * de projeção, igualmente usado pelos testes de visibilidade GX.
 *
 * O mecanismo matemático é deliberadamente pequeno e determinístico em fx32,
 * evitando floats e mantendo personagens/modelos sem deformação.
 */
enum {
    CAMERA_WIDE = 0,
    CAMERA_WIDE_RELAXED,
    CAMERA_WIDE_CLOSE,
    CAMERA_PRESET_COUNT
};

static unsigned g_preset = CAMERA_WIDE;
static int g_enabled;
static int g_applied = -1;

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
    int state = single_screen ? 1 : 0;

    if (g_applied != state) {
        g_enabled = state;
        g_applied = state;
        g3d_mtx_view_invalidate();
    } else if (g_enabled && g_applied == 1) {
        /* A preset may have changed since the previous call. */
        static unsigned last_preset = (unsigned)-1;
        if (last_preset != g_preset) {
            last_preset = g_preset;
            g3d_mtx_view_invalidate();
        }
    }
}

void plat_camera_adjust_clip(G3dMtx *clip)
{
    static const fx32 horizontal[CAMERA_PRESET_COUNT] = {
        3072, 2765, 3379
    };
    static const fx32 vertical[CAMERA_PRESET_COUNT] = {
        4096, 3686, 4506
    };
    unsigned row;

    if (clip == NULL || !g_enabled) return;

    /*
     * Matriz row-major / vetores-linha: cada coluna é um eixo de saída.
     * Reduzir X abre o campo horizontal; alterar Y na mesma proporção
     * controla o zoom sem mudar a relação de aspecto 16:9.
     */
    for (row = 0; row < 4; row++) {
        clip->m[row * 4u] = FX_MUL(clip->m[row * 4u],
                                   horizontal[g_preset]);
        clip->m[row * 4u + 1u] = FX_MUL(clip->m[row * 4u + 1u],
                                        vertical[g_preset]);
    }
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
