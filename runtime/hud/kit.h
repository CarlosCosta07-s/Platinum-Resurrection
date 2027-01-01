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

static const Rgb __attribute__((unused)) INK = {33, 34, 38}, CHARCOAL = {28, 31, 37},
                 SLATE = {58, 63, 72}, CREAM = {238, 232, 210},
                 WHITE = {246, 246, 242}, MUTED = {166, 170, 176},
                 GOLD = {214, 180, 98};

void kit_target(uint8_t *canvas);
void rect(int x, int y, int w, int h, Rgb c, unsigned a);
void round_rect(int x, int y, int w, int h, int r, Rgb c, unsigned a);
void disc(int cx, int cy, int r, Rgb c, unsigned a);
void brush(int x, int y, int w, int h);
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
