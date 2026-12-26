// Header-only helpers for Native ABI v17. Use from game-thread callbacks.
// Copy calls split at the host's 4096-byte limit. They return zero on
// success. A failed transfer may have copied a prefix of the buffer.
#ifndef RELINK_SDK_GUEST_BUFFER_H
#define RELINK_SDK_GUEST_BUFFER_H
#include "mod_native.h"

static inline int rm_guest_span_valid(uint32_t address, size_t size) {
    return size == 0 || (address != 0 && size - 1 <= UINT32_MAX - address);
}

static inline int rm_guest_buffer_read(const RmHostApi *api, uint32_t address,
                                       void *dst, size_t size) {
    if (!size) return 0;
    if (!api || !dst || !api->guest_read_bytes || !rm_guest_span_valid(address, size)) return -1;
    uint8_t *p = (uint8_t *)dst;
    while (size) {
        int n = size > 4096 ? 4096 : (int)size;
        int status = api->guest_read_bytes(api, address, p, n);
        if (status) return status;
        size -= n;
        p += n;
        address += (uint32_t)n;
    }
    return 0;
}

static inline int rm_guest_buffer_write(const RmHostApi *api, uint32_t address,
                                        const void *src, size_t size) {
    if (!size) return 0;
    if (!api || !src || !api->guest_write_bytes || !rm_guest_span_valid(address, size)) return -1;
    const uint8_t *p = (const uint8_t *)src;
    while (size) {
        int n = size > 4096 ? 4096 : (int)size;
        int status = api->guest_write_bytes(api, address, p, n);
        if (status) return status;
        size -= n;
        p += n;
        address += (uint32_t)n;
    }
    return 0;
}

// Relocate little-endian, nonzero relative u32 offsets in a newly allocated
// asset. Callers describe the pointer fields, so host code does not depend
// on game-specific MOD/LMT structures. Never publish a partial upload.
// The caller owns the returned block and frees it after the last consumer.
static inline uint32_t rm_guest_upload_relative(const RmHostApi *api, const void *bytes,
                                                uint32_t size, const uint32_t *fields,
                                                size_t count) {
    if (!api || !bytes || !size || (count && (!fields || size < 4)) ||
        !api->guest_alloc || !api->guest_free || !api->guest_write_u32) return 0;
    const uint8_t *p = (const uint8_t *)bytes;
    uint32_t base = api->guest_alloc(api, size);
    if (!base) return 0;
    if (rm_guest_buffer_write(api, base, p, size)) goto fail;
    for (size_t i = 0; i < count; ++i) {
        uint32_t at = fields[i];
        if (at > size - 4) goto fail;
        uint32_t off = (uint32_t)p[at] | (uint32_t)p[at+1] << 8 |
                       (uint32_t)p[at+2] << 16 | (uint32_t)p[at+3] << 24;
        if (off >= size) goto fail;
        if (off && api->guest_write_u32(api, base + at, base + off)) goto fail;
    }
    return base;
fail:
    api->guest_free(api, base);
    return 0;
}
#endif
