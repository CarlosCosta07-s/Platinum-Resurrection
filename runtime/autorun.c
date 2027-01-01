#include "autorun.h"

#define KEY_B       (1u << 1)
#define KEY_DIRECTIONS (0x0Fu << 4)

uint16_t plat_autorun_apply(uint16_t pressed, int enabled,
                            int field_active, int menu_active,
                            int dialog_active, int card_active)
{
    if (!enabled || !field_active || menu_active ||
        dialog_active || card_active)
        return pressed;

    if (pressed & KEY_DIRECTIONS)
        pressed |= KEY_B;
    return pressed;
}
