/*
 * Substituição visual nativa do menu de pausa de Pokémon Platinum.
 *
 * A lógica de seleção, desbloqueios e callbacks continua sendo executada
 * pela rotina original StartMenu_Main. Este módulo lê a lista e o cursor
 * atuais do jogo e redesenha somente a janela/ícones do menu sobre a tela
 * inferior, mantendo sincronizados os comandos A/B e o direcional do DS.
 *
 * Layout ARM32 validado a partir de FieldTask, StartMenu, Window e Menu:
 * FieldTask.env = +0x0C; StartMenu.menu = +0x20; cursor/state = +0x28/+0x2A;
 * StartMenu.options = +0x30; MenuTemplate.ySize = +0x0A; Menu.cursorPos = +0x15.
 */
#include "native_menu.h"

#include <stddef.h>
#include <string.h>

#include "rt.h"
#include "save_store.h"
#include "save_compat.h"

#define MAIN_RAM_START 0x02000000u
#define MAIN_RAM_END   0x02400000u
#define FIELD_TASK_ENV_OFFSET 0x0Cu
#define START_MENU_MENU_OFFSET 0x20u
#define START_MENU_CURSOR_OFFSET 0x28u
#define START_MENU_STATE_OFFSET 0x2Au
#define START_MENU_OPTIONS_OFFSET 0x30u
#define MENU_TEMPLATE_COUNT_OFFSET 0x0Au
#define MENU_CURSOR_OFFSET 0x15u
#define START_MENU_SELECT_STATE 1u
#define MAX_OPTIONS 7u
#define DS_WIDTH 256u
#define DS_HEIGHT 192u
#define WINDOW_X 158
#define WINDOW_Y 6
#define WINDOW_WIDTH 96
#define ROW_HEIGHT 24
#define MAX_STANDARD_OPTIONS 16u
#define MAX_STANDARD_LABEL 24u
#define MAX_LIST_MENU_VISIBLE 24u
#define MAX_LIST_MENU_LABEL 40u
#define LIST_MENU_STRUCT_SIZE 0x30u
#define LIST_MENU_CHOICES_OFFSET 0x00u
#define LIST_MENU_WINDOW_OFFSET 0x0Cu
#define LIST_MENU_COUNT_OFFSET 0x10u
#define LIST_MENU_MAX_DISPLAY_OFFSET 0x12u
#define LIST_MENU_HEADER_X_OFFSET 0x14u
#define LIST_MENU_TEXT_X_OFFSET 0x15u
#define LIST_MENU_CURSOR_X_OFFSET 0x16u
#define LIST_MENU_Y_OFFSET 0x17u
#define LIST_MENU_LINE_SETTINGS_OFFSET 0x19u
#define LIST_MENU_LIST_POS_OFFSET 0x2Cu
#define LIST_MENU_CURSOR_POS_OFFSET 0x2Eu
#define LIST_MENU_HEADER_INDEX 0xFFFFFFFDu
#define LIST_MENU_CANCEL_INDEX 0xFFFFFFFEu
#define BAG_CONTROLLER_CONTEXT_OFFSET 0xC4u
#define BAG_CONTEXT_POCKET_STRIDE 0x0Cu
#define BAG_CONTEXT_CURRENT_POCKET_OFFSET 0x64u
#define BAG_CONTEXT_MODE_OFFSET 0x65u
#define BAG_CONTEXT_SELECTED_ITEM_OFFSET 0x66u
#define BAG_CONTEXT_SIZE 0x78u
#define BAG_CONTEXT_POCKETS_OFFSET 0x04u
#define BAG_CONTEXT_POCKET_ITEMS_OFFSET 0x00u
#define BAG_CONTEXT_POCKET_TYPE_OFFSET 0x08u
#define BAG_CONTEXT_POCKET_COUNT_OFFSET 0x09u
#define BAG_LIST_PARENT_OFFSET 0x1Cu
#define MENU_CHOICES_OFFSET 0x00u
#define MENU_WINDOW_OFFSET 0x04u
#define MENU_COLUMNS_OFFSET 0x09u
#define MENU_ROWS_OFFSET 0x0Au
#define MENU_LINE_SPACING_OFFSET 0x0Bu
#define MENU_CURSOR_OFFSET 0x15u
#define MENU_WIDTH_OFFSET 0x16u
#define MENU_X_OFFSET 0x17u
#define MENU_Y_OFFSET 0x18u
#define MENU_LETTER_WIDTH_OFFSET 0x19u
#define MENU_LINE_HEIGHT_OFFSET 0x1Au
#define WINDOW_LAYER_OFFSET 0x04u
#define WINDOW_LEFT_OFFSET 0x05u
#define WINDOW_TOP_OFFSET 0x06u
#define WINDOW_WIDTH_OFFSET 0x07u
#define WINDOW_HEIGHT_OFFSET 0x08u
#define STRING_HEADER_SIZE 8u
#define STRING_MAGIC 0xB6F8D2ECu
#define CHAR_EOS 0xFFFEu
#define CHAR_CR 0xE000u

typedef struct { uint8_t r, g, b; } Color;

typedef struct {
    unsigned count;
    unsigned cursor;
    unsigned columns;
    unsigned rows;
    unsigned screen;
    int x, y, width, height;
    int text_x, text_y;
    unsigned line_height;
    unsigned line_spacing;
    unsigned column_step;
    int suppress_cursor;
    char labels[MAX_STANDARD_OPTIONS][MAX_STANDARD_LABEL];
} StandardMenu;

typedef struct {
    unsigned count, max_display, list_pos, cursor_pos, screen;
    unsigned row_height, y_offset, header_x, text_x, cursor_x, line_spacing;
    int x, y, width, height;
    char labels[MAX_LIST_MENU_VISIBLE][MAX_LIST_MENU_LABEL];
    uint8_t headers[MAX_LIST_MENU_VISIBLE];
    uint8_t has_item[MAX_LIST_MENU_VISIBLE];
    uint8_t pocket_type;
    uint8_t accessible_pocket_count;
    uint8_t accessible_pocket_types[8];
    uint16_t item_ids[MAX_LIST_MENU_VISIBLE];
    uint16_t quantities[MAX_LIST_MENU_VISIBLE];
    uint32_t controller;
    uint32_t bag_context;
    uint32_t pocket_items;
    uint16_t selected_item;
    uint16_t selected_quantity;
    unsigned pocket_size;
    unsigned occupied_count;
    uint8_t is_bag;
} ListMenuVisual;

static uint32_t start_menu_entry;
static uint32_t menu_process_input_entry;
static uint32_t menu_process_input_sound_entry;
static uint32_t list_menu_process_input_entry;
static uint8_t option_ids[MAX_OPTIONS];
static unsigned option_count;
static unsigned cursor_position;
static uint64_t frame_number;
static uint64_t last_seen_frame;
static int visible;
static StandardMenu standard_menu;
static uint64_t standard_last_seen_frame;
static ListMenuVisual list_menu;
static uint64_t list_menu_last_seen_frame;
static uint32_t field_entry;
static uint32_t item_table;
static uint64_t field_last_seen_frame;
static int field_seen, field_child;

static int ram_range(uint32_t address, unsigned size)
{
    return address >= MAIN_RAM_START && address <= MAIN_RAM_END &&
           size <= MAIN_RAM_END - address;
}

void plat_native_menu_init(uint32_t entry, uint32_t menu_process_entry,
                           uint32_t menu_process_sound_entry,
                           uint32_t list_menu_process_entry)
{
    start_menu_entry = entry;
    menu_process_input_entry = menu_process_entry;
    menu_process_input_sound_entry = menu_process_sound_entry;
    list_menu_process_input_entry = list_menu_process_entry;
    option_count = 0;
    cursor_position = 0;
    frame_number = 0;
    last_seen_frame = 0;
    visible = 0;
    memset(&standard_menu, 0, sizeof standard_menu);
    standard_last_seen_frame = 0;
    memset(&list_menu, 0, sizeof list_menu);
    list_menu_last_seen_frame = 0;
}


/* Códigos de tools/msgenc/charmap.txt (pret/pokeplatinum). */
char plat_decode_char(uint16_t code)
{
    if (code >= 0x121u && code <= 0x12Au) return (char)('0' + (code - 0x121u));
    if (code >= 0x12Bu && code <= 0x144u) return (char)('A' + (code - 0x12Bu));
    if (code >= 0x145u && code <= 0x15Eu) return (char)('a' + (code - 0x145u));
    switch (code) {
    case 0x188u: return 'e';   /* é */
    case 0x1ABu: return '!';
    case 0x1ACu: return '?';
    case 0x1ADu: return ',';
    case 0x1AEu: return '.';
    case 0x1B1u: return '/';
    case 0x1B2u: case 0x1B3u: return '\'';
    case 0x1B9u: return '(';
    case 0x1BAu: return ')';
    case 0x1BDu: return '+';
    case 0x1BEu: return '-';
    case 0x1C1u: return '=';
    case 0x1C2u: return '&';
    case 0x1C4u: return ':';
    case 0x1C5u: return ';';
    default: return ' ';
    }
}


static int read_menu_string(uint32_t address, char *out, unsigned capacity)
{
    uint16_t max_size, size;
    unsigned i, written = 0;

    if (!out || capacity == 0 || !ram_range(address, STRING_HEADER_SIZE)) return 0;
    max_size = mem_r16(address);
    size = mem_r16(address + 2u);
    if (mem_r32(address + 4u) != STRING_MAGIC ||
        max_size == 0 || max_size > 256u || size >= max_size ||
        !ram_range(address, STRING_HEADER_SIZE + ((unsigned)size + 1u) * 2u))
        return 0;

    for (i = 0; i < size && written + 1u < capacity; i++) {
        uint16_t code = mem_r16(address + STRING_HEADER_SIZE + i * 2u);
        char ch;
        if (code == CHAR_EOS) break;
        ch = plat_decode_char(code);
        if (ch != ' ' || (written != 0 && out[written - 1u] != ' ')) {
            out[written++] = ch;
        }
    }
    while (written && out[written - 1u] == ' ') written--;
    out[written] = '\0';
    return 1;
}

static int standard_menu_is_active(void)
{
    return standard_menu.count != 0 &&
           frame_number - standard_last_seen_frame <= 1u;
}

static int list_menu_is_active(void)
{
    return list_menu.count != 0 &&
           frame_number - list_menu_last_seen_frame <= 1u;
}

static void observe_list_menu(uint32_t address)
{
    ListMenuVisual next;
    uint32_t choices, window;
    unsigned count, max_display, list_pos, cursor_pos;
    unsigned layer, left, top, width, height;
    unsigned row_height, y_offset, line_settings;
    uint32_t controller, bag_context, pocket_items;
    unsigned pocket_index = 0, pocket_type = 0, pocket_size = 0;

    memset(&next, 0, sizeof next);
    if (!ram_range(address, LIST_MENU_STRUCT_SIZE)) goto invalid;

    choices = mem_r32(address + LIST_MENU_CHOICES_OFFSET);
    window = mem_r32(address + LIST_MENU_WINDOW_OFFSET);
    count = mem_r16(address + LIST_MENU_COUNT_OFFSET);
    max_display = mem_r16(address + LIST_MENU_MAX_DISPLAY_OFFSET);
    list_pos = mem_r16(address + LIST_MENU_LIST_POS_OFFSET);
    cursor_pos = mem_r16(address + LIST_MENU_CURSOR_POS_OFFSET);

    if (count == 0u || count > 512u || max_display == 0u ||
        max_display > MAX_LIST_MENU_VISIBLE || max_display > count ||
        list_pos > count - max_display || cursor_pos >= max_display ||
        !ram_range(choices, count * 8u) || !ram_range(window, 16u))
        goto invalid;

    layer = mem_r8(window + WINDOW_LAYER_OFFSET);
    left = mem_r8(window + WINDOW_LEFT_OFFSET);
    top = mem_r8(window + WINDOW_TOP_OFFSET);
    width = mem_r8(window + WINDOW_WIDTH_OFFSET);
    height = mem_r8(window + WINDOW_HEIGHT_OFFSET);
    if (layer >= 8u || width < 2u || height < 2u ||
        width > 32u || height > 32u ||
        left + width > 32u || top + height > 32u)
        goto invalid;

    y_offset = mem_r8(address + LIST_MENU_Y_OFFSET) & 0x0Fu;
    line_settings = mem_r16(address + LIST_MENU_LINE_SETTINGS_OFFSET);
    row_height = (height * 8u - y_offset) / max_display;
    if (row_height > 32u) row_height = 16u;   /* lista menor que a janela */
    if (row_height < 7u) goto invalid;

    next.count = count;
    next.max_display = max_display;
    next.list_pos = list_pos;
    next.cursor_pos = cursor_pos;
    next.screen = layer < 4u ? 0u : 1u;
    next.row_height = row_height;
    next.y_offset = y_offset;
    next.header_x = mem_r8(address + LIST_MENU_HEADER_X_OFFSET);
    next.text_x = mem_r8(address + LIST_MENU_TEXT_X_OFFSET);
    next.cursor_x = mem_r8(address + LIST_MENU_CURSOR_X_OFFSET);
    next.line_spacing = (line_settings >> 3) & 0x0Fu;
    next.x = (int)left * 8;
    next.y = (int)top * 8;
    next.width = (int)width * 8;
    next.height = (int)height * 8;

    /*
     * BagApplication passes BagController as ListMenuTemplate.parent.
     * Validate the controller/context chain and the pocket's live entry count
     * before treating an otherwise generic ListMenu as the field bag.
     */
    controller = mem_r32(address + BAG_LIST_PARENT_OFFSET);
    if (ram_range(controller, BAG_CONTROLLER_CONTEXT_OFFSET + 4u)) {
        bag_context = mem_r32(controller + BAG_CONTROLLER_CONTEXT_OFFSET);
        if (ram_range(bag_context, BAG_CONTEXT_SIZE)) {
            pocket_index = mem_r8(bag_context + BAG_CONTEXT_CURRENT_POCKET_OFFSET);
            if (pocket_index < 8u) {
                uint32_t pocket = bag_context + BAG_CONTEXT_POCKETS_OFFSET + pocket_index * BAG_CONTEXT_POCKET_STRIDE;
                pocket_items = mem_r32(pocket + BAG_CONTEXT_POCKET_ITEMS_OFFSET);
                pocket_type = mem_r8(pocket + BAG_CONTEXT_POCKET_TYPE_OFFSET);
                if (pocket_type < 8u &&
                    mem_r8(bag_context + BAG_CONTEXT_MODE_OFFSET) <= 5u &&
                    mem_r8(pocket + BAG_CONTEXT_POCKET_COUNT_OFFSET) == count &&
                    ram_range(pocket_items, 4u)) {
                    static const uint16_t pocket_sizes[8] = {
                        165u, 40u, 15u, 100u, 64u, 12u, 30u, 50u
                    };
                    pocket_size = pocket_sizes[pocket_type];
                    if (ram_range(pocket_items, pocket_size * 4u)) {
                        next.is_bag = 1u;
                        next.controller = controller;
                        next.bag_context = bag_context;
                        next.pocket_items = pocket_items;
                        next.pocket_type = (uint8_t)pocket_type;
                        next.pocket_size = pocket_size;
                        for (unsigned p = 0; p < 8u; p++) {
                            uint32_t pocket_entry = bag_context + BAG_CONTEXT_POCKETS_OFFSET + p * BAG_CONTEXT_POCKET_STRIDE;
                            uint32_t items = mem_r32(pocket_entry + BAG_CONTEXT_POCKET_ITEMS_OFFSET);
                            unsigned type = mem_r8(pocket_entry + BAG_CONTEXT_POCKET_TYPE_OFFSET);
                            if (items != 0u && type < 8u &&
                                ram_range(items, 4u) &&
                                next.accessible_pocket_count < 8u) {
                                next.accessible_pocket_types[next.accessible_pocket_count++] =
                                    (uint8_t)type;
                            }
                        }
                        for (unsigned slot = 0; slot < pocket_size; slot++) {
                            uint32_t item_slot = pocket_items + slot * 4u;
                            if (mem_r16(item_slot) != 0u && mem_r16(item_slot + 2u) != 0u)
                                next.occupied_count++;
                        }
                    }
                }
            }
        }
    }

    for (unsigned i = 0; i < max_display; i++) {
        uint32_t choice = choices + (list_pos + i) * 8u;
        uint32_t string = mem_r32(choice);
        uint32_t selection = mem_r32(choice + 4u);
        next.headers[i] = selection == LIST_MENU_HEADER_INDEX;
        next.labels[i][0] = '\0';
        if (string != 0u && string != 0xFFFFFFFFu &&
            !read_menu_string(string, next.labels[i], MAX_LIST_MENU_LABEL))
            goto invalid;

        if (next.is_bag && selection < next.pocket_size) {
            uint32_t item_slot = next.pocket_items + selection * 4u;
            next.item_ids[i] = mem_r16(item_slot);
            next.quantities[i] = mem_r16(item_slot + 2u);
            next.has_item[i] = next.item_ids[i] != 0u && next.quantities[i] != 0u;
        }
    }

    if (next.is_bag && cursor_pos < max_display &&
        next.has_item[cursor_pos]) {
        next.selected_item = next.item_ids[cursor_pos];
        next.selected_quantity = next.quantities[cursor_pos];
    }

    list_menu = next;
    list_menu_last_seen_frame = frame_number;
    memset(&standard_menu, 0, sizeof standard_menu);
    return;

invalid:
    memset(&list_menu, 0, sizeof list_menu);
}

static void observe_standard_menu(uint32_t address)
{
    StandardMenu next;
    uint32_t choices, window;
    unsigned columns, rows, count;
    unsigned layer, left, top, width, height;
    unsigned i;
    unsigned attributes;

    memset(&next, 0, sizeof next);
    if (!ram_range(address, 0x20u)) goto invalid;

    choices = mem_r32(address + MENU_CHOICES_OFFSET);
    window = mem_r32(address + MENU_WINDOW_OFFSET);
    columns = mem_r8(address + MENU_COLUMNS_OFFSET);
    rows = mem_r8(address + MENU_ROWS_OFFSET);
    count = columns * rows;
    if (columns == 0 || rows == 0 || count == 0 ||
        count > MAX_STANDARD_OPTIONS || !ram_range(choices, count * 8u) ||
        !ram_range(window, 16u))
        goto invalid;

    layer = mem_r8(window + WINDOW_LAYER_OFFSET);
    left = mem_r8(window + WINDOW_LEFT_OFFSET);
    top = mem_r8(window + WINDOW_TOP_OFFSET);
    width = mem_r8(window + WINDOW_WIDTH_OFFSET);
    height = mem_r8(window + WINDOW_HEIGHT_OFFSET);
    if (layer >= 8u || width < 2u || height < 2u ||
        width > 32u || height > 32u ||
        left + width > 32u || top + height > 32u)
        goto invalid;

    next.count = count;
    next.cursor = mem_r8(address + MENU_CURSOR_OFFSET);
    if (next.cursor >= count) goto invalid;
    next.columns = columns;
    next.rows = rows;
    next.screen = layer < 4u ? 0u : 1u;
    next.x = (int)left * 8;
    next.y = (int)top * 8;
    next.width = (int)width * 8;
    next.height = (int)height * 8;
    next.text_x = (int)mem_r8(address + MENU_X_OFFSET);
    next.text_y = (int)mem_r8(address + MENU_Y_OFFSET);
    next.line_height = mem_r8(address + MENU_LINE_HEIGHT_OFFSET);
    if (next.line_height < 7u || next.line_height > 32u) next.line_height = 16u;
    attributes = mem_r8(address + MENU_LINE_SPACING_OFFSET);
    next.line_spacing = attributes & 0x0Fu;
    next.column_step = (unsigned)mem_r8(address + MENU_WIDTH_OFFSET) +
                       2u * (unsigned)mem_r8(address + MENU_LETTER_WIDTH_OFFSET);
    if (next.column_step == 0u) next.column_step = (unsigned)next.width / columns;
    next.suppress_cursor = ((attributes >> 4) & 0x03u) != 0u;

    for (i = 0; i < count; i++) {
        uint32_t entry = mem_r32(choices + i * 8u);
        next.labels[i][0] = '\0';
        if (entry == 0u || entry == 0xFFFFFFFFu) continue;
        if (!read_menu_string(entry, next.labels[i], MAX_STANDARD_LABEL))
            goto invalid;
    }

    standard_menu = next;
    standard_last_seen_frame = frame_number;
    /* Generic action/confirmation menus are modal over the active list. */
    memset(&list_menu, 0, sizeof list_menu);
    return;

invalid:
    memset(&standard_menu, 0, sizeof standard_menu);
}

void plat_native_menu_set_item_table(uint32_t table)
{
    item_table = table;
}

int plat_native_menu_item_art(unsigned item, unsigned *icon, unsigned *palette)
{
    if (!item_table || item >= 468u || !ram_range(item_table + item * 8u, 8u))
        return 0;
    *icon = mem_r16(item_table + item * 8u + 2u);
    *palette = mem_r16(item_table + item * 8u + 4u);
    return *icon != 0u;
}

void plat_native_menu_set_field_entry(uint32_t field_process_entry)
{
    field_entry = field_process_entry;
    field_seen = 0;
}

/* FieldSystem.processManager = +0; FieldProcessManager.child = +4. */
static void observe_field(uint32_t field_system)
{
    uint32_t manager;

    if (!ram_range(field_system, 4u)) return;
    manager = mem_r32(field_system);
    if (!ram_range(manager, 8u)) return;
    field_child = mem_r32(manager + 4u) != 0u;
    field_seen = 1;
    field_last_seen_frame = frame_number;
}

int plat_native_menu_field_active(void)
{
    return field_seen && !field_child &&
           frame_number - field_last_seen_frame <= 3u;
}

void plat_native_menu_view(PlatView *view)
{
    static const char *const pause_labels[] = {
        "Pok\xe9" "dex", "Pok\xe9" "mon", "Bag", "Trainer Card", "Save",
        "Options", "Exit", "Chat", "Retire"
    };
    unsigned i;

    memset(view, 0, sizeof *view);
    if (visible && frame_number - last_seen_frame <= 1u) {
        view->kind = PLAT_VIEW_PAUSE;
        view->count = option_count;
        view->cursor = cursor_position;
        for (i = 0; i < option_count; i++) {
            view->options[i] = option_ids[i];
            view->labels[i] = pause_labels[option_ids[i]];
        }
    } else if (standard_menu_is_active()) {
        const StandardMenu *m = &standard_menu;
        view->kind = PLAT_VIEW_CHOICE;
        view->count = m->count;
        view->cursor = m->suppress_cursor ? m->count : m->cursor;
        view->columns = m->columns;
        view->rows = m->rows;
        view->screen = m->screen;
        view->x = m->x; view->y = m->y;
        view->width = m->width; view->height = m->height;
        for (i = 0; i < m->count; i++) view->labels[i] = m->labels[i];
    } else if (list_menu_is_active()) {
        const ListMenuVisual *m = &list_menu;
        view->kind = m->is_bag ? PLAT_VIEW_BAG : PLAT_VIEW_LIST;
        view->count = m->max_display;
        view->cursor = m->cursor_pos;
        view->screen = m->screen;
        view->x = m->x; view->y = m->y;
        view->width = m->width; view->height = m->height;
        for (i = 0; i < m->max_display; i++) {
            view->labels[i] = m->labels[i];
            view->headers[i] = m->headers[i];
            view->has_item[i] = m->has_item[i];
            view->item_ids[i] = m->item_ids[i];
            view->quantities[i] = m->quantities[i];
            if (m->has_item[i] && m->item_ids[i] < 468u &&
                ram_range(item_table + m->item_ids[i] * 8u, 8u)) {
                uint32_t entry = item_table + m->item_ids[i] * 8u;
                view->icon_member[i] = mem_r16(entry + 2u);
                view->palette_member[i] = mem_r16(entry + 4u);
            }
        }
        view->pocket = m->pocket_type;
        view->pocket_count = m->accessible_pocket_count;
        memcpy(view->pockets, m->accessible_pocket_types, sizeof view->pockets);
    }
}

void plat_native_menu_observe(uint32_t pc, uint32_t argument0)
{
    uint32_t start_menu, menu_object;
    unsigned count, cursor;

    if (field_entry && pc == field_entry) {
        observe_field(argument0);
        return;
    }

    if (start_menu_entry && pc == start_menu_entry) {
        if (!ram_range(argument0, FIELD_TASK_ENV_OFFSET + 4u)) {
            visible = 0;
            return;
        }

        start_menu = mem_r32(argument0 + FIELD_TASK_ENV_OFFSET);
        if (!ram_range(start_menu, START_MENU_OPTIONS_OFFSET + MAX_OPTIONS)) {
            visible = 0;
            return;
        }

        /* Só substitui a janela enquanto o jogo está no estado de seleção. */
        if (mem_r16(start_menu + START_MENU_STATE_OFFSET) != START_MENU_SELECT_STATE) {
            visible = 0;
            return;
        }

        menu_object = mem_r32(start_menu + START_MENU_MENU_OFFSET);
        if (!ram_range(menu_object, MENU_CURSOR_OFFSET + 1u)) {
            visible = 0;
            return;
        }

        count = mem_r8(menu_object + MENU_TEMPLATE_COUNT_OFFSET);
        cursor = mem_r8(menu_object + MENU_CURSOR_OFFSET);
        if (count == 0 || count > MAX_OPTIONS || cursor >= count) {
            visible = 0;
            return;
        }

        for (unsigned i = 0; i < count; i++) {
            uint8_t option = mem_r8(start_menu + START_MENU_OPTIONS_OFFSET + i);
            if (option > 8u) {
                visible = 0;
                return;
            }
            option_ids[i] = option;
        }

        option_count = count;
        cursor_position = cursor;
        last_seen_frame = frame_number;
        visible = 1;
        return;
    }

    if (list_menu_process_input_entry != 0u &&
        pc == list_menu_process_input_entry &&
        !(visible && frame_number - last_seen_frame <= 1u)) {
        observe_list_menu(argument0);
        return;
    }

    if ((pc == menu_process_input_entry ||
         pc == menu_process_input_sound_entry) &&
        (menu_process_input_entry != 0u || menu_process_input_sound_entry != 0u) &&
        !(visible && frame_number - last_seen_frame <= 1u)) {
        observe_standard_menu(argument0);
    }
}

int plat_native_menu_is_active(void)
{
    return (visible && frame_number - last_seen_frame <= 1u) ||
           standard_menu_is_active() || list_menu_is_active();
}

void plat_native_menu_advance_frame(void)
{
    frame_number++;
    if (frame_number - last_seen_frame > 1u) visible = 0;
    if (frame_number - standard_last_seen_frame > 1u)
        memset(&standard_menu, 0, sizeof standard_menu);
    if (frame_number - list_menu_last_seen_frame > 1u)
        memset(&list_menu, 0, sizeof list_menu);
}

int plat_native_menu_get_state(unsigned *count, unsigned *cursor,
                               uint8_t *options, unsigned capacity)
{
    if (!(visible && frame_number - last_seen_frame <= 1u) ||
        !count || !cursor ||
        (option_count && (!options || capacity < option_count)))
        return 0;
    *count = option_count;
    *cursor = cursor_position;
    if (option_count) memcpy(options, option_ids, option_count);
    return 1;
}

int plat_native_menu_get_list_state(unsigned *count, unsigned *max_display,
                                    unsigned *list_pos, unsigned *cursor_pos,
                                    unsigned *screen)
{
    if (!list_menu_is_active() || !count || !max_display ||
        !list_pos || !cursor_pos || !screen)
        return 0;
    *count = list_menu.count;
    *max_display = list_menu.max_display;
    *list_pos = list_menu.list_pos;
    *cursor_pos = list_menu.cursor_pos;
    *screen = list_menu.screen;
    return 1;
}

int plat_native_menu_get_bag_state(unsigned *pocket_type,
                                   unsigned *accessible_pockets,
                                   unsigned *occupied_items,
                                   unsigned *selected_item,
                                   unsigned *selected_quantity)
{
    if (!list_menu_is_active() || !list_menu.is_bag ||
        !pocket_type || !accessible_pockets || !occupied_items ||
        !selected_item || !selected_quantity)
        return 0;
    *pocket_type = list_menu.pocket_type;
    *accessible_pockets = list_menu.accessible_pocket_count;
    *occupied_items = list_menu.occupied_count;
    *selected_item = list_menu.selected_item;
    *selected_quantity = list_menu.selected_quantity;
    return 1;
}

static void fill_rect(uint8_t *rgba, unsigned width, unsigned height,
                      unsigned scale, int x, int y, int w, int h, Color color)
{
    int left = x * (int)scale;
    int top = y * (int)scale;
    int right = (x + w) * (int)scale;
    int bottom = (y + h) * (int)scale;

    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > (int)width) right = (int)width;
    if (bottom > (int)height) bottom = (int)height;
    if (left >= right || top >= bottom) return;

    for (int py = top; py < bottom; py++) {
        uint8_t *pixel = rgba + ((size_t)py * width + (unsigned)left) * 4u;
        for (int px = left; px < right; px++, pixel += 4u) {
            pixel[0] = color.r;
            pixel[1] = color.g;
            pixel[2] = color.b;
            pixel[3] = 255;
        }
    }
}

static void outline_rect(uint8_t *rgba, unsigned width, unsigned height,
                         unsigned scale, int x, int y, int w, int h,
                         Color color, int thickness)
{
    for (int i = 0; i < thickness; i++) {
        fill_rect(rgba, width, height, scale, x + i, y + i, w - 2 * i, 1, color);
        fill_rect(rgba, width, height, scale, x + i, y + h - 1 - i, w - 2 * i, 1, color);
        fill_rect(rgba, width, height, scale, x + i, y + i, 1, h - 2 * i, color);
        fill_rect(rgba, width, height, scale, x + w - 1 - i, y + i, 1, h - 2 * i, color);
    }
}

static const uint8_t *glyph(char letter)
{
    static const uint8_t alphabet[26][7] = {
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
        {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
        {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
        {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
        {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
        {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
        {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}
    };
    static const uint8_t digits[10][7] = {
        {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14}
    };
    if (letter >= 'a' && letter <= 'z') letter = (char)(letter - 'a' + 'A');
    if (letter >= '0' && letter <= '9') return digits[(unsigned)(letter - '0')];
    if (letter == '-') {
        static const uint8_t minus[7] = {0,0,0,31,0,0,0};
        return minus;
    }
    if (letter == '.') {
        static const uint8_t period[7] = {0,0,0,0,0,12,12};
        return period;
    }
    if (letter == '!') {
        static const uint8_t exclamation[7] = {4,4,4,4,4,0,4};
        return exclamation;
    }
    if (letter == '?') {
        static const uint8_t question[7] = {14,17,1,2,4,0,4};
        return question;
    }
    if (letter < 'A' || letter > 'Z') return NULL;
    return alphabet[(unsigned)(letter - 'A')];
}

static void draw_text(uint8_t *rgba, unsigned width, unsigned height,
                      unsigned scale, int x, int y, const char *text,
                      Color color)
{
    for (; *text; text++, x += 5) {
        const uint8_t *rows = glyph(*text);
        if (!rows) continue;
        for (unsigned row = 0; row < 7; row++) {
            for (unsigned col = 0; col < 5; col++) {
                if (rows[row] & (1u << (4u - col))) {
                    fill_rect(rgba, width, height, scale,
                              x + (int)col, y + (int)row, 1, 1, color);
                }
            }
        }
    }
}

static const char *option_label(uint8_t option)
{
    static const char *labels[] = {
        "POKEDEX", "POKEMON", "BAG", "TRAINER CARD", "SAVE",
        "OPTIONS", "EXIT", "CHAT", "RETIRE"
    };
    return option < sizeof labels / sizeof labels[0] ? labels[option] : "UNKNOWN";
}

static void draw_text_in_rect(uint8_t *rgba, unsigned width, unsigned height,
                              unsigned scale, int x, int y, const char *text,
                              Color color, int clip_x, int clip_y,
                              int clip_width, int clip_height);

static void draw_badge(uint8_t *rgba, unsigned width, unsigned height,
                       unsigned scale, int x, int y, int w, int h,
                       Color fill, Color edge)
{
    fill_rect(rgba, width, height, scale, x, y, w, h, fill);
    outline_rect(rgba, width, height, scale, x, y, w, h, edge, 1);
}

static void draw_menu_icon(uint8_t *rgba, unsigned width, unsigned height,
                           unsigned scale, uint8_t option, int x, int y)
{
    static const Color outlines[9] = {
        {66, 93, 119}, {66, 93, 119}, {89, 78, 64},
        {111, 94, 55}, {66, 93, 119}, {75, 91, 103},
        {67, 104, 81}, {96, 78, 118}, {96, 89, 76}
    };
    static const Color fills[9] = {
        {218, 104, 96}, {220, 117, 108}, {205, 165, 102},
        {221, 190, 111}, {120, 171, 202}, {157, 177, 188},
        {139, 183, 142}, {174, 151, 199}, {175, 162, 142}
    };
    Color border = outlines[option < 9u ? option : 0u];
    Color face = fills[option < 9u ? option : 0u];

    fill_rect(rgba, width, height, scale, x, y, 13, 13, border);
    fill_rect(rgba, width, height, scale, x + 1, y + 1, 11, 11, face);
    fill_rect(rgba, width, height, scale, x + 2, y + 2, 9, 1,
              (Color){246, 249, 250});
    fill_rect(rgba, width, height, scale, x + 2, y + 10, 9, 1,
              (Color){50, 76, 96});
    if (option == 4u) {
        fill_rect(rgba, width, height, scale, x + 3, y + 3, 7, 7,
                  (Color){236, 243, 246});
        fill_rect(rgba, width, height, scale, x + 4, y + 4, 5, 5,
                  (Color){110, 154, 182});
        fill_rect(rgba, width, height, scale, x + 5, y + 5, 3, 1,
                  (Color){244, 247, 247});
    } else if (option == 2u) {
        fill_rect(rgba, width, height, scale, x + 3, y + 4, 7, 5,
                  (Color){239, 226, 190});
        fill_rect(rgba, width, height, scale, x + 4, y + 3, 5, 2,
                  (Color){128, 95, 56});
    } else if (option == 1u) {
        fill_rect(rgba, width, height, scale, x + 3, y + 6, 7, 1,
                  (Color){42, 63, 78});
        fill_rect(rgba, width, height, scale, x + 5, y + 4, 3, 5,
                  (Color){248, 248, 240});
    } else {
        fill_rect(rgba, width, height, scale, x + 5, y + 4, 3, 5,
                  (Color){247, 249, 249});
        fill_rect(rgba, width, height, scale, x + 4, y + 5, 5, 3,
                  (Color){247, 249, 249});
    }
}

static void save_slot_visual(SaveStoreSlot slot, const char **label,
                             Color *status_color)
{
    SaveStoreInfo info;
    SaveStoreResult result = save_store_get_info(slot, &info);

    *label = "READ ERROR";
    *status_color = (Color){214, 119, 111};
    if (result == SAVE_STORE_EMPTY) {
        *label = "EMPTY";
        *status_color = (Color){111, 169, 190};
    } else if (result == SAVE_STORE_OK) {
        if (info.payload_size != SAVE_COMPAT_FLASH_SIZE) {
            *label = "UNSUPPORTED";
            *status_color = (Color){210, 151, 91};
        } else if (info.recovered_from_backup) {
            *label = "RECOVERABLE";
            *status_color = (Color){211, 174, 92};
        } else {
            *label = "SAVED DATA";
            *status_color = (Color){119, 178, 139};
        }
    } else if (result == SAVE_STORE_CORRUPT) {
        *label = "CORRUPT";
        *status_color = (Color){209, 101, 99};
    }
}

static void draw_save_center(uint8_t *rgba, unsigned width, unsigned height,
                             unsigned scale)
{
    static const Color ink = {28, 50, 67};
    static const Color muted = {86, 111, 128};
    static const Color card = {224, 235, 241};
    static const Color gold = {190, 151, 78};
    unsigned active = save_compat_active_slot();

    draw_text(rgba, width, height, scale, 111, 42, "SAVE CENTER", ink);
    draw_text(rgba, width, height, scale, 111, 54, "MANUAL ARCHIVE", muted);

    for (unsigned i = 0; i < SAVE_STORE_MANUAL_SLOT_COUNT; i++) {
        const char *status;
        Color status_color;
        int x = 108 + (int)(i % 2u) * 68;
        int y = 68 + (int)(i / 2u) * 31;
        int is_active = active == i + 1u;

        save_slot_visual((SaveStoreSlot)i, &status, &status_color);
        draw_badge(rgba, width, height, scale, x, y, 63, 27,
                   is_active ? (Color){249, 245, 229} : card,
                   is_active ? gold : (Color){143, 169, 185});
        draw_text(rgba, width, height, scale, x + 5, y + 4,
                  i == 0 ? "SLOT 01" : i == 1 ? "SLOT 02" :
                  i == 2 ? "SLOT 03" : "SLOT 04",
                  is_active ? ink : muted);
        draw_text_in_rect(rgba, width, height, scale, x + 5, y + 15,
                          status, status_color, x + 4, y + 14, 55, 8);
        if (is_active) fill_rect(rgba, width, height, scale, x + 55, y + 4, 3, 3, gold);
    }

    {
        const char *status;
        Color status_color;
        save_slot_visual(SAVE_STORE_AUTOSAVE, &status, &status_color);
        draw_badge(rgba, width, height, scale, 108, 133, 131, 18,
                   (Color){211, 226, 234}, (Color){137, 165, 183});
        draw_text(rgba, width, height, scale, 113, 138, "AUTO", ink);
        draw_text_in_rect(rgba, width, height, scale, 141, 138,
                          status, status_color, 140, 136, 94, 12);
    }
    draw_text(rgba, width, height, scale, 110, 156,
              active ? "SAVE USES ACTIVE SLOT" : "NO ACTIVE SLOT", muted);
}

void plat_native_menu_render(uint8_t *rgba, unsigned width, unsigned height,
                             unsigned scale)
{
    static const Color navy = {19, 42, 60};
    static const Color dark = {28, 57, 77};
    static const Color outer = {54, 91, 116};
    static const Color pale = {224, 236, 243};
    static const Color paper = {236, 243, 247};
    static const Color gold = {196, 157, 83};
    static const Color ink = {29, 53, 71};
    static const Color muted = {83, 109, 126};
    const unsigned selected_option =
        option_count && cursor_position < option_count ? option_ids[cursor_position] : 0u;
    int list_y = 52;

    if (!rgba || scale < 1 || scale > 2 ||
        !(visible && frame_number - last_seen_frame <= 1u) ||
        width != DS_WIDTH * scale || height != DS_HEIGHT * scale) return;

    fill_rect(rgba, width, height, scale, 0, 0, 256, 192, navy);
    fill_rect(rgba, width, height, scale, 0, 0, 256, 24, dark);
    fill_rect(rgba, width, height, scale, 0, 23, 256, 1, gold);
    fill_rect(rgba, width, height, scale, 4, 4, 248, 184, outer);
    fill_rect(rgba, width, height, scale, 6, 6, 244, 180, pale);
    fill_rect(rgba, width, height, scale, 8, 8, 240, 16, dark);
    fill_rect(rgba, width, height, scale, 8, 26, 88, 140, paper);
    fill_rect(rgba, width, height, scale, 99, 26, 149, 140, paper);
    outline_rect(rgba, width, height, scale, 8, 26, 88, 140,
                 (Color){157, 181, 194}, 1);
    outline_rect(rgba, width, height, scale, 99, 26, 149, 140,
                 (Color){157, 181, 194}, 1);

    draw_text(rgba, width, height, scale, 13, 12, "PLATINUM", pale);
    draw_text(rgba, width, height, scale, 170, 12, "FIELD CONSOLE", pale);
    fill_rect(rgba, width, height, scale, 13, 30, 32, 2, gold);
    draw_text(rgba, width, height, scale, 13, 38, "JOURNEY", muted);

    for (unsigned i = 0; i < option_count; i++) {
        int row_y = list_y + (int)i * 16;
        int active = i == cursor_position;
        Color row_fill = active ? (Color){249, 246, 232} : paper;
        Color row_edge = active ? gold : (Color){209, 223, 232};
        fill_rect(rgba, width, height, scale, 11, row_y, 82, 15, row_fill);
        if (active) {
            outline_rect(rgba, width, height, scale, 11, row_y, 82, 15, row_edge, 1);
            fill_rect(rgba, width, height, scale, 13, row_y + 3, 2, 9, gold);
        }
        draw_menu_icon(rgba, width, height, scale, option_ids[i], 18, row_y + 1);
        draw_text_in_rect(rgba, width, height, scale, 36, row_y + 5,
                          option_label(option_ids[i]), active ? ink : muted,
                          35, row_y + 3, 56, 9);
    }

    if (selected_option == 4u) {
        draw_save_center(rgba, width, height, scale);
    } else {
        const char *heading = option_label((uint8_t)selected_option);
        static const char *details[] = {
            "RECORDED SPECIES AND DISCOVERIES",
            "PARTY, STATUS AND POKEMON DETAILS",
            "ITEMS, KEY ITEMS AND IMPORTANT TOOLS",
            "TRAINER PROFILE AND JOURNEY RECORDS",
            "SAVE DATA AND MANUAL SLOT OVERVIEW",
            "GAMEPLAY AND PRESENTATION SETTINGS",
            "RETURN TO THE CURRENT GAME FLOW",
            "COMMUNICATION AND LOCAL FEATURES",
            "LEAVE THE CURRENT ACTIVITY"
        };
        draw_menu_icon(rgba, width, height, scale, (uint8_t)selected_option, 111, 45);
        draw_text_in_rect(rgba, width, height, scale, 130, 49, heading,
                          ink, 130, 46, 108, 12);
        draw_text(rgba, width, height, scale, 111, 69, "SELECTED SECTION", muted);
        draw_text_in_rect(rgba, width, height, scale, 111, 84,
                          details[selected_option < 9u ? selected_option : 0u],
                          ink, 110, 80, 132, 26);
        fill_rect(rgba, width, height, scale, 111, 119, 128, 1,
                  (Color){194, 211, 221});
        draw_text(rgba, width, height, scale, 111, 128, "A  OPEN", ink);
        draw_text(rgba, width, height, scale, 174, 128, "B  BACK", muted);
    }

    fill_rect(rgba, width, height, scale, 8, 169, 240, 14, dark);
    fill_rect(rgba, width, height, scale, 8, 169, 240, 1, gold);
    draw_text(rgba, width, height, scale, 15, 173, "A CONFIRM", pale);
    draw_text(rgba, width, height, scale, 92, 173, "B BACK", (Color){177, 198, 209});
    draw_text(rgba, width, height, scale, 164, 173, "START MENU", gold);
}

static void draw_text_in_rect(uint8_t *rgba, unsigned width, unsigned height,
                              unsigned scale, int x, int y, const char *text,
                              Color color, int clip_x, int clip_y,
                              int clip_width, int clip_height)
{
    for (; *text; text++, x += 5) {
        const uint8_t *rows = glyph(*text);
        if (!rows || x + 5 <= clip_x || x >= clip_x + clip_width ||
            y + 7 <= clip_y || y >= clip_y + clip_height)
            continue;
        for (unsigned row = 0; row < 7; row++) {
            for (unsigned col = 0; col < 5; col++) {
                int px = x + (int)col;
                int py = y + (int)row;
                if ((rows[row] & (1u << (4u - col))) &&
                    px >= clip_x && px < clip_x + clip_width &&
                    py >= clip_y && py < clip_y + clip_height) {
                    fill_rect(rgba, width, height, scale, px, py, 1, 1, color);
                }
            }
        }
    }
}

static const char *bag_pocket_short_label(unsigned pocket_type)
{
    static const char *labels[8] = {
        "ITEM", "MED", "BALL", "TMHM", "BERRY", "MAIL", "BTTL", "KEY"
    };
    return pocket_type < 8u ? labels[pocket_type] : "BAG";
}

static const char *bag_pocket_name(unsigned pocket_type)
{
    static const char *labels[8] = {
        "ITEMS", "MEDICINE", "POKE BALLS", "TMS & HMS",
        "BERRIES", "MAIL", "BATTLE ITEMS", "KEY ITEMS"
    };
    return pocket_type < 8u ? labels[pocket_type] : "BAG";
}

static void draw_native_bag_touch_ui(uint8_t *rgba, unsigned width,
                                          unsigned height, unsigned scale)
{
    static const Color background = {19, 42, 60};
    static const Color panel = {31, 63, 83};
    static const Color panel_edge = {111, 145, 163};
    static const Color paper = {237, 243, 245};
    static const Color ink = {28, 51, 68};
    static const Color muted = {145, 168, 181};
    static const Color gold = {196, 157, 83};
    static const Color selected = {250, 246, 231};
    static const int positions_1[1][2] = {{155, 163}};
    static const int positions_4[4][2] = {
        {27, 51}, {59, 139}, {195, 139}, {227, 51}
    };
    static const int positions_7[7][2] = {
        {35, 99}, {59, 139}, {99, 163}, {155, 163},
        {195, 139}, {219, 99}, {227, 51}
    };
    static const int positions_8[8][2] = {
        {27, 51}, {35, 99}, {59, 139}, {99, 163},
        {155, 163}, {195, 139}, {219, 99}, {227, 51}
    };
    const ListMenuVisual *menu = &list_menu;
    const int (*positions)[2] = positions_8;
    int x, y;

    fill_rect(rgba, width, height, scale, 0, 0, 256, 192, background);
    fill_rect(rgba, width, height, scale, 7, 6, 242, 20, panel);
    outline_rect(rgba, width, height, scale, 7, 6, 242, 20, panel_edge, 1);
    fill_rect(rgba, width, height, scale, 12, 10, 3, 12, gold);
    draw_text(rgba, width, height, scale, 21, 13, "BAG POCKETS", paper);
    draw_text(rgba, width, height, scale, 174, 13, "TOUCH TO SELECT",
              muted);

    if (menu->accessible_pocket_count == 1u) {
        positions = positions_1;
    } else if (menu->accessible_pocket_count == 4u) {
        positions = positions_4;
    } else if (menu->accessible_pocket_count == 7u) {
        positions = positions_7;
    }

    /* These centers match the original pocket touch rectangles. */
    for (unsigned i = 0; i < menu->accessible_pocket_count; i++) {
        unsigned type = menu->accessible_pocket_types[i];
        int selected_pocket = type == menu->pocket_type;
        x = positions[i][0];
        y = positions[i][1];

        fill_rect(rgba, width, height, scale, x - 17, y - 13, 34, 26,
                  selected_pocket ? selected : panel);
        outline_rect(rgba, width, height, scale, x - 17, y - 13, 34, 26,
                     selected_pocket ? gold : panel_edge, 1);
        if (selected_pocket) {
            fill_rect(rgba, width, height, scale, x - 14, y - 10, 2, 20, gold);
        }
        draw_text_in_rect(rgba, width, height, scale, x - 15, y - 3,
                          bag_pocket_short_label(type),
                          selected_pocket ? ink : paper,
                          x - 15, y - 5, 30, 10);
    }

    /* Center card shows the same live selection used by the upper-screen list. */
    fill_rect(rgba, width, height, scale, 77, 55, 102, 78, panel);
    outline_rect(rgba, width, height, scale, 77, 55, 102, 78,
                 panel_edge, 1);
    fill_rect(rgba, width, height, scale, 84, 62, 3, 12, gold);
    draw_text_in_rect(rgba, width, height, scale, 92, 65,
                      bag_pocket_name(menu->pocket_type), paper,
                      91, 62, 80, 12);
    fill_rect(rgba, width, height, scale, 85, 83, 86, 1,
              (Color){83, 111, 128});
    if (menu->selected_item != 0u) {
        draw_text_in_rect(rgba, width, height, scale, 85, 91,
                          menu->labels[menu->cursor_pos], selected,
                          84, 88, 87, 16);
        {
            char quantity[8];
            unsigned amount = menu->selected_quantity;
            unsigned digits = 0;
            quantity[digits++] = 'X';
            if (amount >= 100u) quantity[digits++] = (char)('0' + (amount / 100u) % 10u);
            if (amount >= 10u) quantity[digits++] = (char)('0' + (amount / 10u) % 10u);
            quantity[digits++] = (char)('0' + amount % 10u);
            quantity[digits] = '\0';
            draw_text_in_rect(rgba, width, height, scale, 85, 108,
                              quantity, gold, 84, 105, 86, 10);
        }
    } else {
        draw_text_in_rect(rgba, width, height, scale, 85, 96,
                          "SELECT AN ITEM", muted,
                          84, 93, 86, 10);
    }

    fill_rect(rgba, width, height, scale, 7, 181, 242, 1, gold);
    draw_text(rgba, width, height, scale, 13, 184, "L/R POCKET", muted);
    draw_text(rgba, width, height, scale, 160, 184, "A SELECT", paper);
}

static void draw_native_bag_menu(uint8_t *rgba, unsigned width,
                                 unsigned height, unsigned scale)
{
    static const Color navy = {20, 43, 61};
    static const Color panel = {31, 63, 83};
    static const Color panel_edge = {111, 145, 163};
    static const Color paper = {237, 243, 245};
    static const Color ink = {28, 51, 68};
    static const Color muted = {88, 112, 127};
    static const Color gold = {196, 157, 83};
    static const Color active = {250, 246, 231};
    static const Color row_alt = {224, 234, 239};
    static const Color row_selected = {208, 226, 234};
    const ListMenuVisual *menu = &list_menu;
    int row_y = 59;
    int rows_height = 79;
    int row_step = menu->max_display ? rows_height / (int)menu->max_display : 9;
    unsigned tab_count = menu->accessible_pocket_count;

    if (row_step < 8) row_step = 8;
    if (row_step > 12) row_step = 12;

    /*
     * Rebuild the upper-screen interface around the existing Platinum bag
     * artwork. The original backpack sprite occupies the cut-out between
     * x=40..117/y=42..116 and is intentionally never repainted.
     */
    fill_rect(rgba, width, height, scale, 0, 0, 256, 30, navy);
    fill_rect(rgba, width, height, scale, 0, 30, 40, 86, panel);
    fill_rect(rgba, width, height, scale, 118, 30, 138, 114, panel);
    fill_rect(rgba, width, height, scale, 0, 116, 256, 28, navy);
    fill_rect(rgba, width, height, scale, 7, 4, 242, 22, panel);
    outline_rect(rgba, width, height, scale, 7, 4, 242, 22, panel_edge, 1);
    fill_rect(rgba, width, height, scale, 12, 8, 3, 13, gold);
    draw_text(rgba, width, height, scale, 21, 11, "BAG", paper);
    draw_text_in_rect(rgba, width, height, scale, 76, 11,
                      bag_pocket_name(menu->pocket_type), paper,
                      76, 9, 155, 11);
    {
        unsigned amount = menu->occupied_count;
        char number[4];
        unsigned digits = 0;
        if (amount >= 100u) number[digits++] = (char)('0' + (amount / 100u) % 10u);
        if (amount >= 10u) number[digits++] = (char)('0' + (amount / 10u) % 10u);
        number[digits++] = (char)('0' + amount % 10u);
        number[digits] = '\0';
        draw_text_in_rect(rgba, width, height, scale, 213, 11,
                          number, (Color){195, 213, 222},
                          210, 9, 34, 11);
    }

    /* Pocket navigation: only pockets present in this BagContext are shown. */
    if (tab_count > 0u) {
        int tab_width = 238 / (int)tab_count;
        for (unsigned i = 0; i < tab_count; i++) {
            unsigned type = menu->accessible_pocket_types[i];
            int tab_x = 9 + (int)i * tab_width;
            int is_active = type == menu->pocket_type;
            fill_rect(rgba, width, height, scale, tab_x, 32,
                      tab_width - 2, 17, is_active ? active : paper);
            outline_rect(rgba, width, height, scale, tab_x, 32,
                         tab_width - 2, 17,
                         is_active ? gold : panel_edge, 1);
            draw_text_in_rect(rgba, width, height, scale, tab_x + 3, 37,
                              bag_pocket_short_label(type),
                              is_active ? ink : muted,
                              tab_x + 2, 35, tab_width - 6, 10);
        }
    }

    /* The list is redrawn from the current StringList, with live quantities. */
    fill_rect(rgba, width, height, scale, 122, 52, 128, 87, paper);
    outline_rect(rgba, width, height, scale, 122, 52, 128, 87, panel_edge, 1);
    draw_text_in_rect(rgba, width, height, scale, 128, 55,
                      bag_pocket_name(menu->pocket_type), ink,
                      127, 53, 110, 9);
    for (unsigned i = 0; i < menu->max_display; i++) {
        int y = row_y + (int)i * row_step;
        int is_header = menu->headers[i] != 0u;
        int is_selected = !is_header && i == menu->cursor_pos;
        if (y >= 138) break;

        if (is_header) {
            if (menu->labels[i][0]) {
                fill_rect(rgba, width, height, scale, 125, y,
                          122, row_step - 1, row_alt);
                draw_text_in_rect(rgba, width, height, scale, 130,
                                  y + (row_step - 7) / 2, menu->labels[i],
                                  muted, 128, y, 116, row_step);
            }
            continue;
        }

        fill_rect(rgba, width, height, scale, 125, y,
                  122, row_step - 1, is_selected ? row_selected : paper);
        if (is_selected) {
            outline_rect(rgba, width, height, scale, 125, y,
                         122, row_step - 1, gold, 1);
            fill_rect(rgba, width, height, scale, 127, y + 2, 2,
                      row_step > 4 ? row_step - 4 : 1, gold);
        }
        {
            unsigned item = menu->item_ids[i];
            unsigned name_x = 133u;
            unsigned name_width = 88u;
            char item_code[8];
            unsigned code_length = 0u;
            int show_quantity = 1;

            /*
             * Platinum's item list reserves a number column for TMs/HMs and
             * berries. Preserve the special HM rule: HMs have no quantity.
             * Generated item IDs are verified against pret's generated/items.txt.
             */
            if (menu->has_item[i] && menu->pocket_type == 3u &&
                item >= 328u && item <= 427u) {
                unsigned number;
                if (item >= 420u) {
                    item_code[code_length++] = 'H';
                    item_code[code_length++] = 'M';
                    number = item - 419u;
                    show_quantity = 0;
                } else {
                    item_code[code_length++] = 'T';
                    item_code[code_length++] = 'M';
                    number = item - 327u;
                }
                item_code[code_length++] = (char)('0' + (number / 10u) % 10u);
                item_code[code_length++] = (char)('0' + number % 10u);
                name_x = 155u;
                name_width = 66u;
            } else if (menu->has_item[i] && menu->pocket_type == 4u &&
                       item >= 149u && item < 213u) {
                unsigned number = item - 148u;
                item_code[code_length++] = (char)('0' + (number / 10u) % 10u);
                item_code[code_length++] = (char)('0' + number % 10u);
                name_x = 148u;
                name_width = 73u;
            } else if (menu->pocket_type == 7u) {
                show_quantity = 0;
            }

            if (code_length != 0u) {
                item_code[code_length] = '\0';
                draw_text_in_rect(rgba, width, height, scale, 128, y + 1,
                                  item_code, is_selected ? ink : muted,
                                  127, y, name_x - 130u, row_step);
            }

            draw_text_in_rect(rgba, width, height, scale, (int)name_x, y + 1,
                              menu->labels[i], is_selected ? ink : muted,
                              (int)name_x - 1, y,
                              (int)name_width, row_step);

            if (menu->has_item[i] && show_quantity) {
                char count[8];
                unsigned amount = menu->quantities[i];
                unsigned digits = 0;
                count[digits++] = 'X';
                if (amount >= 100u) count[digits++] = (char)('0' + (amount / 100u) % 10u);
                if (amount >= 10u) count[digits++] = (char)('0' + (amount / 10u) % 10u);
                count[digits++] = (char)('0' + amount % 10u);
                count[digits] = '\0';
                draw_text_in_rect(rgba, width, height, scale, 224, y + 1,
                                  count, is_selected ? ink : muted,
                                  223, y, 21, row_step);
            }
        }
    }

    /* Summary card to the left of the list; leave the original backpack visible. */
    fill_rect(rgba, width, height, scale, 7, 119, 105, 24, panel);
    outline_rect(rgba, width, height, scale, 7, 119, 105, 24,
                 panel_edge, 1);
    draw_text(rgba, width, height, scale, 13, 123, "CURRENT POCKET", (Color){195, 213, 222});
    draw_text_in_rect(rgba, width, height, scale, 13, 132,
                      bag_pocket_name(menu->pocket_type), paper,
                      12, 130, 91, 9);

    /* The original lower description/item-preview area (y=144..191) stays live. */
    fill_rect(rgba, width, height, scale, 7, 143, 242, 1, gold);
    outline_rect(rgba, width, height, scale, 7, 145, 242, 44, panel_edge, 1);

    /* The occupied-slot count is shown in the BAG header. */
}

void plat_native_menu_render_list(uint8_t *rgba, unsigned width,
                                  unsigned height, unsigned scale,
                                  int bottom_screen)
{
    static const Color shadow = {18, 35, 49};
    static const Color frame = {35, 72, 95};
    static const Color paper = {238, 243, 244};
    static const Color row = {228, 237, 240};
    static const Color selected = {209, 228, 237};
    static const Color ink = {31, 55, 71};
    static const Color muted = {91, 112, 125};
    static const Color gold = {190, 151, 78};
    const ListMenuVisual *menu = &list_menu;
    int x, y, w, h;

    if (!rgba || scale < 1u || scale > 2u ||
        width != DS_WIDTH * scale || height != DS_HEIGHT * scale ||
        !list_menu_is_active() || standard_menu_is_active() ||
        (visible && frame_number - last_seen_frame <= 1u) ||
        (!menu->is_bag && menu->screen != (bottom_screen ? 1u : 0u)))
        return;

    if (menu->is_bag) {
        if (bottom_screen) draw_native_bag_touch_ui(rgba, width, height, scale);
        else draw_native_bag_menu(rgba, width, height, scale);
        return;
    }

    x = menu->x;
    y = menu->y;
    w = menu->width;
    h = menu->height;
    if (w < 16 || h < 16) return;

    fill_rect(rgba, width, height, scale, x + 2, y + 3, w, h, shadow);
    fill_rect(rgba, width, height, scale, x, y, w, h, frame);
    fill_rect(rgba, width, height, scale, x + 2, y + 2, w - 4, h - 4,
              (Color){225, 235, 239});
    fill_rect(rgba, width, height, scale, x + 4, y + 4, w - 8, h - 8, paper);
    fill_rect(rgba, width, height, scale, x + 4, y + 4, w - 8, 2, gold);

    for (unsigned i = 0; i < menu->max_display; i++) {
        int row_y = y + 5 + (int)menu->y_offset + (int)i * (int)menu->row_height;
        int row_h = (int)menu->row_height;
        int is_header = menu->headers[i] != 0u;
        int is_selected = !is_header && i == menu->cursor_pos;
        int text_x = x + (int)(is_header ? menu->header_x : menu->text_x);
        int text_y;
        int right = x + w - 5;
        Color text_color = is_header ? muted : ink;

        if (row_y >= y + h - 3) break;
        if (row_y + row_h > y + h - 3) row_h = y + h - 3 - row_y;
        if (row_h <= 0) continue;

        if (is_header) {
            fill_rect(rgba, width, height, scale, x + 5, row_y,
                      w - 10, row_h, row);
            fill_rect(rgba, width, height, scale, x + 7, row_y + 2,
                      2, row_h > 5 ? row_h - 4 : 1, gold);
            text_y = row_y + (row_h - 7) / 2;
        } else {
            if (is_selected) {
                fill_rect(rgba, width, height, scale, x + 5, row_y + 1,
                          w - 10, row_h > 2 ? row_h - 2 : 1, selected);
                outline_rect(rgba, width, height, scale, x + 5, row_y + 1,
                             w - 10, row_h > 2 ? row_h - 2 : 1, gold, 1);
                fill_rect(rgba, width, height, scale, x + 7, row_y + 3,
                          2, row_h > 6 ? row_h - 6 : 1, gold);
                fill_rect(rgba, width, height, scale, right - 2,
                          row_y + (row_h > 5 ? row_h / 2 - 1 : 1),
                          2, 2, frame);
                text_color = ink;
            } else {
                fill_rect(rgba, width, height, scale, x + 6, row_y + row_h - 1,
                          w - 12, 1, (Color){222, 231, 234});
                text_color = muted;
            }
            text_y = row_y + (row_h - 7) / 2;
        }

        draw_text_in_rect(rgba, width, height, scale, text_x, text_y,
                          menu->labels[i], text_color,
                          x + 5, row_y + 1,
                          right - (x + 5), row_h > 2 ? row_h - 2 : 1);
    }

    outline_rect(rgba, width, height, scale, x + 2, y + 2, w - 4, h - 4,
                 (Color){133, 163, 178}, 1);
}

void plat_native_menu_render_standard(uint8_t *rgba, unsigned width,
                                      unsigned height, unsigned scale,
                                      int bottom_screen)
{
    static const Color shadow = {17, 34, 49};
    static const Color outer = {32, 67, 91};
    static const Color frame = {226, 238, 244};
    static const Color inner = {121, 157, 179};
    static const Color paper = {235, 242, 246};
    static const Color selected = {250, 246, 230};
    static const Color selected_edge = {196, 157, 83};
    static const Color text = {28, 52, 70};
    static const Color muted = {76, 101, 118};
    const StandardMenu *menu = &standard_menu;
    int x, y, w, h, row_step;
    unsigned column_step;
    unsigned i;

    if (!rgba || scale < 1u || scale > 2u ||
        width != DS_WIDTH * scale || height != DS_HEIGHT * scale ||
        !standard_menu_is_active() ||
        (visible && frame_number - last_seen_frame <= 1u) ||
        menu->screen != (bottom_screen ? 1u : 0u))
        return;

    x = menu->x;
    y = menu->y;
    w = menu->width;
    h = menu->height;
    if (w < 16 || h < 16) return;

    fill_rect(rgba, width, height, scale, x + 2, y + 3, w, h, shadow);
    fill_rect(rgba, width, height, scale, x, y, w, h, outer);
    fill_rect(rgba, width, height, scale, x + 2, y + 2, w - 4, h - 4, frame);
    fill_rect(rgba, width, height, scale, x + 4, y + 4, w - 8, h - 8, paper);
    if (h >= 48) {
        fill_rect(rgba, width, height, scale, x + 4, y + 4,
                  w - 8, 11, (Color){38, 77, 103});
        draw_text_in_rect(rgba, width, height, scale, x + 8, y + 6,
                          "CHOICE", (Color){241, 247, 249},
                          x + 7, y + 5, w - 14, 9);
    }
    outline_rect(rgba, width, height, scale, x + 2, y + 2, w - 4, h - 4,
                 inner, 1);

    column_step = menu->column_step;
    if (column_step < 16u || column_step > (unsigned)w)
        column_step = (unsigned)w / menu->columns;
    row_step = (int)(menu->line_height + menu->line_spacing);
    if (row_step < 8) row_step = 16;

    for (i = 0; i < menu->count; i++) {
        unsigned column = i / menu->rows;
        unsigned row = i % menu->rows;
        int cell_x = x + (int)column * (int)column_step;
        int cell_y = y + (h >= 48 ? 17 : 4) + (int)row * row_step;
        int cell_w = menu->columns > 1u ? (int)column_step : w;
        int cell_h = row_step;
        int is_selected = !menu->suppress_cursor && i == menu->cursor;
        int text_x, text_y;

        if (cell_x < x + 2) cell_x = x + 2;
        if (cell_y < y + 2) cell_y = y + 2;
        if (cell_x >= x + w - 2 || cell_y >= y + h - 2) continue;
        if (cell_x + cell_w > x + w - 2) cell_w = x + w - 2 - cell_x;
        if (cell_y + cell_h > y + h - 2) cell_h = y + h - 2 - cell_y;
        if (cell_w < 5 || cell_h < 1) continue;

        if (is_selected && cell_h > 1) {
            fill_rect(rgba, width, height, scale, cell_x, cell_y,
                      cell_w, cell_h - 1, selected);
            outline_rect(rgba, width, height, scale, cell_x, cell_y,
                         cell_w, cell_h - 1, selected_edge, 1);
        }

        if (is_selected) {
            fill_rect(rgba, width, height, scale, cell_x + 2, cell_y + 2,
                      2, cell_h > 5 ? cell_h - 4 : 1, selected_edge);
        }
        text_x = cell_x + 7;
        text_y = cell_y + 3;
        draw_text_in_rect(rgba, width, height, scale, text_x, text_y,
                          menu->labels[i], is_selected ? text : muted,
                          cell_x + 6, cell_y + 1,
                          cell_w - 8, cell_h > 3 ? cell_h - 2 : 1);
    }
}
