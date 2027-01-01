// Build with -Iruntime -Isdk/runtime-mod/lib. No game assets required.
#include "mhgu_resource.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { BASE = 4096, SIZE = 8205 };
static uint8_t memory[SIZE];
static unsigned calls, allocations, failure;
static uint32_t allocate(const RmHostApi *api, uint32_t n) {
    (void)api;
    assert(!allocations && n <= SIZE);
    allocations++;
    return BASE;
}
static int release(const RmHostApi *api, uint32_t addr) {
    (void)api;
    assert(allocations == 1 && addr == BASE);
    allocations--;
    return 0;
}
static int write_bytes(const RmHostApi *api, uint32_t addr, const void *p, int n) {
    (void)api;
    assert(n > 0 && n <= 4096 && addr >= BASE && addr + n <= BASE + SIZE);
    if (++calls == failure) return -7;
    memcpy(memory + addr - BASE, p, (size_t)n);
    return 0;
}
static int write_word(const RmHostApi *api, uint32_t addr, uint32_t value) {
    return write_bytes(api, addr, &value, 4);
}
static int read_bytes(const RmHostApi *api, uint32_t addr, void *p, int n) {
    (void)api;
    assert(n > 0 && n <= 4096 && addr >= BASE && addr + n <= BASE + SIZE);
    if (++calls == failure) return -7;
    memcpy(p, memory + addr - BASE, (size_t)n);
    return 0;
}
enum { MANAGER = 0x08030000u, RESOURCE = 0x08100000u };
static uint8_t manager[0x69000], resource[96];
static uint32_t table_instructions[2];
static int read_res(const RmHostApi *api, uint32_t addr, void *p, int n) {
    (void)api;
    assert(n > 0 && n <= 4096);
    if (addr >= RESOURCE && addr + n <= RESOURCE + sizeof resource)
        memcpy(p, resource + addr - RESOURCE, (size_t)n);
    else if (addr >= MANAGER && addr + n <= MANAGER + sizeof manager)
        memcpy(p, manager + addr - MANAGER, (size_t)n);
    else if (addr == 0xdc6f48u && n == sizeof table_instructions)
        memcpy(p, table_instructions, sizeof table_instructions);
    else return -1;
    return 0;
}
static int read_word(const RmHostApi *api, uint32_t addr, uint32_t *out) {
    return read_res(api, addr, out, 4);
}
static void test_resource(void) {
    RmHostApi api = {0};
    api.guest_read_bytes = read_res;
    api.guest_read_u32 = read_word;
    uint32_t addr = RESOURCE, magic = 0x5253, tag = 0x58a15856;
    const uint32_t path_crc = 0x3d836c96;
    const size_t stock_slot = 0x4034 + 4 * 15359;
    const size_t expanded_slot = 0x64ce4; // path "stage", probe 47, third bank
    memcpy(manager + stock_slot, &addr, 4);
    memcpy(manager + expanded_slot, &addr, 4);
    memcpy(resource + 4, &magic, 4);
    memcpy(resource + 8, "stage", 6);
    memcpy(resource + 0x58, &path_crc, 4);
    memcpy(resource + 0x5c, &tag, 4);
    assert(!rm_mhgu_resource_borrow(&api, MANAGER, "stage", tag));
    table_instructions[0] = 0xe3040034u;
    table_instructions[1] = 0xe3a01a0fu;
    assert(rm_mhgu_resource_borrow(&api, MANAGER, "stage", tag) == addr);
    memset(manager + stock_slot, 0, 4);
    assert(!rm_mhgu_resource_borrow(&api, MANAGER, "stage", tag));
    table_instructions[0] = 0xe3a00a2du;
    table_instructions[1] = 0xe3a0190fu;
    assert(rm_mhgu_resource_borrow(&api, MANAGER, "stage", tag) == addr);
    assert(!rm_mhgu_resource_borrow(&api, MANAGER, "stage", tag+1));
    assert(!rm_mhgu_resource_borrow(&api, MANAGER, "other", tag));
    memset(resource+8, 'a', 64);
    assert(!rm_mhgu_resource_matches(&api, addr, "stage", tag));
    resource[4] = 0;
    assert(!rm_mhgu_resource_borrow(&api, MANAGER, "stage", tag));
}
int main(void) {
    test_resource();
    RmHostApi api = {0};
    api.guest_alloc = allocate;
    api.guest_free = release;
    api.guest_write_bytes = write_bytes;
    api.guest_read_bytes = read_bytes;
    api.guest_write_u32 = write_word;
    uint8_t bytes[SIZE] = {0}, result[SIZE] = {0};
    bytes[0] = 16;
    bytes[SIZE-1] = 97;
    assert(!rm_guest_buffer_read(&api, 0, NULL, 0));
    assert(rm_guest_buffer_write(&api, UINT32_MAX, bytes, 2) != 0);
    assert(!calls);
    assert(!rm_guest_buffer_write(&api, BASE, bytes, SIZE));
    assert(!rm_guest_buffer_read(&api, BASE, result, SIZE));
    assert(calls == 6 && !memcmp(result, bytes, SIZE));
    uint32_t fields[] = {0, 4};
    assert(rm_guest_upload_relative(&api, bytes, SIZE, fields, 2) == BASE);
    uint32_t relocated[2];
    memcpy(relocated, memory, sizeof relocated);
    assert(relocated[0] == BASE + 16 && !relocated[1]);
    release(&api, BASE);
    for (unsigned i = 1; i <= 4; ++i) {
        failure = calls+i;
        assert(!rm_guest_upload_relative(&api, bytes, SIZE, fields, 2));
        assert(!allocations);
    }
    failure = 0;
    fields[1] = SIZE-3;
    assert(!rm_guest_upload_relative(&api, bytes, SIZE, fields, 2));
    bytes[2] = 255;
    assert(!rm_guest_upload_relative(&api, bytes, SIZE, fields, 1));
    assert(!allocations);
    puts("guest buffer tests passed");
}
