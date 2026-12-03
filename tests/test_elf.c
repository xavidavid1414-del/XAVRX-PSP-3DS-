#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "psp_elf.h"

#define TEST_FILE "xavrx_test_fixture.elf"
static int failures;

#define CHECK(expr, label) do { \
    if (!(expr)) { fprintf(stderr, "FAIL: %s\n", label); failures++; } \
} while (0)

static void put16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static int write_fixture(uint32_t address, uint32_t memory_size,
                         int valid_magic) {
    uint8_t elf[0x104];
    memset(elf, 0, sizeof(elf));
    elf[0] = valid_magic ? 0x7f : 0;
    elf[1] = 'E'; elf[2] = 'L'; elf[3] = 'F';
    elf[4] = 1; elf[5] = 1; elf[6] = 1;
    put16(elf + 16, 2);
    put16(elf + 18, 8);
    put32(elf + 20, 1);
    put32(elf + 24, address);
    put32(elf + 28, 52);
    put16(elf + 40, 52);
    put16(elf + 42, 32);
    put16(elf + 44, 1);
    put32(elf + 52, 1);
    put32(elf + 56, 0x100);
    put32(elf + 60, address);
    put32(elf + 64, address);
    put32(elf + 68, 4);
    put32(elf + 72, memory_size);
    put32(elf + 76, 5);
    put32(elf + 80, 0x1000);
    put32(elf + 0x100, 0x0000000d);
    FILE *f = fopen(TEST_FILE, "wb");
    if (!f) return 0;
    int ok = fwrite(elf, 1, sizeof(elf), f) == sizeof(elf);
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static void test_valid_load_and_bss(void) {
    PSPMemory memory;
    PSPELFInfo info;
    CHECK(pspMemoryInit(&memory), "allocate PSP RAM");
    if (!memory.initialized) return;

    CHECK(write_fixture(PSP_RAM_BASE + 0x1000, 8, 1),
          "write valid ELF fixture");
    CHECK(pspElfInspect(TEST_FILE, &info) == PSP_ELF_OK,
          "inspect valid MIPS ELF");
    CHECK(info.segmentCount == 1, "one loadable segment detected");
    CHECK(info.entryPoint == PSP_RAM_BASE + 0x1000,
          "entry point is retained");
    CHECK(pspElfLoad(TEST_FILE, &memory, &info) == PSP_ELF_OK,
          "load valid ELF segment");

    uint32_t instruction = 0xffffffff;
    CHECK(pspMemoryRead32(&memory, PSP_RAM_BASE + 0x1000, &instruction),
          "read loaded instruction");
    CHECK(instruction == 0x0000000d, "ELF bytes are loaded correctly");
    CHECK(memory.ram[0x1004] == 0 && memory.ram[0x1005] == 0 &&
          memory.ram[0x1006] == 0 && memory.ram[0x1007] == 0,
          "BSS tail is zero initialized");

    pspMemoryDestroy(&memory);
}

static void test_reject_bad_magic(void) {
    PSPELFInfo info;
    CHECK(write_fixture(PSP_RAM_BASE + 0x1000, 8, 0),
          "write malformed ELF fixture");
    CHECK(pspElfInspect(TEST_FILE, &info) == PSP_ELF_ERROR_FORMAT,
          "reject invalid ELF magic");
}

static void test_reject_out_of_range_segment(void) {
    PSPMemory memory;
    PSPELFInfo info;
    CHECK(pspMemoryInit(&memory), "allocate RAM for range test");
    if (!memory.initialized) return;

    CHECK(write_fixture(PSP_RAM_BASE + PSP_RAM_SIZE - 4, 8, 1),
          "write out-of-range ELF fixture");
    CHECK(pspElfInspect(TEST_FILE, &info) == PSP_ELF_OK,
          "ELF structure itself is valid");
    CHECK(pspElfLoad(TEST_FILE, &memory, &info) == PSP_ELF_ERROR_MEMORY,
          "reject segment outside PSP RAM");

    pspMemoryDestroy(&memory);
}

int main(void) {
    test_valid_load_and_bss();
    test_reject_bad_magic();
    test_reject_out_of_range_segment();
    remove(TEST_FILE);

    if (failures) {
        fprintf(stderr, "%d ELF test(s) failed.\n", failures);
        return 1;
    }
    puts("XAVRX ELF loader tests: all passed.");
    return 0;
}
