/*
 * Armazenamento nativo de saves do Platinum Resurrection.
 *
 * Este módulo não imita o chip Flash nem o protocolo SPI do Nintendo DS.
 * Ele persiste payloads opacos em arquivos PRSV versionados. A camada de
 * compatibilidade do jogo fornecerá os bytes que devem ser guardados aqui.
 */
#include "save_store.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>
#define SAVE_PATH_SEPARATOR '\\'
#else
#include <fcntl.h>
#include <unistd.h>
#define SAVE_PATH_SEPARATOR '/'
#endif

#define SAVE_HEADER_SIZE 32u
#define SAVE_FORMAT_VERSION 1u
#define SAVE_STORE_PATH_MAX 4096u

static char store_directory[SAVE_STORE_PATH_MAX];

static int valid_slot(SaveStoreSlot slot)
{
    return (unsigned)slot < SAVE_STORE_SLOT_COUNT;
}

static int is_separator(char c)
{
    return c == '/' || c == '\\';
}

static int make_one_directory(const char *path)
{
    struct stat st;
#ifdef _WIN32
    if (_mkdir(path) == 0 || errno == EEXIST) {
#else
    if (mkdir(path, 0700) == 0 || errno == EEXIST) {
#endif
        if (stat(path, &st) == 0 && (st.st_mode & S_IFDIR) != 0) return 1;
    }
    return 0;
}

static int make_directories(const char *directory)
{
    char path[SAVE_STORE_PATH_MAX];
    size_t length = strlen(directory);

    if (length == 0 || length >= sizeof path) return 0;
    memcpy(path, directory, length + 1);

    for (size_t i = 1; i < length; i++) {
        if (!is_separator(path[i])) continue;
#ifdef _WIN32
        if (i == 2 && path[1] == ':') continue;
#endif
        char saved = path[i];
        path[i] = '\0';
        if (path[0] != '\0' && !make_one_directory(path)) return 0;
        path[i] = saved;
    }
    return make_one_directory(path);
}

static int build_slot_path(SaveStoreSlot slot, const char *suffix,
                           char *out, size_t capacity)
{
    char filename[32];
    int written;
    size_t length;

    if (!valid_slot(slot) || store_directory[0] == '\0') return 0;
    if (slot == SAVE_STORE_AUTOSAVE)
        written = snprintf(filename, sizeof filename, "autosave.prsave%s", suffix);
    else
        written = snprintf(filename, sizeof filename, "slot_%u.prsave%s",
                           (unsigned)slot + 1u, suffix);
    if (written < 0 || (size_t)written >= sizeof filename) return 0;

    length = strlen(store_directory);
    written = snprintf(out, capacity, "%s%s%s", store_directory,
                       length && is_separator(store_directory[length - 1]) ? "" :
                           (SAVE_PATH_SEPARATOR == '/' ? "/" : "\\"),
                       filename);
    return written >= 0 && (size_t)written < capacity;
}

static uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t get_u64(const uint8_t *p)
{
    return (uint64_t)get_u32(p) | ((uint64_t)get_u32(p + 4) << 32);
}

static void put_u16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put_u32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void put_u64(uint8_t *p, uint64_t value)
{
    put_u32(p, (uint32_t)value);
    put_u32(p + 4, (uint32_t)(value >> 32));
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t size)
{
    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return crc;
}

static uint32_t crc32_bytes(const uint8_t *data, size_t size)
{
    return ~crc32_update(0xFFFFFFFFu, data, size);
}

static int file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static int remove_file(const char *path)
{
#ifdef _WIN32
    if (DeleteFileA(path) != 0 || GetLastError() == ERROR_FILE_NOT_FOUND ||
        GetLastError() == ERROR_PATH_NOT_FOUND) return 1;
    return 0;
#else
    return unlink(path) == 0 || errno == ENOENT;
#endif
}

static int move_file(const char *source, const char *destination)
{
#ifdef _WIN32
    return MoveFileExA(source, destination,
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return rename(source, destination) == 0;
#endif
}

static int sync_file(FILE *file)
{
    if (fflush(file) != 0) return 0;
#ifdef _WIN32
    return _commit(_fileno(file)) == 0;
#else
    return fsync(fileno(file)) == 0;
#endif
}

#ifndef _WIN32
static void sync_store_directory(void)
{
    int fd = open(store_directory, O_RDONLY
#ifdef O_DIRECTORY
                  | O_DIRECTORY
#endif
    );
    if (fd >= 0) {
        (void)fsync(fd);
        (void)close(fd);
    }
}
#else
static void sync_store_directory(void) { }
#endif

static SaveStoreResult inspect_file(const char *path, SaveStoreSlot slot,
                                    void *destination, size_t capacity,
                                    size_t *out_size, SaveStoreInfo *out_info)
{
    uint8_t header[SAVE_HEADER_SIZE];
    uint8_t chunk[4096];
    uint32_t payload_size, expected_crc, crc = 0xFFFFFFFFu;
    uint64_t generation;
    size_t remaining, copied = 0;
    FILE *file = fopen(path, "rb");

    if (out_size) *out_size = 0;
    if (out_info) memset(out_info, 0, sizeof *out_info);
    if (!file) return errno == ENOENT ? SAVE_STORE_EMPTY : SAVE_STORE_IO_ERROR;

    if (fread(header, 1, sizeof header, file) != sizeof header ||
        memcmp(header, "PRSV", 4) != 0 ||
        get_u16(header + 4) != SAVE_FORMAT_VERSION ||
        get_u16(header + 6) != SAVE_HEADER_SIZE ||
        header[8] != (uint8_t)((unsigned)slot + 1u) ||
        get_u32(header + 28) != crc32_bytes(header, 28)) {
        fclose(file);
        return SAVE_STORE_CORRUPT;
    }

    payload_size = get_u32(header + 12);
    generation = get_u64(header + 16);
    expected_crc = get_u32(header + 24);
    if (payload_size == 0 || payload_size > SAVE_STORE_MAX_PAYLOAD || generation == 0) {
        fclose(file);
        return SAVE_STORE_CORRUPT;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return SAVE_STORE_IO_ERROR;
    }
    long file_size = ftell(file);
    if (file_size < 0 || (uint64_t)file_size !=
        (uint64_t)SAVE_HEADER_SIZE + payload_size ||
        fseek(file, (long)SAVE_HEADER_SIZE, SEEK_SET) != 0) {
        fclose(file);
        return SAVE_STORE_CORRUPT;
    }

    remaining = payload_size;
    while (remaining) {
        size_t amount = remaining < sizeof chunk ? remaining : sizeof chunk;
        if (fread(chunk, 1, amount, file) != amount) {
            fclose(file);
            return SAVE_STORE_CORRUPT;
        }
        crc = crc32_update(crc, chunk, amount);
        if (destination && capacity >= payload_size) {
            memcpy((uint8_t *)destination + copied, chunk, amount);
            copied += amount;
        }
        remaining -= amount;
    }
    if (ferror(file)) {
        fclose(file);
        return SAVE_STORE_IO_ERROR;
    }
    fclose(file);

    if (~crc != expected_crc) return SAVE_STORE_CORRUPT;
    if (out_size) *out_size = payload_size;
    if (out_info) {
        out_info->present = 1;
        out_info->payload_size = payload_size;
        out_info->generation = generation;
    }
    if (destination && capacity < payload_size) return SAVE_STORE_BUFFER_TOO_SMALL;
    return SAVE_STORE_OK;
}

SaveStoreResult save_store_init(const char *directory)
{
    size_t length;
    if (!directory || !directory[0]) return SAVE_STORE_INVALID;
    length = strlen(directory);
    if (length >= sizeof store_directory) return SAVE_STORE_INVALID;
    if (!make_directories(directory)) return SAVE_STORE_IO_ERROR;
    memcpy(store_directory, directory, length + 1);
    return SAVE_STORE_OK;
}

const char *save_store_directory(void)
{
    return store_directory[0] ? store_directory : NULL;
}

SaveStoreResult save_store_get_info(SaveStoreSlot slot, SaveStoreInfo *info)
{
    char primary[SAVE_STORE_PATH_MAX], backup[SAVE_STORE_PATH_MAX];
    SaveStoreInfo current;
    SaveStoreResult result;

    if (!valid_slot(slot) || !info || !store_directory[0]) return SAVE_STORE_INVALID;
    memset(info, 0, sizeof *info);
    if (!build_slot_path(slot, "", primary, sizeof primary) ||
        !build_slot_path(slot, ".bak", backup, sizeof backup))
        return SAVE_STORE_INVALID;

    result = inspect_file(primary, slot, NULL, 0, NULL, &current);
    if (result == SAVE_STORE_OK) { *info = current; return SAVE_STORE_OK; }
    if (result == SAVE_STORE_IO_ERROR) return result;

    SaveStoreResult backup_result =
        inspect_file(backup, slot, NULL, 0, NULL, &current);
    if (backup_result == SAVE_STORE_OK) {
        *info = current;
        info->recovered_from_backup = 1;
        return SAVE_STORE_OK;
    }
    if (backup_result == SAVE_STORE_IO_ERROR) return backup_result;
    if (result == SAVE_STORE_EMPTY && backup_result == SAVE_STORE_EMPTY)
        return SAVE_STORE_EMPTY;
    return SAVE_STORE_CORRUPT;
}

SaveStoreResult save_store_read(SaveStoreSlot slot, void *payload, size_t capacity,
                                size_t *out_size)
{
    char primary[SAVE_STORE_PATH_MAX], backup[SAVE_STORE_PATH_MAX];
    SaveStoreResult primary_result, backup_result;

    if (out_size) *out_size = 0;
    if (!valid_slot(slot) || !payload || !out_size || !store_directory[0])
        return SAVE_STORE_INVALID;
    if (!build_slot_path(slot, "", primary, sizeof primary) ||
        !build_slot_path(slot, ".bak", backup, sizeof backup))
        return SAVE_STORE_INVALID;

    primary_result = inspect_file(primary, slot, payload, capacity, out_size, NULL);
    if (primary_result == SAVE_STORE_OK ||
        primary_result == SAVE_STORE_BUFFER_TOO_SMALL ||
        primary_result == SAVE_STORE_IO_ERROR)
        return primary_result;

    backup_result = inspect_file(backup, slot, payload, capacity, out_size, NULL);
    if (backup_result == SAVE_STORE_OK ||
        backup_result == SAVE_STORE_BUFFER_TOO_SMALL ||
        backup_result == SAVE_STORE_IO_ERROR)
        return backup_result;

    if (primary_result == SAVE_STORE_CORRUPT || backup_result == SAVE_STORE_CORRUPT)
        return SAVE_STORE_CORRUPT;
    return SAVE_STORE_EMPTY;
}

static int write_temporary(const char *path, SaveStoreSlot slot,
                           const void *payload, size_t size, uint64_t generation)
{
    uint8_t header[SAVE_HEADER_SIZE] = {0};
    FILE *file;

    memcpy(header, "PRSV", 4);
    put_u16(header + 4, SAVE_FORMAT_VERSION);
    put_u16(header + 6, SAVE_HEADER_SIZE);
    header[8] = (uint8_t)((unsigned)slot + 1u);
    put_u32(header + 12, (uint32_t)size);
    put_u64(header + 16, generation);
    put_u32(header + 24, crc32_bytes((const uint8_t *)payload, size));
    put_u32(header + 28, crc32_bytes(header, 28));

    file = fopen(path, "wb");
    if (!file) return 0;
    int okay = fwrite(header, 1, sizeof header, file) == sizeof header &&
               fwrite(payload, 1, size, file) == size &&
               sync_file(file);
    if (fclose(file) != 0) okay = 0;
    if (!okay) (void)remove_file(path);
    return okay;
}

SaveStoreResult save_store_write(SaveStoreSlot slot, const void *payload, size_t size)
{
    char primary[SAVE_STORE_PATH_MAX], backup[SAVE_STORE_PATH_MAX];
    char temporary[SAVE_STORE_PATH_MAX];
    SaveStoreInfo primary_info, backup_info;
    SaveStoreResult primary_result, backup_result;
    uint64_t generation = 1;

    if (!valid_slot(slot) || !store_directory[0] || (!payload && size))
        return SAVE_STORE_INVALID;
    if (size == 0) return SAVE_STORE_INVALID;
    if (size > SAVE_STORE_MAX_PAYLOAD) return SAVE_STORE_TOO_LARGE;
    if (!build_slot_path(slot, "", primary, sizeof primary) ||
        !build_slot_path(slot, ".bak", backup, sizeof backup) ||
        !build_slot_path(slot, ".tmp", temporary, sizeof temporary))
        return SAVE_STORE_INVALID;

    primary_result = inspect_file(primary, slot, NULL, 0, NULL, &primary_info);
    backup_result = inspect_file(backup, slot, NULL, 0, NULL, &backup_info);
    if (primary_result == SAVE_STORE_IO_ERROR || backup_result == SAVE_STORE_IO_ERROR)
        return SAVE_STORE_IO_ERROR;
    if (primary_result == SAVE_STORE_OK) generation = primary_info.generation;
    else if (backup_result == SAVE_STORE_OK) generation = backup_info.generation;
    if (generation == UINT64_MAX) return SAVE_STORE_IO_ERROR;
    generation++;

    if (!write_temporary(temporary, slot, payload, size, generation))
        return SAVE_STORE_IO_ERROR;

    if (primary_result == SAVE_STORE_OK) {
        if (!remove_file(backup) || !move_file(primary, backup)) {
            (void)remove_file(temporary);
            return SAVE_STORE_IO_ERROR;
        }
    } else {
        if (file_exists(primary) && !remove_file(primary)) {
            (void)remove_file(temporary);
            return SAVE_STORE_IO_ERROR;
        }
        if (backup_result != SAVE_STORE_OK && file_exists(backup) && !remove_file(backup)) {
            (void)remove_file(temporary);
            return SAVE_STORE_IO_ERROR;
        }
    }

    if (!move_file(temporary, primary)) {
        if (!file_exists(primary) && file_exists(backup))
            (void)move_file(backup, primary);
        (void)remove_file(temporary);
        return SAVE_STORE_IO_ERROR;
    }
    sync_store_directory();
    return SAVE_STORE_OK;
}

SaveStoreResult save_store_delete(SaveStoreSlot slot)
{
    char primary[SAVE_STORE_PATH_MAX], backup[SAVE_STORE_PATH_MAX], temporary[SAVE_STORE_PATH_MAX];
    if (!valid_slot(slot) || !store_directory[0]) return SAVE_STORE_INVALID;
    if (!build_slot_path(slot, "", primary, sizeof primary) ||
        !build_slot_path(slot, ".bak", backup, sizeof backup) ||
        !build_slot_path(slot, ".tmp", temporary, sizeof temporary))
        return SAVE_STORE_INVALID;
    if (!remove_file(primary) || !remove_file(backup) || !remove_file(temporary))
        return SAVE_STORE_IO_ERROR;
    sync_store_directory();
    return SAVE_STORE_OK;
}
