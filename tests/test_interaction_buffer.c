#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "interaction_buffer.h"

#define A      (1u << 0)
#define RIGHT  (1u << 4)
#define X      (1u << 10)

int main(void)
{
    uint16_t input;

    /* Um toque curto continua válido durante o fim do passo. */
    plat_interaction_buffer_reset();
    assert(plat_interaction_buffer_apply(A | RIGHT, 1, 1, 100ul) ==
           (A | RIGHT));
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 101ul) == RIGHT);
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 102ul) == RIGHT);
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 103ul) ==
           (A | RIGHT));
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 104ul) == RIGHT);

    /* Segurar A gera pulsos com quadros de soltura entre eles. */
    plat_interaction_buffer_reset();
    assert(plat_interaction_buffer_apply(A, 1, 1, 200ul) == A);
    assert(plat_interaction_buffer_apply(A, 1, 1, 201ul) == 0u);
    assert(plat_interaction_buffer_apply(A, 1, 1, 202ul) == 0u);
    assert(plat_interaction_buffer_apply(A, 1, 1, 203ul) == A);

    /* Outros botões são preservados mesmo quando A está temporariamente solto. */
    assert(plat_interaction_buffer_apply(A | X, 1, 1, 204ul) == X);
    assert(plat_interaction_buffer_apply(A | X, 1, 1, 205ul) == X);
    assert(plat_interaction_buffer_apply(A | X, 1, 1, 206ul) == (A | X));

    /* Desativar o recurso ou sair do campo limpa a fila sem alterar a entrada. */
    input = A | RIGHT;
    assert(plat_interaction_buffer_apply(input, 0, 1, 207ul) == input);
    assert(plat_interaction_buffer_apply(input, 1, 0, 208ul) == input);
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 209ul) == RIGHT);

    /* Um toque solto expira; não reaparece muitos quadros depois. */
    plat_interaction_buffer_reset();
    assert(plat_interaction_buffer_apply(A, 1, 1, 300ul) == A);
    assert(plat_interaction_buffer_apply(0u, 1, 1, 301ul) == 0u);
    assert(plat_interaction_buffer_apply(0u, 1, 1, 312ul) == 0u);
    assert(plat_interaction_buffer_apply(0u, 1, 1, 315ul) == 0u);

    puts("buffered field interaction tests: PASS");
    return 0;
}
