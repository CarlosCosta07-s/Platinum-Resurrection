#include <stdlib.h>
#include <string.h>

#include "hw3d.h"
#include "quality.h"

#define PLAT_QUALITY_MIN 1u
#define PLAT_QUALITY_MAX 2u

static unsigned g_scale = 1u;

void plat_quality_init(void)
{
    const char *value = getenv("PLAT_3D_SCALE");
    char *end = NULL;
    unsigned long requested;

    g_scale = PLAT_QUALITY_MIN;
    if (value != NULL && value[0] != '\0') {
        requested = strtoul(value, &end, 10);
        if (end != value && *end == '\0' &&
            requested >= PLAT_QUALITY_MIN && requested <= PLAT_QUALITY_MAX) {
            g_scale = (unsigned)requested;
        }
    }
    g3d_hw_set_scale(g_scale);
}

void plat_quality_cycle(void)
{
    g_scale = g_scale == PLAT_QUALITY_MIN ? PLAT_QUALITY_MAX : PLAT_QUALITY_MIN;
    g3d_hw_set_scale(g_scale);
}

void plat_quality_set(unsigned scale)
{
    if (scale < PLAT_QUALITY_MIN || scale > PLAT_QUALITY_MAX || scale == g_scale) return;
    g_scale = scale;
    g3d_hw_set_scale(g_scale);
}

unsigned plat_quality_scale(void)
{
    return g_scale;
}

const char *plat_quality_name(void)
{
    return g_scale == 1u ? "3D nativo" : "3D 2x";
}
