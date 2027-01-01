#ifndef PLAT_DIALOG_H
#define PLAT_DIALOG_H

#include <stdint.h>

/* Caixa de mensagem do jogo, para redesenhá-la na tela única. O texto é o
 * próprio buffer da janela (a fonte original, sem esticar). */
typedef struct {
    unsigned width, height;          /* pixels DS da janela */
    int x, y;
    uint8_t index[240 * 104];        /* índice de paleta por pixel */
} PlatDialog;

void plat_dialog_init(uint32_t draw, uint32_t erase, uint32_t remove);
/* Quadro com os dados do save, mostrado pelo menu Salvar. */
void plat_dialog_init_save_info(uint32_t draw, uint32_t erase);
int plat_dialog_read_save_info(PlatDialog *out);
void plat_dialog_observe(uint32_t pc, uint32_t window);
/* 1 se há uma caixa aberta, com o conteúdo atual em *out. */
int plat_dialog_read(PlatDialog *out);
int plat_dialog_is_open(void);
void plat_dialog_reset(void);

#endif
