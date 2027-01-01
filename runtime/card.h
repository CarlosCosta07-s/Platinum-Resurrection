#ifndef PLAT_CARD_H
#define PLAT_CARD_H

#include <stdint.h>

/*
 * Ficha do treinador: os dados vêm da estrutura TrainerCase do jogo e a arte
 * (retrato e líderes de ginásio) é recortada das telas originais.
 */
#define PLAT_PORTRAIT_W 64
#define PLAT_PORTRAIT_H 68
#define PLAT_LEADER 40

typedef struct {
    int show, female, pokedex, have_art;
    char name[12];
    unsigned id, money, seen, score, hours, minutes, stars;
    unsigned started_year, started_month, started_day;
    unsigned hof_year, hof_month, hof_day, hof_hour, hof_minute;
    unsigned link_wins, link_losses, trades;
    uint8_t badge[8];
    const uint8_t *portrait;          /* RGBA, fundo transparente */
    const uint8_t *leaders;           /* 8 x RGBA 40x40 */
} PlatCard;

void plat_card_init(uint32_t trainer_case_main);
void plat_card_observe(uint32_t pc, uint32_t app_manager);
/* Na ficha, A não vira o cartão: o verso já aparece na mesma tela. */
uint16_t plat_card_filter(uint16_t pressed);
int plat_card_is_active(void);
/* top/bottom: telas do DS neste quadro, na escala dada. */
void plat_card_view(PlatCard *view, const uint8_t *top, const uint8_t *bottom,
                    unsigned scale);
void plat_card_advance_frame(void);

#endif
