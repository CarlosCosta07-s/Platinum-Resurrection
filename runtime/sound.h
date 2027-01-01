/* Driver de som nativo (o papel do ARM7) e saída de áudio pela SDL2. */
#ifndef PLAT_SOUND_H
#define PLAT_SOUND_H
#include <stdint.h>

/* headless: sem dispositivo; o driver avança junto com os quadros.
 * PLAT_AUDIO_DUMP=arquivo.wav grava a mistura (só nesse modo). */
void plat_sound_init(int headless);
void plat_sound_shutdown(void);
/* Lista de SNDCommand que o jogo mandou pela FIFO; lists = total concluído. */
void plat_sound_list(uint32_t first_command, uint32_t lists);
void plat_sound_frame(void);            /* uma vez por VBlank */

#endif
