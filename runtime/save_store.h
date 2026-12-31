#ifndef PLAT_SAVE_STORE_H
#define PLAT_SAVE_STORE_H

#include <stddef.h>
#include <stdint.h>

#define SAVE_STORE_MANUAL_SLOT_COUNT 4u
#define SAVE_STORE_SLOT_COUNT 5u
#define SAVE_STORE_MAX_PAYLOAD (16u * 1024u * 1024u)

typedef enum {
    SAVE_STORE_SLOT_1 = 0,
    SAVE_STORE_SLOT_2 = 1,
    SAVE_STORE_SLOT_3 = 2,
    SAVE_STORE_SLOT_4 = 3,
    SAVE_STORE_AUTOSAVE = 4
} SaveStoreSlot;

typedef enum {
    SAVE_STORE_OK = 0,
    SAVE_STORE_EMPTY = 1,
    SAVE_STORE_CORRUPT = 2,
    SAVE_STORE_INVALID = -1,
    SAVE_STORE_IO_ERROR = -2,
    SAVE_STORE_BUFFER_TOO_SMALL = -3,
    SAVE_STORE_TOO_LARGE = -4
} SaveStoreResult;

typedef struct {
    int present;
    int recovered_from_backup;
    uint32_t payload_size;
    uint64_t generation;
} SaveStoreInfo;

/* directory deve ser uma pasta gravável; a função cria os diretórios ausentes. */
SaveStoreResult save_store_init(const char *directory);

/* Os quatro slots manuais e o autosave são arquivos independentes. */
SaveStoreResult save_store_write(SaveStoreSlot slot, const void *payload, size_t size);
SaveStoreResult save_store_read(SaveStoreSlot slot, void *payload, size_t capacity,
                                size_t *out_size);
SaveStoreResult save_store_get_info(SaveStoreSlot slot, SaveStoreInfo *info);
SaveStoreResult save_store_delete(SaveStoreSlot slot);

const char *save_store_directory(void);

#endif
