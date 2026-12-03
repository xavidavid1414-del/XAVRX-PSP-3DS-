#include "psp_memory.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void check_alias(PSPMemory *memory, uint32_t alias) {
    const uint32_t offset = 0x00123450u;
    const uint32_t value = 0xA1B2C3D4u;
    assert(pspMemoryWrite32(memory, alias + offset, value));

    uint32_t readback = 0;
    const uint32_t aliases[] = {
        0x08000000u, 0x48000000u, 0x88000000u, 0xA8000000u
    };
    for (unsigned i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++) {
        assert(pspMemoryRead32(memory, aliases[i] + offset, &readback));
        assert(readback == value);
    }
}

int main(void) {
    PSPMemory memory;
    assert(pspMemoryInit(&memory));

    check_alias(&memory, 0x08000000u);
    check_alias(&memory, 0x48000000u);
    check_alias(&memory, 0x88000000u);
    check_alias(&memory, 0xA8000000u);

    assert(pspMemoryTranslate(&memory, 0x08000000u + PSP_RAM_SIZE - 4, 4));
    assert(!pspMemoryTranslate(&memory, 0x08000000u + PSP_RAM_SIZE - 3, 4));
    assert(!pspMemoryTranslate(&memory, 0x09000000u, 1));
    assert(!pspMemoryTranslate(&memory, 0xA8000000u + PSP_RAM_SIZE, 1));

    pspMemoryDestroy(&memory);
    puts("PSP memory alias tests passed");
    return 0;
}
