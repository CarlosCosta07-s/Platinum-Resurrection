/*
 * Ponte de compatibilidade entre o save de Pokémon Platinum e os arquivos
 * nativos do Platinum Resurrection. Não implementa SPI nem um chip Flash.
 */
#include "save_compat.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"


static uint8_t flash_image[SAVE_COMPAT_FLASH_SIZE];
static SaveStoreSlot active_slot = SAVE_STORE_SLOT_1;
static int initialized;
static int has_saved_data;

SaveCompatResult save_compat_init(SaveStoreSlot slot)
{
    SaveStoreInfo info;
    SaveStoreResult result;
    if ((unsigned)slot >= SAVE_STORE_MANUAL_SLOT_COUNT)
        return SAVE_COMPAT_INVALID_SLOT;

    initialized = 0;
    has_saved_data = 0;
    active_slot = slot;
    memset(flash_image, 0xFF, sizeof flash_image);

    result = save_store_get_info(slot, &info);
    if (result == SAVE_STORE_EMPTY) {
        initialized = 1;
        return SAVE_COMPAT_OK;
    }
    if (result == SAVE_STORE_CORRUPT) return SAVE_COMPAT_CORRUPT;
    if (result != SAVE_STORE_OK) return SAVE_COMPAT_STORAGE_ERROR;
    if (info.payload_size != sizeof flash_image) return SAVE_COMPAT_INCOMPATIBLE;

    size_t loaded_size = 0;
    result = save_store_read(slot, flash_image, sizeof flash_image, &loaded_size);
    if (result != SAVE_STORE_OK || loaded_size != sizeof flash_image) {
        memset(flash_image, 0xFF, sizeof flash_image);
        return result == SAVE_STORE_CORRUPT ? SAVE_COMPAT_CORRUPT : SAVE_COMPAT_STORAGE_ERROR;
    }
    if (info.recovered_from_backup)
        fprintf(stderr, "[save] slot %u recuperado da cópia de segurança.\n",
                (unsigned)slot + 1u);

    has_saved_data = 1;
    initialized = 1;
    return SAVE_COMPAT_OK;
}

SaveCompatResult save_compat_restore_autosave(SaveStoreSlot destination)
{
    SaveStoreInfo info;
    SaveStoreResult result;
    uint8_t *snapshot;

    if ((unsigned)destination >= SAVE_STORE_MANUAL_SLOT_COUNT)
        return SAVE_COMPAT_INVALID_SLOT;

    result = save_store_get_info(SAVE_STORE_AUTOSAVE, &info);
    if (result == SAVE_STORE_EMPTY) return SAVE_COMPAT_NO_AUTOSAVE;
    if (result == SAVE_STORE_CORRUPT) return SAVE_COMPAT_CORRUPT;
    if (result != SAVE_STORE_OK) return SAVE_COMPAT_STORAGE_ERROR;
    if (info.payload_size != SAVE_COMPAT_FLASH_SIZE)
        return SAVE_COMPAT_INCOMPATIBLE;

    snapshot = (uint8_t *)malloc(SAVE_COMPAT_FLASH_SIZE);
    if (!snapshot) return SAVE_COMPAT_STORAGE_ERROR;

    {
        size_t loaded_size = 0;
        result = save_store_read(SAVE_STORE_AUTOSAVE, snapshot,
                                 SAVE_COMPAT_FLASH_SIZE, &loaded_size);
        if (result != SAVE_STORE_OK || loaded_size != SAVE_COMPAT_FLASH_SIZE) {
            free(snapshot);
            return result == SAVE_STORE_CORRUPT ? SAVE_COMPAT_CORRUPT
                                                 : SAVE_COMPAT_STORAGE_ERROR;
        }
    }

    /* O destino só é alterado depois que o autosave inteiro foi validado. */
    result = save_store_write(destination, snapshot, SAVE_COMPAT_FLASH_SIZE);
    free(snapshot);
    if (result != SAVE_STORE_OK) return SAVE_COMPAT_STORAGE_ERROR;

    fprintf(stderr, "[save] autosave restaurado para o slot %u.\n",
            (unsigned)destination + 1u);
    return save_compat_init(destination);
}

SaveCompatResult save_compat_init_from_environment(void)
{
    const char *value = getenv("PLAT_SAVE_SLOT");
    unsigned long selected = 1;
    if (value && value[0]) {
        char *end = NULL;
        errno = 0;
        selected = strtoul(value, &end, 10);
        if (errno || end == value || *end != '\0' ||
            selected < 1 || selected > SAVE_STORE_MANUAL_SLOT_COUNT)
            return SAVE_COMPAT_INVALID_SLOT;
    }
    return save_compat_init((SaveStoreSlot)(selected - 1u));
}

unsigned save_compat_active_slot(void)
{
    return initialized ? (unsigned)active_slot + 1u : 0u;
}

uint32_t save_compat_card_backup_type(void)
{
    /* O backend está disponível mesmo quando o slot ainda está vazio. */
    return initialized ? 1u : 0u;
}

static int valid_flash_range(uint32_t address, uint32_t size)
{
    return size != 0 && address <= SAVE_COMPAT_FLASH_SIZE &&
           size <= SAVE_COMPAT_FLASH_SIZE - address;
}

static int valid_memory_range(uint32_t address, uint32_t size)
{
    return size != 0 && address <= UINT32_MAX - (size - 1u);
}

uint32_t save_compat_card_load(uint32_t flash_address, uint32_t destination,
                               uint32_t size)
{
    if (!initialized || !valid_flash_range(flash_address, size) ||
        !valid_memory_range(destination, size))
        return 0;

    /* Flash apagada lê como 0xFF; uma partida nova não é erro de I/O. */
    if (!has_saved_data) {
        for (uint32_t i = 0; i < size; i++) mem_w8(destination + i, 0xFFu);
        return 1;
    }
    for (uint32_t i = 0; i < size; i++)
        mem_w8(destination + i, flash_image[flash_address + i]);
    return 1;
}

uint32_t save_compat_card_save(uint32_t flash_address, uint32_t source,
                               uint32_t size)
{
    uint8_t *previous;
    if (!initialized || !valid_flash_range(flash_address, size) ||
        !valid_memory_range(source, size))
        return 0;

    previous = malloc(size);
    if (!previous) return 0;
    memcpy(previous, flash_image + flash_address, size);
    for (uint32_t i = 0; i < size; i++)
        flash_image[flash_address + i] = mem_r8(source + i);

    SaveStoreResult result = save_store_write(active_slot, flash_image, sizeof flash_image);
    if (result != SAVE_STORE_OK) {
        memcpy(flash_image + flash_address, previous, size);
        free(previous);
        return 0;
    }
    free(previous);
    has_saved_data = 1;

    /*
     * O slot manual já está persistido. O autosave é um checkpoint secundário:
     * uma falha nele nunca invalida uma gravação manual concluída.
     */
    result = save_store_write(SAVE_STORE_AUTOSAVE, flash_image, sizeof flash_image);
    if (result != SAVE_STORE_OK)
        fprintf(stderr, "[save] aviso: não foi possível atualizar o autosave (%d).\n",
                (int)result);
    return 1;
}
