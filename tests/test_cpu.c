#include <stdio.h>
#include <stdint.h>
#include "psp_cpu.h"

static int failures = 0;

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL: %s\n", message); \
        failures++; \
    } \
} while (0)

static void test_basic_alu(void) {
    PSPMemory memory;
    PSPCPU cpu;
    CHECK(pspMemoryInit(&memory), "memory initializes");
    if (!memory.initialized) return;

    const uint32_t program[] = {
        0x2408000A, /* addiu t0, zero, 10 */
        0x24090014, /* addiu t1, zero, 20 */
        0x01095021, /* addu  t2, t0, t1 */
        0x0000000D  /* break */
    };
    const uint32_t entry = PSP_RAM_BASE + 0x1000;
    CHECK(pspMemoryLoad(&memory, entry, program, sizeof(program)),
          "load ALU test program");

    pspCpuReset(&cpu, entry);
    CHECK(pspCpuRun(&cpu, &memory, 16) == 0, "run ALU test program");
    CHECK(cpu.halted, "BREAK halts CPU");
    CHECK(cpu.exception == 4, "BREAK exception is reported");
    CHECK(cpu.r[10] == 30, "ADDU computes 10 + 20 = 30");
    CHECK(cpu.instructions == 4, "four instructions execute");

    pspMemoryDestroy(&memory);
}

static void test_branch_delay_slot(void) {
    PSPMemory memory;
    PSPCPU cpu;
    CHECK(pspMemoryInit(&memory), "memory initializes for branch test");
    if (!memory.initialized) return;

    const uint32_t program[] = {
        0x10000002, /* beq zero, zero, +2 */
        0x24080005, /* delay slot: addiu t0, zero, 5 */
        0x24080009, /* skipped: addiu t0, zero, 9 */
        0x0000000D  /* target: break */
    };
    const uint32_t entry = PSP_RAM_BASE + 0x2000;
    CHECK(pspMemoryLoad(&memory, entry, program, sizeof(program)),
          "load branch test program");

    pspCpuReset(&cpu, entry);
    CHECK(pspCpuRun(&cpu, &memory, 16) == 0, "run branch test program");
    CHECK(cpu.halted && cpu.exception == 4, "branch reaches BREAK target");
    CHECK(cpu.r[8] == 5, "branch delay-slot instruction executes");
    CHECK(cpu.instructions == 3, "skipped instruction is not executed");

    pspMemoryDestroy(&memory);
}

static void test_memory_bounds(void) {
    PSPMemory memory;
    uint32_t value = 0;
    CHECK(pspMemoryInit(&memory), "memory initializes for bounds test");
    if (!memory.initialized) return;

    CHECK(pspMemoryWrite32(&memory, PSP_RAM_BASE + 0x100, 0x12345678),
          "write 32-bit memory value");
    CHECK(pspMemoryRead32(&memory, PSP_RAM_BASE + 0x100, &value),
          "read 32-bit memory value");
    CHECK(value == 0x12345678, "memory round-trip preserves value");
    CHECK(!pspMemoryRead32(&memory, PSP_RAM_BASE + PSP_RAM_SIZE - 2, &value),
          "out-of-range read is rejected");

    pspMemoryDestroy(&memory);
}


static uint32_t enc_special2(unsigned rs, unsigned rt, unsigned rd, unsigned funct) {
    return (0x1Cu << 26) | (rs << 21) | (rt << 16) | (rd << 11) | funct;
}
static uint32_t enc_special3(unsigned rs, unsigned rt, unsigned rd, unsigned shamt, unsigned funct) {
    return (0x1Fu << 26) | (rs << 21) | (rt << 16) | (rd << 11) | (shamt << 6) | funct;
}
static void test_allegrex_extensions(void) {
    PSPMemory memory;
    PSPCPU cpu;
    CHECK(pspMemoryInit(&memory), "memory initializes for Allegrex tests");
    if (!memory.initialized) return;

    const uint32_t entry = PSP_RAM_BASE + 0x3000;
    const uint32_t program[] = {
        0x3C081234, /* lui t0, 0x1234 */
        0x35085678, /* ori t0, t0, 0x5678 */
        (1u << 21) | (8u << 16) | (9u << 11) | (8u << 6) | 0x02, /* rotr t1,t0,8 */
        0x240A0006, /* addiu t2,zero,6 */
        0x240B0007, /* addiu t3,zero,7 */
        enc_special2(10, 11, 12, 0x02), /* mul t4,t2,t3 */
        enc_special2(10, 11, 17, 0x00), /* madd s1,t2,t3 */
        enc_special2(10, 11, 17, 0x04), /* msub s1,t2,t3 */
        enc_special2(10, 11, 18, 0x2C), /* max s2,t2,t3 */
        enc_special2(10, 11, 19, 0x2D), /* min s3,t2,t3 */
        enc_special2(12, 0, 13, 0x20), /* clz t5,t4 */
        enc_special2(0, 0, 14, 0x21), /* clo t6,zero */
        enc_special3(12, 15, 7, 1, 0x00), /* ext t7,t4,1,8 */
        enc_special3(10, 16, 15, 8, 0x04), /* ins s0,t7,8,9 */
        0x0000000D
    };
    CHECK(pspMemoryLoad(&memory, entry, program, sizeof(program)),
          "load Allegrex extension program");
    pspCpuReset(&cpu, entry);
    CHECK(pspCpuRun(&cpu, &memory, 32) == 0, "execute Allegrex extension program");
    CHECK(cpu.r[9] == 0x78123456u, "ROTR rotates right by immediate");
    CHECK(cpu.r[12] == 42, "SPECIAL2 MUL computes product");
    CHECK(cpu.hi == 0 && cpu.lo == 0, "SPECIAL2 MADD/MSUB accumulate and subtract product");
    CHECK(cpu.r[18] == 7 && cpu.r[19] == 6, "SPECIAL2 MAX/MIN compare signed values");
    CHECK(cpu.r[13] == 26, "SPECIAL2 CLZ counts leading zeroes");
    CHECK(cpu.r[14] == 0, "SPECIAL2 CLO counts leading ones");
    CHECK(cpu.r[15] == ((42u & 0x1FEu) >> 1), "SPECIAL3 EXT extracts bitfield");
    CHECK(cpu.r[16] == ((0u & ~(0xFFu << 8)) | ((6u << 8) & (0xFFu << 8))),
          "SPECIAL3 INS inserts bitfield");
    pspMemoryDestroy(&memory);
}

int main(void) {
    test_basic_alu();
    test_branch_delay_slot();
    test_memory_bounds();
    test_allegrex_extensions();

    if (failures) {
        fprintf(stderr, "%d test(s) failed.\n", failures);
        return 1;
    }

    puts("XAVRX native core tests: all passed.");
    return 0;
}
