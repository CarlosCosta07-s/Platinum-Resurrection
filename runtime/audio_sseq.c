#include "audio_sseq.h"

#include <string.h>

#define SSEQ_HEADER_MIN 0x10u
#define SSEQ_BLOCK_HEADER 8u
#define SSEQ_EVENT_LIMIT 16u

static uint16_t read_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u24(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16);
}

static uint32_t read_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int range_ok(size_t total, size_t offset, size_t length)
{
    return offset <= total && length <= total - offset;
}

static int read_varint(const uint8_t *data, size_t size, size_t offset,
                       uint32_t *value, size_t *bytes_read)
{
    uint32_t result = 0u;
    size_t count;

    if (data == NULL || value == NULL || bytes_read == NULL) return -1;
    for (count = 0u; count < 5u; count++) {
        uint8_t byte;
        if (offset > size || count >= size - offset) return -1;
        byte = data[offset + count];
        if (result > (UINT32_MAX >> 7)) return -1;
        result = (result << 7) | (uint32_t)(byte & 0x7Fu);
        if ((byte & 0x80u) == 0u) {
            *value = result;
            *bytes_read = count + 1u;
            return 0;
        }
    }
    return -1;
}

int plat_sseq_open(PlatSseq *sequence, PlatAudioBlob blob)
{
    uint32_t declared_size;
    uint32_t header_size;
    uint32_t section_count;
    uint32_t section_size;
    uint32_t data_offset;
    size_t block_offset;
    size_t block_end;

    if (sequence == NULL) return -1;
    memset(sequence, 0, sizeof(*sequence));

    if (blob.data == NULL || blob.size < SSEQ_HEADER_MIN ||
        memcmp(blob.data, "SSEQ", 4u) != 0) return -1;

    declared_size = read_u32(blob.data + 8u);
    header_size = read_u16(blob.data + 0x0Cu);
    section_count = read_u16(blob.data + 0x0Eu);
    if (declared_size < SSEQ_HEADER_MIN || declared_size > blob.size ||
        header_size < SSEQ_HEADER_MIN || header_size > declared_size ||
        section_count != 1u ||
        !range_ok(declared_size, header_size, SSEQ_BLOCK_HEADER))
        return -1;

    block_offset = header_size;
    if (memcmp(blob.data + block_offset, "DATA", 4u) != 0) return -1;
    section_size = read_u32(blob.data + block_offset + 4u);
    if (section_size < SSEQ_BLOCK_HEADER ||
        !range_ok(declared_size, block_offset, section_size))
        return -1;

    if (!range_ok(declared_size, block_offset + SSEQ_BLOCK_HEADER, 4u))
        return -1;
    data_offset = read_u32(blob.data + block_offset + SSEQ_BLOCK_HEADER);
    block_end = block_offset + section_size;
    if ((size_t)data_offset < block_offset + SSEQ_BLOCK_HEADER + 4u ||
        (size_t)data_offset >= block_end)
        return -1;

    sequence->data = blob.data;
    sequence->size = declared_size;
    sequence->data_offset = data_offset;
    sequence->data_end = block_end;
    sequence->tick_resolution = 48u;
    return 0;
}

int plat_sseq_decode_event(const PlatSseq *sequence, size_t offset,
                           PlatSseqEvent *event)
{
    const uint8_t *data;
    size_t end;
    uint8_t opcode;
    uint32_t value;
    size_t consumed;

    if (sequence == NULL || event == NULL || sequence->data == NULL ||
        offset < sequence->data_offset || offset >= sequence->data_end)
        return -1;

    memset(event, 0, sizeof(*event));
    data = sequence->data;
    end = sequence->data_end;
    opcode = data[offset];
    event->start = offset;

    if (opcode < 0x80u) {
        if (!range_ok(end, offset, 2u) ||
            read_varint(data, end, offset + 2u, &value, &consumed) != 0)
            return -1;
        event->type = PLAT_SSEQ_EVENT_NOTE;
        event->note = opcode;
        event->velocity = data[offset + 1u];
        event->duration = value;
        event->end = offset + 2u + consumed;
        return 0;
    }

    switch (opcode) {
    case 0x80u:
    case 0x81u:
        if (read_varint(data, end, offset + 1u, &value, &consumed) != 0)
            return -1;
        event->type = opcode == 0x80u
            ? PLAT_SSEQ_EVENT_REST : PLAT_SSEQ_EVENT_PROGRAM;
        event->duration = value;
        event->value = (int)value;
        event->end = offset + 1u + consumed;
        return 0;

    case 0x93u:
        if (!range_ok(end, offset, 5u)) return -1;
        event->type = PLAT_SSEQ_EVENT_OPEN_TRACK;
        event->track_no = data[offset + 1u];
        event->target = read_u24(data + offset + 2u);
        if (event->track_no >= SSEQ_EVENT_LIMIT ||
            event->target < sequence->data_offset ||
            event->target >= sequence->data_end) return -1;
        event->end = offset + 5u;
        return 0;

    case 0x94u:
    case 0x95u:
        if (!range_ok(end, offset, 4u)) return -1;
        event->type = opcode == 0x94u
            ? PLAT_SSEQ_EVENT_JUMP : PLAT_SSEQ_EVENT_CALL;
        event->target = read_u24(data + offset + 1u);
        if (event->target < sequence->data_offset ||
            event->target >= sequence->data_end) return -1;
        event->end = offset + 4u;
        return 0;

    case 0xFEu:
        if (!range_ok(end, offset, 3u)) return -1;
        event->type = PLAT_SSEQ_EVENT_ALLOC_TRACKS;
        event->track_mask = read_u16(data + offset + 1u);
        if ((event->track_mask & 0x0001u) == 0u) return -1;
        event->end = offset + 3u;
        return 0;

    case 0xFCu:
        event->type = PLAT_SSEQ_EVENT_LOOP_END;
        event->end = offset + 1u;
        return 0;
    case 0xFDu:
        event->type = PLAT_SSEQ_EVENT_RETURN;
        event->end = offset + 1u;
        return 0;
    case 0xFFu:
        event->type = PLAT_SSEQ_EVENT_END;
        event->end = offset + 1u;
        return 0;
    case 0xC3u:
    case 0xC4u:
        if (!range_ok(end, offset, 2u)) return -1;
        event->type = opcode == 0xC3u
            ? PLAT_SSEQ_EVENT_TRANSPOSE : PLAT_SSEQ_EVENT_OTHER;
        event->value = (int)(int8_t)data[offset + 1u];
        event->end = offset + 2u;
        return 0;
    case 0xE0u:
    case 0xE1u:
        if (!range_ok(end, offset, 3u)) return -1;
        event->type = opcode == 0xE1u
            ? PLAT_SSEQ_EVENT_TEMPO : PLAT_SSEQ_EVENT_OTHER;
        event->value = (int)read_u16(data + offset + 1u);
        event->end = offset + 3u;
        return 0;
    case 0xE3u:
        if (!range_ok(end, offset, 3u)) return -1;
        event->type = PLAT_SSEQ_EVENT_OTHER;
        event->value = (int)(int16_t)read_u16(data + offset + 1u);
        event->end = offset + 3u;
        return 0;
    default:
        break;
    }

    if ((opcode >= 0xB0u && opcode <= 0xB6u) ||
        (opcode >= 0xB8u && opcode <= 0xBDu)) {
        if (!range_ok(end, offset, 4u)) return -1;
        event->type = PLAT_SSEQ_EVENT_OTHER;
        event->argument = data[offset + 1u];
        event->value = (int)(int16_t)read_u16(data + offset + 2u);
        event->end = offset + 4u;
        return 0;
    }

    if (opcode >= 0xC0u && opcode <= 0xD6u) {
        if (!range_ok(end, offset, 2u)) return -1;
        event->value = data[offset + 1u];
        switch (opcode) {
        case 0xC0u: event->type = PLAT_SSEQ_EVENT_PAN; break;
        case 0xC1u: event->type = PLAT_SSEQ_EVENT_VOLUME; break;
        case 0xD5u: event->type = PLAT_SSEQ_EVENT_EXPRESSION; break;
        default: event->type = PLAT_SSEQ_EVENT_OTHER; break;
        }
        event->end = offset + 2u;
        return 0;
    }

    /*
     * Variable/random/conditional commands (A0-A2) are intentionally not
     * guessed. Their operand formats are not implemented yet; stop decoding
     * this track rather than interpreting arbitrary payload bytes as opcodes.
     */
    return -1;
}

int plat_sseq_track_starts(const PlatSseq *sequence,
                           PlatSseqTrackStart *tracks, size_t capacity,
                           uint16_t *allocated_mask)
{
    PlatSseqTrackStart local[SSEQ_EVENT_LIMIT];
    size_t count = 0u;
    size_t offset;
    size_t header_end;
    uint16_t mask = 0u;

    if (allocated_mask != NULL) *allocated_mask = 0u;
    if (sequence == NULL || tracks == NULL || capacity == 0u ||
        sequence->data == NULL) return -1;

    offset = sequence->data_offset;
    header_end = offset;
    for (;;) {
        PlatSseqEvent event;
        size_t i;
        if (plat_sseq_decode_event(sequence, offset, &event) != 0) break;
        if (event.type == PLAT_SSEQ_EVENT_ALLOC_TRACKS) {
            mask = event.track_mask;
            header_end = event.end;
            offset = event.end;
            continue;
        }
        if (event.type == PLAT_SSEQ_EVENT_OPEN_TRACK) {
            for (i = 0u; i < count; i++) {
                if (local[i].track_no == event.track_no) break;
            }
            if (i == count) {
                if (count >= SSEQ_EVENT_LIMIT) return -1;
                local[count].track_no = event.track_no;
                local[count].offset = event.target;
                count++;
            } else {
                local[i].offset = event.target;
            }
            header_end = event.end;
            offset = event.end;
            continue;
        }
        break;
    }

    {
        size_t i;
        for (i = 0u; i < count; i++) {
            if (local[i].track_no == 0u) {
                local[i].offset = (uint32_t)header_end;
                break;
            }
        }
        if (i == count) {
            if (count >= SSEQ_EVENT_LIMIT) return -1;
            local[count].track_no = 0u;
            local[count].offset = (uint32_t)header_end;
            count++;
        }
    }

    if (count > capacity) return -1;
    memcpy(tracks, local, count * sizeof(local[0]));
    if (allocated_mask != NULL) *allocated_mask = mask;
    return (int)count;
}
