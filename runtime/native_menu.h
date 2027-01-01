#ifndef PLAT_NATIVE_MENU_H
#define PLAT_NATIVE_MENU_H
#include <stdint.h>

/*
 * Substituição visual em camadas:
 * - StartMenu_Main: menu de pausa e suas opções desbloqueadas;
 * - Menu_ProcessInput/WithSound: menus simples baseados em MenuTemplate;
 * - ListMenu_ProcessInput: listas roláveis, posição, cursor e cabeçalhos.
 * O jogo original continua controlando a entrada, a confirmação e os callbacks.
 */
void plat_native_menu_init(uint32_t start_menu_entry,
                           uint32_t menu_process_input_entry,
                           uint32_t menu_process_input_sound_entry,
                           uint32_t list_menu_process_entry);
void plat_native_menu_observe(uint32_t pc, uint32_t argument0);
int plat_native_menu_is_active(void);
void plat_native_menu_render(uint8_t *rgba, unsigned width, unsigned height,
                             unsigned scale);
void plat_native_menu_render_standard(uint8_t *rgba, unsigned width,
                                      unsigned height, unsigned scale,
                                      int bottom_screen);
void plat_native_menu_render_list(uint8_t *rgba, unsigned width,
                                  unsigned height, unsigned scale,
                                  int bottom_screen);
void plat_native_menu_advance_frame(void);

/* Acesso de leitura para testes, sem expor ou alterar o estado do jogo. */
int plat_native_menu_get_state(unsigned *count, unsigned *cursor,
                               uint8_t *options, unsigned capacity);
int plat_native_menu_get_list_state(unsigned *count, unsigned *max_display,
                                    unsigned *list_pos, unsigned *cursor_pos,
                                    unsigned *screen);
int plat_native_menu_get_bag_state(unsigned *pocket_type,
                                   unsigned *accessible_pockets,
                                   unsigned *occupied_items,
                                   unsigned *selected_item,
                                   unsigned *selected_quantity);

/* Retrato somente-leitura do que o jogo está mostrando, para a interface moderna. */
#define PLAT_VIEW_ROWS 24u
typedef enum {
    PLAT_VIEW_NONE, PLAT_VIEW_PAUSE, PLAT_VIEW_CHOICE, PLAT_VIEW_LIST, PLAT_VIEW_BAG
} PlatViewKind;
typedef struct {
    PlatViewKind kind;
    unsigned count, cursor;              /* linhas em labels[] e a selecionada */
    unsigned columns, rows;              /* grade dos menus de escolha */
    unsigned screen;                     /* 0 = tela de cima, 1 = de baixo */
    int x, y, width, height;             /* janela original, em pixels DS */
    const char *labels[PLAT_VIEW_ROWS];
    uint8_t headers[PLAT_VIEW_ROWS];
    uint8_t has_item[PLAT_VIEW_ROWS];
    uint16_t item_ids[PLAT_VIEW_ROWS];
    uint16_t quantities[PLAT_VIEW_ROWS];
    uint16_t icon_member[PLAT_VIEW_ROWS];    /* arte do item na ROM; 0 = sem */
    uint16_t palette_member[PLAT_VIEW_ROWS];
    uint8_t options[PLAT_VIEW_ROWS];     /* ids do menu de pausa */
    unsigned pocket, pocket_count;       /* Bolsa */
    uint8_t pockets[8];
} PlatView;
void plat_native_menu_view(PlatView *view);

/* Charmap do jogo para Latin-1 (espaço quando não há equivalente). */
char plat_decode_char(uint16_t code);

/* sItemArchiveIDs: {dados, ícone, paleta, gen3} por item. */
void plat_native_menu_set_item_table(uint32_t table);
/* Membros de item_icon.narc para um item; 0 se ainda não der para ler. */
int plat_native_menu_item_art(unsigned item, unsigned *icon, unsigned *palette);

/* Campo (mundo livre, sem outra aplicação aberta por cima). */
void plat_native_menu_set_field_entry(uint32_t field_process_entry);
int plat_native_menu_field_active(void);
#endif
