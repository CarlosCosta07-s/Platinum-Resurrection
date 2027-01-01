#ifndef PLAT_ASSETS_H
#define PLAT_ASSETS_H

#include <stddef.h>
#include <stdint.h>

/*
 * Arte original lida da ROM do jogador em tempo de execução. Nada é gravado
 * em disco nem distribuído com o projeto.
 */
#define PLAT_ICON_SIZE 32
typedef struct { uint8_t rgba[PLAT_ICON_SIZE * PLAT_ICON_SIZE * 4]; } PlatIcon;

int plat_assets_open(const char *rom_path);

/* Loads a NitroFS file. Caller releases the returned buffer with free(). */
uint8_t *plat_assets_load_file(const char *path, size_t *out_size);

/* icon_member/palette_member: índices em itemtool/itemdata/item_icon.narc. */
const PlatIcon *plat_assets_item_icon(unsigned icon_member, unsigned palette_member);

/* Ícone de Pokémon (poketool/icongra); palette vem da tabela do jogo. */
const PlatIcon *plat_assets_pokemon_icon(unsigned species, unsigned palette);

/* Ícone do menu de pausa; option é o id original (0 = Pokédex ... 8). */
const PlatIcon *plat_assets_menu_icon(unsigned option, int colored);

#endif
