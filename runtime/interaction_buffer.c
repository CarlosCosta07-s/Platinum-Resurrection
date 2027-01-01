#include "interaction_buffer.h"

#define KEY_A                    (1u << 0)
#define BUFFER_WINDOW_FRAMES     12ul
#define REPEAT_INTERVAL_FRAMES    3ul

static int previous_a;
static int pending;
static int have_pulse;
static unsigned long expires_at;
static unsigned long last_pulse_frame;
static int suppress_a_until_release;

void plat_interaction_buffer_reset(void)
{
    previous_a = 0;
    pending = 0;
    have_pulse = 0;
    expires_at = 0;
    last_pulse_frame = 0;
    suppress_a_until_release = 0;
}

uint16_t plat_interaction_buffer_apply(uint16_t held_keys, int enabled,
                                       int field_active, int map_transitioning,
                                       unsigned long frame)
{
    int a_held = (held_keys & KEY_A) != 0;

    /*
     * Se A continuar pressionado ao fim da transição, não o reapresente no
     * campo novo. Só rearma depois que o estado físico indicar soltura.
     */
    if (map_transitioning && a_held) {
        suppress_a_until_release = 1;
    } else if (!map_transitioning && suppress_a_until_release) {
        if (a_held) held_keys &= (uint16_t)~KEY_A;
        else suppress_a_until_release = 0;
    }

    a_held = (held_keys & KEY_A) != 0;
    if (!enabled || !field_active || map_transitioning) {
        /* Não carrega ações de diálogo/menu para o retorno ao campo. */
        previous_a = a_held;
        pending = 0;
        have_pulse = 0;
        return held_keys;
    }

    if (a_held && !previous_a) {
        pending = 1;
        have_pulse = 0;
        expires_at = frame + BUFFER_WINDOW_FRAMES;
    }
    previous_a = a_held;

    if (!pending) return held_keys;

    if (!a_held && frame >= expires_at) {
        pending = 0;
        have_pulse = 0;
        return held_keys;
    }

    if (!have_pulse || frame < last_pulse_frame ||
        frame - last_pulse_frame >= REPEAT_INTERVAL_FRAMES) {
        have_pulse = 1;
        last_pulse_frame = frame;
        held_keys |= KEY_A;
    } else {
        /* Insere quadros de soltura para o jogo receber uma nova borda A. */
        held_keys &= (uint16_t)~KEY_A;
    }

    return held_keys;
}
