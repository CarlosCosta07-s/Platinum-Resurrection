#define _POSIX_C_SOURCE 200809L
#include "save_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static int check_payload(SaveStoreSlot slot, const unsigned char *expected, size_t size)
{
    unsigned char buffer[128];
    size_t read_size = 0;
    CHECK(size <= sizeof buffer);
    CHECK(save_store_read(slot, buffer, sizeof buffer, &read_size) == SAVE_STORE_OK);
    CHECK(read_size == size);
    CHECK(memcmp(buffer, expected, size) == 0);
    return 0;
}

int main(void)
{
    char directory[] = "/tmp/platinum-save-test-XXXXXX";
    unsigned char manual_a[] = {1, 2, 3, 4, 5, 6};
    unsigned char manual_b[] = {9, 8, 7, 6};
    unsigned char manual_a_new[] = {6, 5, 4, 3, 2, 1, 0};
    unsigned char auto_data[] = {0xA1, 0xB2, 0xC3};
    unsigned char too_small[2];
    unsigned char corrupt_data[] = {0x10, 0x20, 0x30};
    char path[512];
    SaveStoreInfo info;
    size_t read_size = 0;
    FILE *file;

    CHECK(mkdtemp(directory) != NULL);
    CHECK(save_store_init(directory) == SAVE_STORE_OK);
    CHECK(save_store_directory() != NULL);

    CHECK(save_store_get_info(SAVE_STORE_SLOT_1, &info) == SAVE_STORE_EMPTY);
    CHECK(save_store_write(SAVE_STORE_SLOT_1, manual_a, sizeof manual_a) == SAVE_STORE_OK);
    CHECK(save_store_write(SAVE_STORE_SLOT_2, manual_b, sizeof manual_b) == SAVE_STORE_OK);
    CHECK(save_store_write(SAVE_STORE_AUTOSAVE, auto_data, sizeof auto_data) == SAVE_STORE_OK);
    CHECK(check_payload(SAVE_STORE_SLOT_1, manual_a, sizeof manual_a) == 0);
    CHECK(check_payload(SAVE_STORE_SLOT_2, manual_b, sizeof manual_b) == 0);
    CHECK(check_payload(SAVE_STORE_AUTOSAVE, auto_data, sizeof auto_data) == 0);

    CHECK(save_store_read(SAVE_STORE_SLOT_1, too_small, sizeof too_small, &read_size) ==
          SAVE_STORE_BUFFER_TOO_SMALL);
    CHECK(read_size == sizeof manual_a);
    CHECK(save_store_write(SAVE_STORE_SLOT_1, manual_a_new, sizeof manual_a_new) == SAVE_STORE_OK);
    CHECK(save_store_get_info(SAVE_STORE_SLOT_1, &info) == SAVE_STORE_OK);
    CHECK(info.present && !info.recovered_from_backup);
    CHECK(info.generation == 2 && info.payload_size == sizeof manual_a_new);
    CHECK(check_payload(SAVE_STORE_SLOT_1, manual_a_new, sizeof manual_a_new) == 0);

    CHECK(snprintf(path, sizeof path, "%s/slot_1.prsave", directory) > 0);
    file = fopen(path, "r+b");
    CHECK(file != NULL);
    CHECK(fputc('X', file) != EOF);
    CHECK(fclose(file) == 0);
    CHECK(save_store_get_info(SAVE_STORE_SLOT_1, &info) == SAVE_STORE_OK);
    CHECK(info.recovered_from_backup && info.generation == 1);
    CHECK(check_payload(SAVE_STORE_SLOT_1, manual_a, sizeof manual_a) == 0);

    CHECK(save_store_write(SAVE_STORE_SLOT_3, corrupt_data, sizeof corrupt_data) == SAVE_STORE_OK);
    CHECK(snprintf(path, sizeof path, "%s/slot_3.prsave", directory) > 0);
    file = fopen(path, "r+b");
    CHECK(file != NULL);
    CHECK(fputc('X', file) != EOF);
    CHECK(fclose(file) == 0);
    CHECK(save_store_get_info(SAVE_STORE_SLOT_3, &info) == SAVE_STORE_CORRUPT);
    CHECK(save_store_read(SAVE_STORE_SLOT_3, corrupt_data, sizeof corrupt_data, &read_size) ==
          SAVE_STORE_CORRUPT);

    CHECK(check_payload(SAVE_STORE_SLOT_2, manual_b, sizeof manual_b) == 0);
    CHECK(check_payload(SAVE_STORE_AUTOSAVE, auto_data, sizeof auto_data) == 0);
    CHECK(save_store_delete(SAVE_STORE_SLOT_1) == SAVE_STORE_OK);
    CHECK(save_store_get_info(SAVE_STORE_SLOT_1, &info) == SAVE_STORE_EMPTY);
    CHECK(save_store_get_info(SAVE_STORE_AUTOSAVE, &info) == SAVE_STORE_OK);
    CHECK(save_store_write(SAVE_STORE_AUTOSAVE, manual_b, SAVE_STORE_MAX_PAYLOAD + 1u) ==
          SAVE_STORE_TOO_LARGE);
    CHECK(save_store_write((SaveStoreSlot)99, manual_a, sizeof manual_a) == SAVE_STORE_INVALID);

    printf("Native save-store tests: PASS\n");
    return 0;
}
