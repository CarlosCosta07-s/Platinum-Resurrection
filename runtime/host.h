#ifndef PLAT_HOST_H
#define PLAT_HOST_H
#include <stdio.h>
#include "rt_dispatch.h"

int  mem_init(void);                     /* depois de rom_load() */

extern const uint8_t *rom_data;
extern uint32_t rom_size;
int  rom_load(const char *path);
int  rom_unpack_arm9(uint8_t *out, uint32_t max);

typedef struct {
    uint16_t keys;                       /* 1 = apertado; bits 0-9 do DS, 10 = X, 11 = Y */
    int touching;
    unsigned x, y;                       /* na tela de baixo */
} HostInput;
extern HostInput host_input;
int  window_open(void);
int  window_touch_shown(void);                        /* C / gatilho esquerdo */
int  window_touch_cursor(unsigned *x, unsigned *y);   /* analógico direito */
int  window_active(void);
void window_frame(const uint8_t *rgba);  /* 256x384, as duas telas */
int  window_save_menu(unsigned initial_slot, unsigned *selected_slot);
void window_frame_ex(const uint8_t *rgba, int width, int height,
                     int touch_x, int touch_y, int touch_width, int touch_height);

/* gerado pelo recompilador (names.c) */
typedef struct { uint32_t addr; uint8_t overlay; const char *name; } RtSym;
extern const RtSym rt_syms[];
extern const unsigned rt_sym_count;
const uint8_t *mem_io(void);
uint8_t *vram_ptr(uint32_t addr);
void vram_touch(void);
void video_frame(unsigned long frame);   /* mostra e/ou salva o quadro */
uint32_t mem_dtcm_base(void);
const char *sym_name(uint32_t addr);
uint32_t sym_addr(const char *name);   /* 0 se não existir */
void hle_init(void);
int  hle_dispatch(Cpu *s);             /* 1 se o endereço tem versão nativa */
extern unsigned long hle_frames;
#endif
