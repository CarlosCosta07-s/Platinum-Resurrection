#ifndef PLAT_SAVE_COMPAT_H
#define PLAT_SAVE_COMPAT_H
#include <stdint.h>
#include "save_store.h"

#define SAVE_COMPAT_FLASH_SIZE 0x80000u
typedef enum {
    SAVE_COMPAT_OK = 0,
    SAVE_COMPAT_INVALID_SLOT = -1,
    SAVE_COMPAT_STORAGE_ERROR = -2,
    SAVE_COMPAT_CORRUPT = -3,
    SAVE_COMPAT_INCOMPATIBLE = -4
} SaveCompatResult;
SaveCompatResult save_compat_init(SaveStoreSlot slot);
SaveCompatResult save_compat_init_from_environment(void);
uint32_t save_compat_card_backup_type(void);
uint32_t save_compat_card_save(uint32_t flash_address, uint32_t source, uint32_t size);
uint32_t save_compat_card_load(uint32_t flash_address, uint32_t destination, uint32_t size);
unsigned save_compat_active_slot(void);
#endif
