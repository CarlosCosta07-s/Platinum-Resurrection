#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "autorun.h"

#define A       (1u << 0)
#define B       (1u << 1)
#define RIGHT   (1u << 4)
#define LEFT    (1u << 5)
#define UP      (1u << 6)
#define DOWN    (1u << 7)
#define X       (1u << 10)

int main(void)
{
    uint16_t input;

    /* Desativado: a entrada original passa sem alterações. */
    input = RIGHT | X;
    assert(plat_autorun_apply(input, 0, 1, 0, 0, 0) == input);

    /* No campo livre, B é mantido enquanto uma direção estiver pressionada. */
    assert(plat_autorun_apply(RIGHT, 1, 1, 0, 0, 0) == (RIGHT | B));
    assert(plat_autorun_apply(LEFT | A, 1, 1, 0, 0, 0) == (LEFT | A | B));
    assert(plat_autorun_apply(UP, 1, 1, 0, 0, 0) == (UP | B));
    assert(plat_autorun_apply(DOWN, 1, 1, 0, 0, 0) == (DOWN | B));

    /* Sem direção, a corrida não é injetada. */
    assert(plat_autorun_apply(A, 1, 1, 0, 0, 0) == A);
    assert(plat_autorun_apply(0, 1, 1, 0, 0, 0) == 0);

    /* Fora do campo ou em qualquer interface modal, os botões são preservados. */
    assert(plat_autorun_apply(RIGHT, 1, 0, 0, 0, 0) == RIGHT);
    assert(plat_autorun_apply(RIGHT, 1, 1, 1, 0, 0) == RIGHT);
    assert(plat_autorun_apply(RIGHT, 1, 1, 0, 1, 0) == RIGHT);
    assert(plat_autorun_apply(RIGHT, 1, 1, 0, 0, 1) == RIGHT);

    /* Não remove um B pressionado manualmente e preserva bits estendidos. */
    assert(plat_autorun_apply(RIGHT | B | X, 1, 1, 0, 0, 0) ==
           (RIGHT | B | X));

    puts("guarded auto-run test: PASS");
    return 0;
}
