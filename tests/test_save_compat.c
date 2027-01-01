#define _POSIX_C_SOURCE 200809L
#include "save_compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TEST_RAM_BASE 0x02000000u
#define TEST_RAM_SIZE 0x00010000u
static uint8_t test_ram[TEST_RAM_SIZE];

uint8_t mem_r8(uint32_t address)
{
    if (address < TEST_RAM_BASE || address - TEST_RAM_BASE >= TEST_RAM_SIZE) return 0;
    return test_ram[address - TEST_RAM_BASE];
}
void mem_w8(uint32_t address, uint8_t value)
{
    if (address < TEST_RAM_BASE || address - TEST_RAM_BASE >= TEST_RAM_SIZE) return;
    test_ram[address - TEST_RAM_BASE] = value;
}
#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

int main(void)
{
    char directory[] = "/tmp/platinum-save-compat-XXXXXX";
    const uint32_t flash_offset = 0x3400u;
    const uint32_t input_address = TEST_RAM_BASE + 0x1000u;
    const uint32_t output_address = TEST_RAM_BASE + 0x2000u;
    const unsigned char first[] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60};
    const unsigned char second[] = {0xA1, 0xB2, 0xC3, 0xD4};
    SaveStoreInfo info;

    CHECK(mkdtemp(directory) != NULL);
    CHECK(save_store_init(directory) == SAVE_STORE_OK);
    CHECK(save_compat_restore_autosave(SAVE_STORE_SLOT_1) == SAVE_COMPAT_NO_AUTOSAVE);
    CHECK(save_compat_init(SAVE_STORE_SLOT_1) == SAVE_COMPAT_OK);
    CHECK(save_compat_active_slot() == 1);
    CHECK(save_compat_card_backup_type() == 1);
    CHECK(save_compat_card_load(flash_offset, output_address, sizeof first) == 1);
    for (size_t i = 0; i < sizeof first; i++)
        CHECK(test_ram[0x2000u + i] == 0xFFu);

    memcpy(test_ram + 0x1000u, first, sizeof first);
    CHECK(save_compat_card_save(flash_offset, input_address, sizeof first) == 1);
    CHECK(save_compat_card_load(flash_offset, output_address, sizeof first) == 1);
    CHECK(memcmp(test_ram + 0x2000u, first, sizeof first) == 0);
    CHECK(save_store_get_info(SAVE_STORE_SLOT_1, &info) == SAVE_STORE_OK);
    CHECK(info.payload_size == 0x80000u && info.generation == 1);
    CHECK(save_store_get_info(SAVE_STORE_AUTOSAVE, &info) == SAVE_STORE_OK);
    CHECK(info.payload_size == 0x80000u && info.generation == 1);

    {
        uint8_t *snapshot = (uint8_t *)malloc(SAVE_COMPAT_FLASH_SIZE);
        size_t loaded_size = 0;
        CHECK(snapshot != NULL);
        CHECK(save_store_read(SAVE_STORE_AUTOSAVE, snapshot,
                              SAVE_COMPAT_FLASH_SIZE, &loaded_size) == SAVE_STORE_OK);
        CHECK(loaded_size == SAVE_COMPAT_FLASH_SIZE);
        CHECK(memcmp(snapshot + flash_offset, first, sizeof first) == 0);
        free(snapshot);
    }

    CHECK(save_compat_card_load(0x80000u, output_address, 1) == 0);
    CHECK(save_compat_card_save(0x80000u, input_address, 1) == 0);
    CHECK(save_compat_card_save(flash_offset, input_address, 0) == 0);

    CHECK(save_compat_init(SAVE_STORE_SLOT_2) == SAVE_COMPAT_OK);
    CHECK(save_compat_active_slot() == 2);
    CHECK(save_compat_card_load(flash_offset, output_address, sizeof first) == 1);
    for (size_t i = 0; i < sizeof first; i++)
        CHECK(test_ram[0x2000u + i] == 0xFFu);
    memcpy(test_ram + 0x1000u, second, sizeof second);
    CHECK(save_compat_card_save(flash_offset, input_address, sizeof second) == 1);
    CHECK(save_store_get_info(SAVE_STORE_AUTOSAVE, &info) == SAVE_STORE_OK);
    CHECK(info.generation == 2);

    CHECK(save_compat_init(SAVE_STORE_SLOT_1) == SAVE_COMPAT_OK);
    CHECK(save_compat_card_load(flash_offset, output_address, sizeof first) == 1);
    CHECK(memcmp(test_ram + 0x2000u, first, sizeof first) == 0);
    CHECK(save_store_get_info(SAVE_STORE_AUTOSAVE, &info) == SAVE_STORE_OK);
    CHECK(info.generation == 2);

    CHECK(save_compat_restore_autosave(SAVE_STORE_SLOT_3) == SAVE_COMPAT_OK);
    CHECK(save_compat_active_slot() == 3);
    CHECK(save_compat_card_load(flash_offset, output_address, sizeof second) == 1);
    CHECK(memcmp(test_ram + 0x2000u, second, sizeof second) == 0);
    CHECK(save_compat_restore_autosave(SAVE_STORE_AUTOSAVE) == SAVE_COMPAT_INVALID_SLOT);

    CHECK(save_compat_init(SAVE_STORE_SLOT_2) == SAVE_COMPAT_OK);
    CHECK(save_compat_card_load(flash_offset, output_address, sizeof second) == 1);
    CHECK(memcmp(test_ram + 0x2000u, second, sizeof second) == 0);
    CHECK(save_compat_init(SAVE_STORE_AUTOSAVE) == SAVE_COMPAT_INVALID_SLOT);

    /* Uma falha de escrita manual não deve avançar nem corromper o autosave. */
    CHECK(save_store_get_info(SAVE_STORE_AUTOSAVE, &info) == SAVE_STORE_OK);
    {
        uint64_t generation = info.generation;
        CHECK(save_compat_card_save(0x80000u, input_address, 1) == 0);
        CHECK(save_store_get_info(SAVE_STORE_AUTOSAVE, &info) == SAVE_STORE_OK);
        CHECK(info.generation == generation);
    }

    printf("Native Pokémon save compatibility tests: PASS\n");
    return 0;
}
