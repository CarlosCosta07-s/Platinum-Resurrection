/*
 * Menu nativo de seleção de save do Platinum Resurrection.
 * Renderizado pelo SDL2 antes de iniciar a execução do jogo.
 */
#include "save_menu.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "save_store.h"
#include "save_compat.h"

#define MENU_WIDTH 256
#define MENU_HEIGHT 384
#define SLOT_COUNT 4
#define SLOT_X 12
#define SLOT_W 232
#define SLOT_H 47
#define SLOT_GAP 5
#define SLOT_TOP 88

typedef enum {
    MENU_SLOT_EMPTY,
    MENU_SLOT_READY,
    MENU_SLOT_RECOVERABLE,
    MENU_SLOT_CORRUPT,
    MENU_SLOT_INCOMPATIBLE,
    MENU_SLOT_ERROR
} MenuSlotState;

typedef struct {
    MenuSlotState state;
    const char *label;
    SDL_Color color;
    int selectable;
    int can_delete;
    uint64_t generation;
} MenuSlotView;

static const uint8_t *font_glyph(char ch)
{
    static const uint8_t font[128][7] = {
        ['A']={14,17,17,31,17,17,17}, ['B']={30,17,17,30,17,17,30},
        ['C']={14,17,16,16,16,17,14}, ['D']={30,17,17,17,17,17,30},
        ['E']={31,16,16,30,16,16,31}, ['F']={31,16,16,30,16,16,16},
        ['G']={14,17,16,23,17,17,15}, ['H']={17,17,17,31,17,17,17},
        ['I']={14,4,4,4,4,4,14}, ['J']={7,2,2,2,18,18,12},
        ['K']={17,18,20,24,20,18,17}, ['L']={16,16,16,16,16,16,31},
        ['M']={17,27,21,21,17,17,17}, ['N']={17,25,21,19,17,17,17},
        ['O']={14,17,17,17,17,17,14}, ['P']={30,17,17,30,16,16,16},
        ['Q']={14,17,17,17,21,18,13}, ['R']={30,17,17,30,20,18,17},
        ['S']={15,16,16,14,1,1,30}, ['T']={31,4,4,4,4,4,4},
        ['U']={17,17,17,17,17,17,14}, ['V']={17,17,17,17,17,10,4},
        ['W']={17,17,17,21,21,21,10}, ['X']={17,17,10,4,10,17,17},
        ['Y']={17,17,10,4,4,4,4}, ['Z']={31,1,2,4,8,16,31},
        ['0']={14,17,19,21,25,17,14}, ['1']={4,12,4,4,4,4,14},
        ['2']={14,17,1,2,4,8,31}, ['3']={30,1,1,14,1,1,30},
        ['4']={2,6,10,18,31,2,2}, ['5']={31,16,16,30,1,1,30},
        ['6']={14,16,16,30,17,17,14}, ['7']={31,1,2,4,8,8,8},
        ['8']={14,17,17,14,17,17,14}, ['9']={14,17,17,15,1,1,14},
        [':']={0,4,4,0,4,4,0}, ['-']={0,0,0,31,0,0,0},
        ['/']={1,2,2,4,8,8,16}, ['.']={0,0,0,0,0,12,12},
        ['+']={0,4,4,31,4,4,0}, ['>']={16,8,4,2,4,8,16},
        ['<']={1,2,4,8,4,2,1}, ['(']={2,4,8,8,8,4,2},
        [')']={8,4,2,2,2,4,8}, ['!']={4,4,4,4,4,0,4},
        ['_']={0,0,0,0,0,0,31}
    };
    unsigned char value = (unsigned char)toupper((unsigned char)ch);
    if (value >= sizeof font / sizeof font[0]) return NULL;
    return font[value];
}

static void set_color(SDL_Renderer *renderer, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

static void fill_rect(SDL_Renderer *renderer, int x, int y, int w, int h,
                      SDL_Color color)
{
    SDL_Rect rect = {x, y, w, h};
    set_color(renderer, color);
    SDL_RenderFillRect(renderer, &rect);
}

static void draw_text(SDL_Renderer *renderer, int x, int y, const char *text,
                      unsigned scale, SDL_Color color)
{
    set_color(renderer, color);
    for (; *text; text++) {
        const uint8_t *glyph = font_glyph(*text);
        if (*text == ' ') {
            x += (int)(6u * scale);
            continue;
        }
        if (glyph) {
            for (unsigned row = 0; row < 7; row++) {
                for (unsigned col = 0; col < 5; col++) {
                    if (glyph[row] & (1u << (4u - col))) {
                        SDL_Rect pixel = {
                            x + (int)(col * scale),
                            y + (int)(row * scale),
                            (int)scale, (int)scale
                        };
                        SDL_RenderFillRect(renderer, &pixel);
                    }
                }
            }
        }
        x += (int)(6u * scale);
    }
}

static void draw_centered(SDL_Renderer *renderer, int y, const char *text,
                          unsigned scale, SDL_Color color)
{
    size_t length = strlen(text);
    int width = (int)(length * 6u * scale - scale);
    draw_text(renderer, (MENU_WIDTH - width) / 2, y, text, scale, color);
}

static MenuSlotView query_slot(SaveStoreSlot slot)
{
    SaveStoreInfo info;
    SaveStoreResult result = save_store_get_info(slot, &info);
    MenuSlotView view;

    view.selectable = 0;
    view.can_delete = 0;
    view.generation = 0;
    view.state = MENU_SLOT_ERROR;
    view.label = "ERRO DE LEITURA";
    view.color = (SDL_Color){235, 115, 105, 255};

    if (result == SAVE_STORE_EMPTY) {
        view.state = MENU_SLOT_EMPTY;
        view.label = "SLOT VAZIO - NOVO JOGO";
        view.color = (SDL_Color){135, 190, 210, 255};
        view.selectable = 1;
    } else if (result == SAVE_STORE_OK) {
        if (info.payload_size != SAVE_COMPAT_FLASH_SIZE) {
            view.can_delete = 1;
            view.generation = info.generation;
            view.state = MENU_SLOT_INCOMPATIBLE;
            view.label = "FORMATO INCOMPATIVEL";
            view.color = (SDL_Color){235, 155, 90, 255};
        } else if (info.recovered_from_backup) {
            view.can_delete = 1;
            view.generation = info.generation;
            view.state = MENU_SLOT_RECOVERABLE;
            view.label = "BACKUP DE RECUPERACAO";
            view.color = (SDL_Color){245, 196, 92, 255};
            view.selectable = 1;
        } else {
            view.can_delete = 1;
            view.generation = info.generation;
            view.state = MENU_SLOT_READY;
            view.label = "DADOS SALVOS";
            view.color = (SDL_Color){123, 208, 160, 255};
            view.selectable = 1;
        }
    } else if (result == SAVE_STORE_CORRUPT) {
        view.can_delete = 1;
        view.state = MENU_SLOT_CORRUPT;
        view.label = "DADOS CORROMPIDOS";
        view.color = (SDL_Color){235, 105, 105, 255};
    }
    return view;
}

static int autosave_restorable(void)
{
    SaveStoreInfo info;
    return save_store_get_info(SAVE_STORE_AUTOSAVE, &info) == SAVE_STORE_OK &&
           info.payload_size == SAVE_COMPAT_FLASH_SIZE;
}

static const char *autosave_status(void)
{
    SaveStoreInfo info;
    SaveStoreResult result = save_store_get_info(SAVE_STORE_AUTOSAVE, &info);
    if (result == SAVE_STORE_EMPTY) return "AINDA NAO EXISTE";
    if (result == SAVE_STORE_CORRUPT) return "DADOS CORROMPIDOS";
    if (result != SAVE_STORE_OK) return "ERRO DE LEITURA";
    if (info.payload_size != SAVE_COMPAT_FLASH_SIZE) return "FORMATO INCOMPATIVEL";
    if (info.recovered_from_backup) return "BACKUP DISPONIVEL";
    return "DADOS SALVOS";
}

static void draw_slot(SDL_Renderer *renderer, unsigned index, int selected,
                      const MenuSlotView *view)
{
    int y = SLOT_TOP + (int)index * (SLOT_H + SLOT_GAP);
    SDL_Color background = selected
        ? (SDL_Color){249, 245, 229, 255}
        : (SDL_Color){226, 237, 244, 255};
    SDL_Color border = selected
        ? (SDL_Color){192, 150, 76, 255}
        : (SDL_Color){123, 157, 178, 255};
    SDL_Color heading = {29, 57, 77, 255};
    char generation[24];

    fill_rect(renderer, SLOT_X, y, SLOT_W, SLOT_H, background);
    fill_rect(renderer, SLOT_X, y, SLOT_W, 2, border);
    fill_rect(renderer, SLOT_X, y + SLOT_H - 2, SLOT_W, 2, border);
    fill_rect(renderer, SLOT_X, y, 2, SLOT_H, border);
    fill_rect(renderer, SLOT_X + SLOT_W - 2, y, 2, SLOT_H, border);
    fill_rect(renderer, SLOT_X + 8, y + 8, 26, 26,
              selected ? (SDL_Color){72, 116, 145, 255}
                       : (SDL_Color){120, 158, 180, 255});
    draw_text(renderer, SLOT_X + 13, y + 15,
              index == 0 ? "1" : index == 1 ? "2" : index == 2 ? "3" : "4",
              2, (SDL_Color){245, 248, 249, 255});

    draw_text(renderer, SLOT_X + 43, y + 7,
              index == 0 ? "MANUAL SLOT 01" : index == 1 ? "MANUAL SLOT 02" :
              index == 2 ? "MANUAL SLOT 03" : "MANUAL SLOT 04", 1, heading);
    draw_text(renderer, SLOT_X + 43, y + 25, view->label, 1, view->color);
    if (view->generation) {
        snprintf(generation, sizeof generation, "GEN %06lu",
                 (unsigned long)(view->generation % 1000000u));
        draw_text(renderer, SLOT_X + 161, y + 25, generation, 1,
                  (SDL_Color){83, 108, 126, 255});
    }
    if (selected) {
        draw_text(renderer, SLOT_X + SLOT_W - 18, y + 8, ">", 1,
                  (SDL_Color){174, 127, 48, 255});
    }
}

static void draw_menu(SDL_Renderer *renderer, const MenuSlotView views[SLOT_COUNT],
                      const char *autosave, unsigned selected, int manage_mode,
                      int confirm_delete, int confirm_restore, const char *message)
{
    SDL_Color white = {233, 242, 247, 255};
    SDL_Color muted = {80, 107, 126, 255};
    SDL_Color gold = {194, 154, 76, 255};
    SDL_Color dark = {22, 47, 67, 255};

    fill_rect(renderer, 0, 0, MENU_WIDTH, MENU_HEIGHT,
              (SDL_Color){17, 40, 59, 255});
    fill_rect(renderer, 4, 4, 248, 376, (SDL_Color){46, 82, 106, 255});
    fill_rect(renderer, 7, 7, 242, 370, (SDL_Color){232, 240, 245, 255});
    fill_rect(renderer, 10, 10, 236, 364, (SDL_Color){215, 230, 239, 255});

    /* Cabeçalho, marca e navegação de nível superior. */
    fill_rect(renderer, 12, 12, 232, 65, dark);
    fill_rect(renderer, 12, 12, 232, 2, gold);
    draw_centered(renderer, 20, "PLATINUM", 2, white);
    draw_centered(renderer, 39, "RESURRECTION", 1, (SDL_Color){143, 183, 205, 255});
    draw_text(renderer, 22, 57, "SAVE CENTER", 1, gold);

    fill_rect(renderer, 132, 55, 104, 17,
              manage_mode ? (SDL_Color){72, 111, 137, 255}
                          : (SDL_Color){239, 244, 247, 255});
    draw_text(renderer, 139, 60, manage_mode ? "MANAGE" : "CONTINUE", 1,
              manage_mode ? white : (SDL_Color){34, 64, 83, 255});

    for (unsigned i = 0; i < SLOT_COUNT; i++)
        draw_slot(renderer, i, i == selected, &views[i]);

    fill_rect(renderer, 12, 303, 232, 35, (SDL_Color){228, 238, 244, 255});
    fill_rect(renderer, 12, 303, 232, 1, gold);
    draw_text(renderer, 21, 311, "AUTOSAVE", 1, gold);
    draw_text(renderer, 91, 311, autosave, 1, muted);
    draw_text(renderer, 21, 325, "SEPARATE FROM MANUAL SLOTS", 1, muted);

    if (confirm_delete || confirm_restore) {
        fill_rect(renderer, 25, 142, 206, 92, (SDL_Color){24, 51, 72, 255});
        fill_rect(renderer, 28, 145, 200, 86, (SDL_Color){238, 243, 246, 255});
        fill_rect(renderer, 28, 145, 200, 2, gold);
        draw_centered(renderer, 157,
                      confirm_restore ? "RESTORE AUTOSAVE?" : "DELETE MANUAL SLOT?", 1,
                      (SDL_Color){36, 63, 82, 255});
        draw_centered(renderer, 174,
                      confirm_restore
                          ? (selected == 0 ? "OVERWRITE SLOT 01" :
                             selected == 1 ? "OVERWRITE SLOT 02" :
                             selected == 2 ? "OVERWRITE SLOT 03" : "OVERWRITE SLOT 04")
                          : (selected == 0 ? "SLOT 01" : selected == 1 ? "SLOT 02" :
                             selected == 2 ? "SLOT 03" : "SLOT 04"),
                      confirm_restore ? 1u : 2u, gold);
        draw_centered(renderer, 204, "ENTER / A: CONFIRM", 1, muted);
        draw_centered(renderer, 217, "ESC / B: CANCEL", 1, muted);
    } else {
        if (message && message[0]) {
            draw_centered(renderer, 345, message, 1,
                          (SDL_Color){154, 62, 53, 255});
        } else if (manage_mode) {
            draw_centered(renderer, 345, "DEL / X: DELETE SELECTED SLOT", 1, muted);
        } else {
            draw_centered(renderer, 345, "ARROWS / W S: SELECT SLOT", 1, muted);
        }
        if (manage_mode) {
            draw_centered(renderer, 359, "R / RB: RESTORE AUTOSAVE", 1, muted);
            draw_centered(renderer, 373, "TAB: BACK | ESC/B: EXIT", 1,
                          (SDL_Color){35, 67, 87, 255});
        } else {
            draw_centered(renderer, 359, "ENTER / A: LOAD SELECTED SLOT", 1,
                          (SDL_Color){35, 67, 87, 255});
            draw_centered(renderer, 373, "ESC / B: EXIT", 1, muted);
        }
    }
    SDL_RenderPresent(renderer);
}

static unsigned move_selection(unsigned selected, int direction)
{
    return (selected + SLOT_COUNT + (direction > 0 ? 1u : SLOT_COUNT - 1u)) % SLOT_COUNT;
}

int save_menu_run(SDL_Renderer *renderer, unsigned initial_slot,
                  unsigned *selected_slot)
{
    MenuSlotView views[SLOT_COUNT];
    const char *auto_status;
    unsigned selected;
    int manage_mode = 0;
    int confirm_delete = 0;
    int confirm_restore = 0;
    int can_restore_autosave;
    char message[48] = "";

    if (!renderer || !selected_slot || initial_slot < 1 || initial_slot > SLOT_COUNT)
        return 0;

    for (unsigned i = 0; i < SLOT_COUNT; i++)
        views[i] = query_slot((SaveStoreSlot)i);
    auto_status = autosave_status();
    can_restore_autosave = autosave_restorable();
    selected = initial_slot - 1u;

    for (;;) {
        SDL_Event event;
        draw_menu(renderer, views, auto_status, selected,
                  manage_mode, confirm_delete, confirm_restore, message);
        if (message[0]) message[0] = '\0';

        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_QUIT:
                return 0;
            case SDL_KEYDOWN:
                if (event.key.repeat) break;
                if (confirm_delete || confirm_restore) {
                    SDL_Keycode key = event.key.keysym.sym;
                    if (key == SDLK_RETURN || key == SDLK_KP_ENTER ||
                        key == SDLK_y || key == SDLK_SPACE) {
                        if (confirm_restore) {
                            SaveCompatResult result =
                                save_compat_restore_autosave((SaveStoreSlot)selected);
                            if (result == SAVE_COMPAT_OK) {
                                views[selected] = query_slot((SaveStoreSlot)selected);
                                snprintf(message, sizeof message, "AUTOSAVE RESTAURADO");
                            } else {
                                snprintf(message, sizeof message, "FALHA AO RESTAURAR");
                            }
                            confirm_restore = 0;
                        } else {
                            SaveStoreResult result =
                                save_store_delete((SaveStoreSlot)selected);
                            if (result == SAVE_STORE_OK) {
                                views[selected] = query_slot((SaveStoreSlot)selected);
                                snprintf(message, sizeof message, "SLOT EXCLUIDO");
                            } else {
                                snprintf(message, sizeof message, "FALHA AO EXCLUIR");
                            }
                            confirm_delete = 0;
                        }
                    } else if (key == SDLK_ESCAPE || key == SDLK_n ||
                               key == SDLK_BACKSPACE) {
                        confirm_delete = 0;
                        confirm_restore = 0;
                        snprintf(message, sizeof message, "ACAO CANCELADA");
                    }
                    break;
                }

                switch (event.key.keysym.sym) {
                case SDLK_UP: case SDLK_w:
                    selected = move_selection(selected, -1);
                    break;
                case SDLK_DOWN: case SDLK_s:
                    selected = move_selection(selected, 1);
                    break;
                case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4:
                    selected = (unsigned)(event.key.keysym.sym - SDLK_1);
                    break;
                case SDLK_TAB:
                    manage_mode = !manage_mode;
                    snprintf(message, sizeof message,
                             manage_mode ? "GERENCIAMENTO DE SLOTS" : "CONTINUAR JOGO");
                    break;
                case SDLK_DELETE: case SDLK_d:
                    if (!manage_mode) {
                        snprintf(message, sizeof message, "ABRA GERENCIAR PARA APAGAR");
                    } else if (views[selected].can_delete) {
                        confirm_delete = 1;
                    } else {
                        snprintf(message, sizeof message, "SLOT SEM DADOS APAGAVEIS");
                    }
                    break;
                case SDLK_r:
                    if (!manage_mode) {
                        snprintf(message, sizeof message, "ABRA GERENCIAR PARA RESTAURAR");
                    } else if (can_restore_autosave) {
                        confirm_restore = 1;
                    } else {
                        snprintf(message, sizeof message, "AUTOSAVE INDISPONIVEL");
                    }
                    break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
                    if (manage_mode) {
                        if (views[selected].can_delete) confirm_delete = 1;
                        else snprintf(message, sizeof message, "SLOT SEM DADOS APAGAVEIS");
                    } else if (views[selected].selectable) {
                        *selected_slot = selected + 1u;
                        return 1;
                    } else {
                        snprintf(message, sizeof message, "SLOT INDISPONIVEL");
                    }
                    break;
                case SDLK_ESCAPE:
                    if (manage_mode) {
                        manage_mode = 0;
                        snprintf(message, sizeof message, "VOLTANDO A CONTINUAR");
                    } else {
                        return 0;
                    }
                    break;
                default:
                    break;
                }
                break;
            case SDL_CONTROLLERBUTTONDOWN:
                if (confirm_delete || confirm_restore) {
                    if (event.cbutton.button == SDL_CONTROLLER_BUTTON_A ||
                        event.cbutton.button == SDL_CONTROLLER_BUTTON_Y) {
                        if (confirm_restore) {
                            SaveCompatResult result =
                                save_compat_restore_autosave((SaveStoreSlot)selected);
                            if (result == SAVE_COMPAT_OK) {
                                views[selected] = query_slot((SaveStoreSlot)selected);
                                snprintf(message, sizeof message, "AUTOSAVE RESTAURADO");
                            } else {
                                snprintf(message, sizeof message, "FALHA AO RESTAURAR");
                            }
                            confirm_restore = 0;
                        } else {
                            SaveStoreResult result =
                                save_store_delete((SaveStoreSlot)selected);
                            if (result == SAVE_STORE_OK) {
                                views[selected] = query_slot((SaveStoreSlot)selected);
                                snprintf(message, sizeof message, "SLOT EXCLUIDO");
                            } else {
                                snprintf(message, sizeof message, "FALHA AO EXCLUIR");
                            }
                            confirm_delete = 0;
                        }
                    } else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_B) {
                        confirm_delete = 0;
                        confirm_restore = 0;
                        snprintf(message, sizeof message, "ACAO CANCELADA");
                    }
                    break;
                }
                switch (event.cbutton.button) {
                case SDL_CONTROLLER_BUTTON_DPAD_UP:
                    selected = move_selection(selected, -1);
                    break;
                case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                    selected = move_selection(selected, 1);
                    break;
                case SDL_CONTROLLER_BUTTON_A:
                    if (manage_mode) {
                        if (views[selected].can_delete) confirm_delete = 1;
                        else snprintf(message, sizeof message, "SLOT SEM DADOS APAGAVEIS");
                    } else if (views[selected].selectable) {
                        *selected_slot = selected + 1u;
                        return 1;
                    } else {
                        snprintf(message, sizeof message, "SLOT INDISPONIVEL");
                    }
                    break;
                case SDL_CONTROLLER_BUTTON_X:
                    if (manage_mode && views[selected].can_delete) confirm_delete = 1;
                    break;
                case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
                    if (manage_mode && can_restore_autosave) confirm_restore = 1;
                    else if (manage_mode)
                        snprintf(message, sizeof message, "AUTOSAVE INDISPONIVEL");
                    break;
                case SDL_CONTROLLER_BUTTON_Y:
                    manage_mode = !manage_mode;
                    break;
                case SDL_CONTROLLER_BUTTON_B:
                    if (manage_mode) manage_mode = 0;
                    else return 0;
                    break;
                default:
                    break;
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (!manage_mode && !confirm_delete &&
                    event.button.button == SDL_BUTTON_LEFT) {
                    int y = event.button.y;
                    if (event.button.x >= SLOT_X && event.button.x < SLOT_X + SLOT_W &&
                        y >= SLOT_TOP && y < SLOT_TOP + SLOT_COUNT * (SLOT_H + SLOT_GAP)) {
                        unsigned row = (unsigned)(y - SLOT_TOP) / (SLOT_H + SLOT_GAP);
                        if (row < SLOT_COUNT) {
                            selected = row;
                            if (views[selected].selectable) {
                                *selected_slot = selected + 1u;
                                return 1;
                            }
                            snprintf(message, sizeof message, "SLOT INDISPONIVEL");
                        }
                    }
                }
                break;
            default:
                break;
            }
        }
        SDL_Delay(16);
    }
}
