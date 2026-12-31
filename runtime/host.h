#ifndef PLAT_HOST_H
#define PLAT_HOST_H
#include <stdio.h>
#include "rt_dispatch.h"

int  mem_init(const char *extract_dir);
uint32_t mem_dtcm_base(void);
const char *sym_name(uint32_t addr);
int  sym_load(const char *path);
uint32_t sym_addr(const char *name);   /* 0 se não existir */
void hle_init(void);
int  hle_load_rom(const char *path);
int  hle_dispatch(Cpu *s);             /* 1 se o endereço tem versão nativa */
extern unsigned long hle_frames;
#endif
