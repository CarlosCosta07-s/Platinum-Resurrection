#ifndef PLAT_HUD_KIT_H
#define PLAT_HUD_KIT_H

/* Peças comuns das telas (painéis, seleção, texto, ícones originais). */
#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "font_data.h"
#include "hud.h"

#define W PLAT_UI_SINGLE_WIDTH
#define H PLAT_UI_SINGLE_HEIGHT

typedef struct { uint8_t r, g, b; } Rgb;

/*
 * Paleta "Platinum": obsidiana do Mundo Distorcido, platina nas bordas e na
 * seleção, ouro e carmim do Giratina nos destaques.
 */
static const Rgb __attribute__((unused)) INK = {17, 17, 26}, CHARCOAL = {28, 29, 42},
                 SLATE = {66, 70, 92}, CREAM = {245, 238, 219},
                 WHITE = {246, 247, 250}, MUTED = {164, 168, 190},
                 GOLD = {236, 194, 78}, CRIMSON = {186, 40, 58},
                 PLATINUM = {186, 192, 210}, VIOLET = {72, 58, 112};

/* Arte da ROM usada no fundo e nos títulos: Poké Ball e ícones de Pokémon. */
#define KIT_MASCOTS 9
extern const unsigned kit_mascot_species[KIT_MASCOTS];
void kit_backdrop_art(const uint8_t palettes[KIT_MASCOTS],
                      unsigned ball_icon, unsigned ball_palette);
/* Silhueta suave da Poké Ball, com size pixels de diâmetro aproximado. */
void ball_mark(int cx, int cy, int size, unsigned alpha);
void mascots(int x, int y, int step, unsigned alpha);

void kit_target(uint8_t *canvas);
void rect(int x, int y, int w, int h, Rgb c, unsigned a);
void round_rect(int x, int y, int w, int h, int r, Rgb c, unsigned a);
void disc(int cx, int cy, int r, Rgb c, unsigned a);
/* Placa com cantos chanfrados (superior esquerdo e inferior direito). */
void plate(int x, int y, int w, int h, int cut, Rgb top, Rgb bottom, unsigned a);
/* Painel padrão: sombra, filete de platina e fundo em degradê. */
void panel(int x, int y, int w, int h, unsigned a);
/* Faixa de seleção em platina, com marca dourada e cauda carmim. */
void brush(int x, int y, int w, int h);
/* Losango (marcadores e espaços de insígnia). */
void diamond(int cx, int cy, int r, Rgb c, unsigned a);
/* Fundo das telas cheias: degradê com estilhaços do Mundo Distorcido. */
void backdrop(void);
/* Título de tela com filetes. */
void heading(int x, int y, const char *title, int rule_w);
/* Barra de rodapé onde ficam as dicas de botão. */
void footer(void);
int text_width(const FontFace *f, const char *s);
void text(const FontFace *f, int x, int y, const char *s, Rgb c, int max_w);
void centered(const FontFace *f, int cx, int cy, const char *s, Rgb c);
int hint(int x, int y, const char *button, const char *label);
void medal(int cx, int cy, int r, Rgb color, const char *label,
                  const FontFace *f);
void pixel(int x, int y, Rgb c, unsigned a);
/* Ícone original ampliado por um número inteiro, centrado em (cx, cy). */
void icon(const PlatIcon *art, int cx, int cy, int scale);

/* Receitas, uma por tela. */
void recipe_pause(const PlatView *view);
void recipe_box_menu(const PlatView *view, const PlatLayout *layout);
void recipe_bag(const PlatView *view, const uint8_t *top, unsigned scale);

#endif
