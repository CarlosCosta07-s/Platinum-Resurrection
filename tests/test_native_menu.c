#define _POSIX_C_SOURCE 200809L
#include "native_menu.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#include "save_store.h"
#include "save_compat.h"

#define RAM_BASE 0x02000000u
#define RAM_SIZE 0x00010000u
static uint8_t ram[RAM_SIZE];

static uint8_t *ram_ptr(uint32_t address, unsigned size)
{
    if (address < RAM_BASE || address - RAM_BASE > RAM_SIZE ||
        size > RAM_SIZE - (address - RAM_BASE)) return NULL;
    return ram + (address - RAM_BASE);
}

uint8_t mem_r8(uint32_t address)
{
    uint8_t *p = ram_ptr(address, 1);
    return p ? p[0] : 0;
}
uint16_t mem_r16(uint32_t address)
{
    uint8_t *p = ram_ptr(address, 2);
    return p ? (uint16_t)(p[0] | ((uint16_t)p[1] << 8)) : 0;
}
uint32_t mem_r32(uint32_t address)
{
    uint8_t *p = ram_ptr(address, 4);
    return p ? (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
               ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24) : 0;
}
void mem_w8(uint32_t address, uint8_t value)
{
    uint8_t *p = ram_ptr(address, 1);
    if (p) p[0] = value;
}
void mem_w16(uint32_t address, uint16_t value)
{
    mem_w8(address, (uint8_t)value);
    mem_w8(address + 1, (uint8_t)(value >> 8));
}
void mem_w32(uint32_t address, uint32_t value)
{
    mem_w16(address, (uint16_t)value);
    mem_w16(address + 2, (uint16_t)(value >> 16));
}

static uint16_t test_string_char(char c)
{
    if (c >= 'A' && c <= 'Z') return (uint16_t)(0x12Bu + (unsigned)(c - 'A'));
    if (c >= 'a' && c <= 'z') return (uint16_t)(0x145u + (unsigned)(c - 'a'));
    if (c == ' ') return 477u;
    return 477u;
}

static void write_test_string(uint32_t address, const char *text)
{
    size_t length = strlen(text);
    assert(length < 64u);
    mem_w16(address, (uint16_t)(length + 1u));
    mem_w16(address + 2u, (uint16_t)length);
    mem_w32(address + 4u, 0xB6F8D2ECu);
    for (size_t i = 0; i < length; i++)
        mem_w16(address + 8u + (uint32_t)i * 2u, test_string_char(text[i]));
    mem_w16(address + 8u + (uint32_t)length * 2u, 0xFFFEu);
}

int main(void)
{
    char directory[] = "/tmp/platinum-native-menu-XXXXXX";
    uint8_t *payload;
    const uint32_t entry = 0x0203AC44u;
    const uint32_t task = RAM_BASE + 0x100u;
    const uint32_t start_menu = RAM_BASE + 0x200u;
    const uint32_t menu_object = RAM_BASE + 0x300u;
    const uint32_t process_entry = 0x02030000u;
    const uint32_t process_sound_entry = 0x02030004u;
    const uint32_t list_process_entry = 0x02030008u;
    const uint32_t basic_menu = RAM_BASE + 0x1000u;
    const uint32_t choices = RAM_BASE + 0x1100u;
    const uint32_t window = RAM_BASE + 0x1200u;
    const uint32_t yes_string = RAM_BASE + 0x1300u;
    const uint32_t no_string = RAM_BASE + 0x1400u;
    const uint32_t list_menu = RAM_BASE + 0x2000u;
    const uint32_t list_choices = RAM_BASE + 0x2100u;
    const uint32_t list_window = RAM_BASE + 0x2200u;
    const uint32_t list_header = RAM_BASE + 0x2300u;
    const uint32_t list_potion = RAM_BASE + 0x2400u;
    const uint32_t list_ether = RAM_BASE + 0x2500u;
    const uint32_t list_key_items = RAM_BASE + 0x2600u;
    const uint32_t list_bicycle = RAM_BASE + 0x2700u;
    const uint32_t bag_controller = RAM_BASE + 0x3000u;
    const uint32_t bag_context = RAM_BASE + 0x3400u;
    const uint32_t bag_items = RAM_BASE + 0x3800u;
    const uint32_t bag_medicine = RAM_BASE + 0x3A00u;
    uint8_t options[7] = {0};
    uint8_t framebuffer[256u * 192u * 4u] = {0};
    uint8_t framebuffer_2x[512u * 384u * 4u] = {0};
    uint8_t generic_top[256u * 192u * 4u] = {0};
    uint8_t generic_pause[256u * 192u * 4u] = {0};
    uint8_t generic_top_2x[512u * 384u * 4u] = {0};
    uint8_t generic_bottom[256u * 192u * 4u] = {0};
    uint8_t list_top_2x[512u * 384u * 4u] = {0};
    uint8_t bag_frame[256u * 192u * 4u] = {0};
    unsigned count = 0, cursor = 0;
    unsigned list_count = 0, list_visible = 0, list_pos = 0;
    unsigned list_cursor = 0, list_screen = 0;
    unsigned bag_pocket = 0, bag_accessible = 0, bag_occupied = 0;
    unsigned bag_selected_item = 0, bag_selected_quantity = 0;

    assert(mkdtemp(directory) != NULL);
    assert(save_store_init(directory) == SAVE_STORE_OK);
    assert(save_compat_init(SAVE_STORE_SLOT_1) == SAVE_COMPAT_OK);
    payload = calloc(SAVE_COMPAT_FLASH_SIZE, 1u);
    assert(payload != NULL);
    assert(save_store_write(SAVE_STORE_SLOT_2, payload,
                            SAVE_COMPAT_FLASH_SIZE) == SAVE_STORE_OK);
    free(payload);

    plat_native_menu_init(entry, process_entry, process_sound_entry,
                          list_process_entry);
    mem_w32(task + 0x0Cu, start_menu);
    mem_w32(start_menu + 0x20u, menu_object);
    mem_w16(start_menu + 0x2Au, 1u);
    mem_w8(menu_object + 0x0Au, 4u);
    mem_w8(menu_object + 0x15u, 2u);
    mem_w8(start_menu + 0x30u, 0u);
    mem_w8(start_menu + 0x31u, 1u);
    mem_w8(start_menu + 0x32u, 2u);
    mem_w8(start_menu + 0x33u, 5u);

    plat_native_menu_observe(entry + 4u, task);
    assert(!plat_native_menu_is_active());
    plat_native_menu_observe(entry, task);
    assert(plat_native_menu_is_active());
    assert(plat_native_menu_get_state(&count, &cursor, options, 7u));
    assert(count == 4u && cursor == 2u);
    assert(options[0] == 0u && options[1] == 1u &&
           options[2] == 2u && options[3] == 5u);

    plat_native_menu_render(framebuffer, 256u, 192u, 1u);
    assert(framebuffer[((size_t)10u * 256u + 160u) * 4u + 3u] == 255u);
    assert(framebuffer[((size_t)30u * 256u + 180u) * 4u + 3u] == 255u);
    plat_native_menu_render(framebuffer_2x, 512u, 384u, 2u);
    assert(framebuffer_2x[((size_t)20u * 512u + 320u) * 4u + 3u] == 255u);
    assert(framebuffer_2x[((size_t)60u * 512u + 360u) * 4u + 3u] == 255u);

    plat_native_menu_advance_frame();
    assert(plat_native_menu_is_active());
    plat_native_menu_advance_frame();
    assert(!plat_native_menu_is_active());

    plat_native_menu_observe(entry, task);
    assert(plat_native_menu_is_active());
    mem_w16(start_menu + 0x2Au, 2u);
    plat_native_menu_observe(entry, task);
    assert(!plat_native_menu_is_active());

    /* Menu padrão: MenuTemplate + StringList + Window da decompilação. */
    mem_w32(basic_menu + 0x00u, choices);
    mem_w32(basic_menu + 0x04u, window);
    mem_w8(basic_menu + 0x09u, 1u);      /* uma coluna */
    mem_w8(basic_menu + 0x0Au, 2u);      /* duas opções */
    mem_w8(basic_menu + 0x0Bu, 0u);
    mem_w8(basic_menu + 0x15u, 1u);      /* cursor em NO */
    mem_w8(basic_menu + 0x16u, 20u);
    mem_w8(basic_menu + 0x17u, 14u);
    mem_w8(basic_menu + 0x18u, 8u);
    mem_w8(basic_menu + 0x19u, 6u);
    mem_w8(basic_menu + 0x1Au, 12u);
    mem_w8(window + 0x04u, 1u);          /* BG principal / tela superior */
    mem_w8(window + 0x05u, 2u);
    mem_w8(window + 0x06u, 3u);
    mem_w8(window + 0x07u, 12u);
    mem_w8(window + 0x08u, 6u);

    mem_w32(choices + 0x00u, yes_string);
    mem_w32(choices + 0x04u, 0u);
    mem_w32(choices + 0x08u, no_string);
    mem_w32(choices + 0x0Cu, 1u);

    /* String { maxSize, size, integrity, charcode_t data[] }. */
    mem_w16(yes_string, 4u);
    mem_w16(yes_string + 2u, 3u);
    mem_w32(yes_string + 4u, 0xB6F8D2ECu);
    mem_w16(yes_string + 8u, 0x143u);    /* Y */
    mem_w16(yes_string + 10u, 0x12Fu);    /* E */
    mem_w16(yes_string + 12u, 0x13Du);    /* S */
    mem_w16(yes_string + 14u, 0xFFFEu);

    mem_w16(no_string, 3u);
    mem_w16(no_string + 2u, 2u);
    mem_w32(no_string + 4u, 0xB6F8D2ECu);
    mem_w16(no_string + 8u, 0x138u);     /* N */
    mem_w16(no_string + 10u, 0x139u);    /* O */
    mem_w16(no_string + 12u, 0xFFFEu);

    plat_native_menu_observe(process_entry, basic_menu);
    assert(plat_native_menu_is_active());
    /* Diálogo genérico ativo não deve abrir o dashboard de pausa por engano. */
    plat_native_menu_render(generic_pause, 256u, 192u, 1u);
    assert(generic_pause[((size_t)0u * 256u + 0u) * 4u + 3u] == 0u);
    plat_native_menu_render_standard(generic_top, 256u, 192u, 1u, 0);
    plat_native_menu_render_standard(generic_bottom, 256u, 192u, 1u, 1);
    assert(generic_top[((size_t)24u * 256u + 16u) * 4u + 3u] == 255u);
    assert(generic_bottom[((size_t)24u * 256u + 16u) * 4u + 3u] == 0u);

    plat_native_menu_render_standard(generic_top_2x, 512u, 384u, 2u, 0);
    assert(generic_top_2x[((size_t)48u * 512u + 32u) * 4u + 3u] == 255u);

    plat_native_menu_advance_frame();
    assert(plat_native_menu_is_active());
    plat_native_menu_advance_frame();
    assert(!plat_native_menu_is_active());

    /* Uma estrutura/string inválida não deve ativar nem desenhar um menu. */
    mem_w32(no_string + 4u, 0u);
    plat_native_menu_observe(process_sound_entry, basic_menu);
    assert(!plat_native_menu_is_active());

    /* ListMenu: StringList, janela e offsets reais da decompilação. */
    mem_w32(list_menu + 0x00u, list_choices);
    mem_w32(list_menu + 0x0Cu, list_window);
    mem_w16(list_menu + 0x10u, 5u);        /* cinco entradas */
    mem_w16(list_menu + 0x12u, 3u);        /* três linhas visíveis */
    mem_w8(list_menu + 0x14u, 3u);         /* deslocamento de cabeçalho */
    mem_w8(list_menu + 0x15u, 12u);        /* deslocamento do texto */
    mem_w8(list_menu + 0x16u, 2u);         /* deslocamento do cursor */
    mem_w8(list_menu + 0x17u, 2u);         /* yOffset */
    mem_w16(list_menu + 0x19u, 16u);       /* lineSpacing = 2 */
    mem_w16(list_menu + 0x2Cu, 1u);        /* lista já rolada */
    mem_w16(list_menu + 0x2Eu, 1u);        /* cursor na segunda linha */

    mem_w8(list_window + 0x04u, 5u);       /* tela inferior */
    mem_w8(list_window + 0x05u, 4u);
    mem_w8(list_window + 0x06u, 5u);
    mem_w8(list_window + 0x07u, 18u);
    mem_w8(list_window + 0x08u, 8u);

    write_test_string(list_header, "BAG");
    write_test_string(list_potion, "POTION");
    write_test_string(list_ether, "ETHER");
    write_test_string(list_key_items, "KEY ITEMS");
    write_test_string(list_bicycle, "BICYCLE");
    mem_w32(list_choices + 0x00u, list_header);
    mem_w32(list_choices + 0x04u, 0xFFFFFFFDu); /* MENU_HEADER */
    mem_w32(list_choices + 0x08u, list_potion);
    mem_w32(list_choices + 0x0Cu, 1u);
    mem_w32(list_choices + 0x10u, list_ether);
    mem_w32(list_choices + 0x14u, 2u);
    mem_w32(list_choices + 0x18u, list_key_items);
    mem_w32(list_choices + 0x1Cu, 0xFFFFFFFDu); /* segundo cabeçalho */
    mem_w32(list_choices + 0x20u, list_bicycle);
    mem_w32(list_choices + 0x24u, 3u);

    plat_native_menu_observe(list_process_entry, list_menu);
    assert(plat_native_menu_is_active());
    assert(plat_native_menu_get_list_state(&list_count, &list_visible,
                                           &list_pos, &list_cursor,
                                           &list_screen));
    assert(list_count == 5u && list_visible == 3u);
    assert(list_pos == 1u && list_cursor == 1u && list_screen == 1u);

    memset(generic_top, 0, sizeof generic_top);
    memset(generic_bottom, 0, sizeof generic_bottom);
    plat_native_menu_render_list(generic_top, 256u, 192u, 1u, 0);
    plat_native_menu_render_list(generic_bottom, 256u, 192u, 1u, 1);
    assert(generic_top[((size_t)40u * 256u + 32u) * 4u + 3u] == 0u);
    assert(generic_bottom[((size_t)40u * 256u + 32u) * 4u + 3u] == 255u);

    plat_native_menu_render_list(list_top_2x, 512u, 384u, 2u, 1);
    assert(list_top_2x[((size_t)80u * 512u + 64u) * 4u + 3u] == 255u);

    plat_native_menu_advance_frame();
    assert(plat_native_menu_is_active());
    plat_native_menu_advance_frame();
    assert(!plat_native_menu_is_active());

    /* BagApplication: parent real, BagContext, bolso e quantidades dos slots. */
    mem_w32(list_menu + 0x1Cu, bag_controller);
    mem_w8(list_window + 0x04u, 2u);       /* BG_LAYER_MAIN_2: tela superior */
    mem_w8(list_window + 0x05u, 14u);
    mem_w8(list_window + 0x06u, 0u);
    mem_w8(list_window + 0x07u, 17u);
    mem_w8(list_window + 0x08u, 18u);
    mem_w16(list_menu + 0x10u, 5u);
    mem_w16(list_menu + 0x12u, 5u);
    mem_w16(list_menu + 0x2Cu, 0u);
    mem_w16(list_menu + 0x2Eu, 1u);

    /* BagController.bagCtx = +0xC4; BagContext begins with SaveData*. */
    mem_w32(bag_controller + 0xC4u, bag_context);
    mem_w32(bag_context + 0x04u, bag_items);       /* pocket 0: items */
    mem_w8(bag_context + 0x0Cu, 0u);
    mem_w8(bag_context + 0x0Du, 5u);              /* listEntryCount */
    mem_w32(bag_context + 0x10u, bag_medicine);    /* pocket 1: medicine */
    mem_w8(bag_context + 0x18u, 1u);
    mem_w8(bag_context + 0x19u, 0u);
    mem_w8(bag_context + 0x64u, 0u);              /* currPocketIdx */
    mem_w8(bag_context + 0x65u, 0u);              /* BAG_MODE_NORMAL */

    mem_w16(bag_items + 0x00u, 1u);  mem_w16(bag_items + 0x02u, 4u);
    mem_w16(bag_items + 0x04u, 17u); mem_w16(bag_items + 0x06u, 8u);
    mem_w16(bag_items + 0x08u, 10u); mem_w16(bag_items + 0x0Au, 2u);
    mem_w16(bag_items + 0x0Cu, 50u); mem_w16(bag_items + 0x0Eu, 1u);

    plat_native_menu_observe(list_process_entry, list_menu);
    assert(plat_native_menu_get_bag_state(&bag_pocket, &bag_accessible,
                                          &bag_occupied, &bag_selected_item,
                                          &bag_selected_quantity));
    assert(bag_pocket == 0u && bag_accessible == 2u);
    assert(bag_occupied == 4u);
    assert(bag_selected_item == 17u && bag_selected_quantity == 8u);

    plat_native_menu_render_list(bag_frame, 256u, 192u, 1u, 0);
    assert(bag_frame[((size_t)12u * 256u + 12u) * 4u + 3u] == 255u);
    /* Original backpack artwork is deliberately left untouched. */
    assert(bag_frame[((size_t)70u * 256u + 70u) * 4u + 3u] == 0u);
    memset(generic_bottom, 0, sizeof generic_bottom);
    plat_native_menu_render_list(generic_bottom, 256u, 192u, 1u, 1);
    assert(generic_bottom[((size_t)12u * 256u + 12u) * 4u + 3u] == 255u);
    assert(generic_bottom[((size_t)70u * 256u + 128u) * 4u + 3u] == 255u);

    plat_native_menu_advance_frame();
    plat_native_menu_advance_frame();
    assert(!plat_native_menu_is_active());

    /* Reabre o menu de campo após o teste de encerramento anterior. */
    mem_w16(start_menu + 0x2Au, 1u);
    /* A opção SAVE abre o painel com slots reais, sem escrever no autosave. */
    mem_w8(start_menu + 0x30u, 4u);
    mem_w8(start_menu + 0x31u, 1u);
    mem_w8(start_menu + 0x32u, 2u);
    mem_w8(start_menu + 0x33u, 5u);
    mem_w8(menu_object + 0x15u, 0u);
    plat_native_menu_observe(entry, task);
    assert(plat_native_menu_is_active());
    memset(framebuffer, 0, sizeof framebuffer);
    plat_native_menu_render(framebuffer, 256u, 192u, 1u);
    assert(framebuffer[((size_t)69u * 256u + 109u) * 4u + 3u] == 255u);
    {
        SaveStoreInfo info;
        assert(save_store_get_info(SAVE_STORE_SLOT_2, &info) == SAVE_STORE_OK);
        assert(info.payload_size == SAVE_COMPAT_FLASH_SIZE);
        assert(save_compat_active_slot() == 1u);
    }

    puts("Native Platinum menus, Bag interface and save-center tests: PASS");
    return 0;
}
