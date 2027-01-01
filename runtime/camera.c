#include <stdlib.h>
#include <string.h>

#include "camera.h"
#include "g3d.h"

/*
 * Câmera PC do Platinum Resurrection.
 *
 * A política de enquadramento é código do próprio port. O runtime mantém
 * três presets fixos em fx32 e aplica a correção diretamente ao clip matrix
 * derivado da projeção que o jogo enviou ao GX. A matriz original do jogo não
 * é sobrescrita; o mesmo clip transformado alimenta geometria e testes de
 * visibilidade, para que o culling acompanhe o campo de visão ampliado.
 *
 * A camada GX apenas oferece o ponto genérico de invalidação do cache e chama
 * plat_camera_adjust_clip(). Não utilizamos os presets de câmera do Eidos.
 */
enum {
    CAMERA_WIDE = 0,
    CAMERA_WIDE_RELAXED,
    CAMERA_WIDE_CLOSE,
    CAMERA_PRESET_COUNT
};

static unsigned g_preset = CAMERA_WIDE;
static unsigned g_applied_preset = (unsigned)-1;
static int g_enabled;
static int g_applied_state = -1;

static const fx32 g_horizontal[CAMERA_PRESET_COUNT] = {
    3072, 2765, 3379
};

static const fx32 g_vertical[CAMERA_PRESET_COUNT] = {
    4096, 3686, 4506
};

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

    if (g_applied_state != state ||
        (state && g_applied_preset != g_preset)) {
        g_enabled = state;
        g_applied_state = state;
        g_applied_preset = state ? g_preset : (unsigned)-1;
        g3d_mtx_view_invalidate();
    }
}

void plat_camera_adjust_clip(G3dMtx *clip)
{
    unsigned row;

    if (clip == NULL || !g_enabled) return;

    /*
     * Matrizes row-major / vetores-linha: as colunas 0 e 1 controlam X e Y
     * do espaço de clip. Reduzir X amplia o campo horizontal; Y acompanha
     * o zoom dos presets amplo/aproximado sem deformar o conteúdo.
     */
    for (row = 0; row < 4; row++) {
        clip->m[row * 4u] = FX_MUL(clip->m[row * 4u],
                                   g_horizontal[g_preset]);
        clip->m[row * 4u + 1u] = FX_MUL(clip->m[row * 4u + 1u],
                                        g_vertical[g_preset]);
    }
}

void plat_camera_cycle(void)
{
    g_preset = (g_preset + 1u) % CAMERA_PRESET_COUNT;
}

void plat_camera_set(unsigned preset)
{
    if (preset < CAMERA_PRESET_COUNT) g_preset = preset;
}

unsigned plat_camera_preset(void) { return g_preset; }

const char *plat_camera_name(void)
{
    static const char *const names[CAMERA_PRESET_COUNT] = {
        "Widescreen", "Widescreen amplo", "Widescreen aproximado"
    };
    return names[g_preset];
}
