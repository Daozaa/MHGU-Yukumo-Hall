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

static inline uint32_t rm_mhgu_resource_borrow(const RmHostApi *api, uint32_t manager,
                                                const char *path, uint32_t type) {
    uint32_t page[1024];
    const uint32_t end = 0x33cf0;
    if (!api || !path || !manager || !rm_guest_span_valid(manager, end)) return 0;
    for (uint32_t off = 0x40; off < end; off += sizeof page) {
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
