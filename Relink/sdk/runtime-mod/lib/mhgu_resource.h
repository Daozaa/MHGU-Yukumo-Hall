// Non-owning lookup for an already resident MHGU 1.4.0 cResource.
// See runtime/nvn/frame_report.c for the manager layout. Do not call
// getResource for frame-by-frame inspection: it can retain the resource.
// The caller must never release the borrowed pointer. Do not keep it
// across scene changes. Revalidate a cached pointer before each use.
#ifndef RELINK_SDK_MHGU_RESOURCE_H
#define RELINK_SDK_MHGU_RESOURCE_H
#include "guest_buffer.h"
#include <string.h>

static inline int rm_mhgu_resource_matches(const RmHostApi *api, uint32_t r,
                                            const char *path, uint32_t type) {
    uint32_t magic, tag;
    char name[64];
    return api && api->guest_read_u32 && api->guest_read_bytes && path && r && !(r & 3) && rm_guest_span_valid(r, 0x60) &&
           !api->guest_read_u32(api, r + 4, &magic) && (magic & 0xffff) == 0x5253 &&
           !api->guest_read_u32(api, r + 0x5c, &tag) && type == tag &&
           !api->guest_read_bytes(api, r + 8, name, sizeof name) &&
           memchr(name, 0, sizeof name) && !strcmp(name, path);
}

// Relink's enlarged GU resource table is described by restable.inc. Check
// the live table offset and byte count so older hosts can keep using stock GU.
static inline int rm_mhgu_resource_table_layout(const RmHostApi *api) {
    uint32_t words[2];
    if (!api || !api->guest_read_bytes ||
        api->guest_read_bytes(api, 0xdc6f48u, words, sizeof words)) return 0;
    if (words[0] == 0xe3a00a2du && words[1] == 0xe3a0190fu) return 2;
    if (words[0] == 0xe3040034u && words[1] == 0xe3a01a0fu) return 1;
    return 0;
}

static inline uint32_t rm_mhgu_resource_borrow(const RmHostApi *api, uint32_t manager,
                                               const char *path, uint32_t type) {
    if (!path || !manager) return 0;
    int layout = rm_mhgu_resource_table_layout(api);
    if (layout == 2) {
        // The new buckets are spread across three banks. This is the GU
        // resource-path CRC and probe order used by the host's scene SDK.
        if (!rm_guest_span_valid(manager, 0x69000u)) return 0;
        uint32_t hash = UINT32_MAX;
        for (const unsigned char *ch = (const unsigned char *)path; *ch; ++ch) {
            hash ^= *ch;
            for (int bit = 0; bit < 8; ++bit)
                hash = (hash >> 1) ^ ((0u - (hash & 1u)) & 0xedb88320u);
        }
        for (uint32_t j = 0; j < 3 * 33; ++j) {
            uint32_t bucket = ((hash & 4095u) + 4096u * (j % 3) + j / 3) % 12288u;
            uint32_t slots[5];
            if (api->guest_read_bytes(api, manager + 0x2d000u + 20u * bucket,
                                      slots, sizeof slots)) return 0;
            for (uint32_t i = 0; i < 5; ++i) {
                uint32_t r = slots[i], key;
                if (r >= 0x08000000u && !(r & 3) && rm_guest_span_valid(r, 0x60) &&
                    api->guest_read_u32 && !api->guest_read_u32(api, r + 0x58, &key) &&
                    key == hash && rm_mhgu_resource_matches(api, r, path, type)) return r;
            }
        }
        return 0;
    }
    if (layout != 1) return 0;

    uint32_t page[1024];
    const uint32_t end = 0x4034u + 15360u * sizeof(uint32_t);
    if (!rm_guest_span_valid(manager, end)) return 0;
    for (uint32_t off = 0x4034u; off < end; off += sizeof page) {
        uint32_t n = end - off;
        if (n > sizeof page) n = sizeof page;
        if (rm_guest_buffer_read(api, manager + off, page, n)) return 0;
        for (uint32_t i = 0; i < n/4; ++i) {
            uint32_t r = page[i];
            if (r >= 0x08000000u && !(r & 3) && rm_mhgu_resource_matches(api,r,path,type))
                return r;
        }
    }
    return 0;
}
#endif
