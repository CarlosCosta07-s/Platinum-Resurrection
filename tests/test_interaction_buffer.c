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
    assert(plat_interaction_buffer_apply(A | RIGHT, 1, 1, 0, 100ul) ==
           (A | RIGHT));
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 0, 101ul) == RIGHT);
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 0, 102ul) == RIGHT);
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 0, 103ul) ==
           (A | RIGHT));
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 0, 104ul) == RIGHT);

    /* Segurar A gera pulsos com quadros de soltura entre eles. */
    plat_interaction_buffer_reset();
    assert(plat_interaction_buffer_apply(A, 1, 1, 0, 200ul) == A);
    assert(plat_interaction_buffer_apply(A, 1, 1, 0, 201ul) == 0u);
    assert(plat_interaction_buffer_apply(A, 1, 1, 0, 202ul) == 0u);
    assert(plat_interaction_buffer_apply(A, 1, 1, 0, 203ul) == A);

    /* Outros botões são preservados mesmo quando A está temporariamente solto. */
    assert(plat_interaction_buffer_apply(A | X, 1, 1, 0, 204ul) == X);
    assert(plat_interaction_buffer_apply(A | X, 1, 1, 0, 205ul) == X);
    assert(plat_interaction_buffer_apply(A | X, 1, 1, 0, 206ul) == (A | X));

    /* Desativar o recurso ou sair do campo limpa a fila sem alterar a entrada. */
    input = A | RIGHT;
    assert(plat_interaction_buffer_apply(input, 0, 1, 0, 207ul) == input);
    assert(plat_interaction_buffer_apply(input, 1, 0, 0, 208ul) == input);
    assert(plat_interaction_buffer_apply(RIGHT, 1, 1, 0, 209ul) == RIGHT);

    /* Um toque solto expira; não reaparece muitos quadros depois. */
    plat_interaction_buffer_reset();
    assert(plat_interaction_buffer_apply(A, 1, 1, 0, 300ul) == A);
    assert(plat_interaction_buffer_apply(0u, 1, 1, 0, 301ul) == 0u);
    assert(plat_interaction_buffer_apply(0u, 1, 1, 0, 312ul) == 0u);
    assert(plat_interaction_buffer_apply(0u, 1, 1, 0, 315ul) == 0u);

    /* A mantido na troca de mapa fica bloqueado até a soltura física. */
    plat_interaction_buffer_reset();
    assert(plat_interaction_buffer_apply(A, 1, 0, 1, 400ul) == A);
    assert(plat_interaction_buffer_apply(A, 1, 0, 1, 401ul) == A);
    assert(plat_interaction_buffer_apply(A, 1, 1, 0, 402ul) == 0u);
    assert(plat_interaction_buffer_apply(A, 1, 1, 0, 403ul) == 0u);
    assert(plat_interaction_buffer_apply(0u, 1, 1, 0, 404ul) == 0u);
    assert(plat_interaction_buffer_apply(A, 1, 1, 0, 405ul) == A);

    /* Um toque que termina ainda durante a transição não reaparece depois. */
    plat_interaction_buffer_reset();
    assert(plat_interaction_buffer_apply(A, 1, 0, 1, 500ul) == A);
    assert(plat_interaction_buffer_apply(0u, 1, 0, 1, 501ul) == 0u);
    assert(plat_interaction_buffer_apply(0u, 1, 1, 0, 502ul) == 0u);
    assert(plat_interaction_buffer_apply(A, 1, 1, 0, 503ul) == A);

    puts("buffered field interaction tests: PASS");
    return 0;
}
