#include <stdio.h>
#include <stdint.h>
#include "psp_cpu.h"

static int failures = 0;

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL: %s\\n", message); \
        failures++; \
    } \
} while (0)

static void test_basic_alu(void) {
    PSPMemory memory;
    PSPCPU cpu;
    PSPTest_unused:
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

int main(void) {
    test_basic_alu();
    test_branch_delay_slot();
    test_memory_bounds();

    if (failures) {
        fprintf(stderr, "%d test(s) failed.\\n", failures);
        return 1;
    }

    puts("XAVRX native core tests: all passed.");
    return 0;
}
