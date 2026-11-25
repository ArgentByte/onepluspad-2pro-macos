// SPDX-License-Identifier: BSD-2-Clause-Patent
// Linux reference: fs/pstore/pmsg.c and fs/pstore/ram_core.c at
// 658c139dd9f3f51acd019545febb65f7a7956be2. A full-capacity write can wrap at any byte.
#include <stddef.h>
#include <stdint.h>

enum { HEADER = 12, RECORD = 32, PERIOD = 2 * RECORD, GROUPS = 17, WINDOW = (GROUPS + 1) * PERIOD - 1 };

static uint32_t crc32(const uint8_t *bytes, unsigned length)
{
    uint32_t crc = ~0u;
    for (unsigned i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static int decode(const uint8_t *samples, uint8_t *record)
{
    static const uint8_t prefix[] = {'E', 'R', 'H', 'A', 'I', 'B', 'T', '1', 1, 1, 0, 0};
    for (unsigned pos = 0; pos < RECORD; ++pos) {
        uint8_t value = 0;
        for (unsigned bit = 0; bit < 8; ++bit) {
            unsigned ones = 0, zeros = 0;
            uint8_t mask = 1u << bit;
            for (unsigned group = 0; group < GROUPS; ++group) {
                const uint8_t *p = samples + group * PERIOD + pos;
                if ((*p ^ p[RECORD]) & mask) {
                    if (*p & mask) ++ones;
                    else ++zeros;
                }
            }
            if (ones > GROUPS / 2) value |= mask;
            else if (zeros <= GROUPS / 2) return 0;
        }
        if (pos < sizeof(prefix) && value != prefix[pos]) return 0;
        record[pos] = value;
    }
    const uint8_t *c = record + RECORD - 4;
    uint32_t saved = (uint32_t)c[0] | ((uint32_t)c[1] << 8) | ((uint32_t)c[2] << 16) | ((uint32_t)c[3] << 24);
    return saved == crc32(record, RECORD - 4);
}

static int window(const volatile uint8_t *data, uint8_t *record)
{
    uint8_t bytes[WINDOW];
    for (unsigned i = 0; i < WINDOW; ++i) bytes[i] = data[i];
    for (unsigned phase = 0; phase < PERIOD; ++phase)
        if (decode(bytes + phase, record)) return 1;
    return 0;
}

extern void selector_flush(volatile uint8_t *base, size_t size);

int consume_request(volatile uint8_t *zone, size_t size)
{
    if (size < HEADER + 2 * WINDOW) return 0;
    uint8_t a[RECORD], b[RECORD];
    volatile uint8_t *data = zone + HEADER;
    // At most one window crosses the seam between the end and start of the user's write.
    int first = window(data, a);
    int second = window(data + (size - HEADER) / 2, b);
    if (!first && !second) return 0;
    if (first && second)
        for (unsigned i = 0; i < RECORD; ++i)
            if (a[i] != b[i]) return 0;

    // Keep the ramoops signature. Clear the producer indices as well as every copy.
    for (size_t i = 4; i < size; ++i) zone[i] = 0;
    selector_flush(zone, size);
    for (size_t i = 4; i < size; ++i)
        if (zone[i]) return 0;
    return 1;
}

int selector_consume(void)
{
    return consume_request((volatile uint8_t *)(uintptr_t)PMSG_BASE, PMSG_SIZE);
}
