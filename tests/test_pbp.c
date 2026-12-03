#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "psp_pbp.h"

#define PBP_FILE "xavrx_test_fixture.pbp"
static int failures;
#define CHECK(expr, label) do { \
    if (!(expr)) { fprintf(stderr, "FAIL: %s\n", label); failures++; } \
} while (0)

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static int make_fixture(int valid_magic, int valid_offsets) {
    uint8_t bytes[72];
    memset(bytes, 0, sizeof(bytes));
    bytes[0] = valid_magic ? 0 : 'X';
    bytes[1] = 'P'; bytes[2] = 'B'; bytes[3] = 'P';
    put32(bytes + 4, 0x00010000);
    for (unsigned i = 0; i < PSP_PBP_SECTION_COUNT; i++)
        put32(bytes + 8 + i * 4, 40 + i * 4);
    if (!valid_offsets)
        put32(bytes + 8 + 3 * 4, 20);
    FILE *f = fopen(PBP_FILE, "wb");
    if (!f) return 0;
    int ok = fwrite(bytes, 1, sizeof(bytes), f) == sizeof(bytes);
    if (fclose(f) != 0) ok = 0;
    return ok;
}
static void test_valid_pbp(void) {
    PSPPBPInfo info;
    CHECK(make_fixture(1, 1), "create valid PBP fixture");
    CHECK(pspPbpInspect(PBP_FILE, &info) == PSP_PBP_OK,
          "accept valid PBP header");
    CHECK(info.version == 0x00010000, "read PBP version");
    CHECK(info.fileSize == 72, "read PBP file size");
    CHECK(info.offsets[0] == 40 && info.sizes[0] == 4,
          "calculate PARAM.SFO section");
    CHECK(info.offsets[6] == 64 && info.sizes[6] == 4,
          "calculate DATA.PSP section");
    CHECK(info.offsets[7] == 68 && info.sizes[7] == 4,
          "calculate DATA.PSAR section");
}
static void test_invalid_magic_and_offsets(void) {
    PSPPBPInfo info;
    CHECK(make_fixture(0, 1), "create bad magic fixture");
    CHECK(pspPbpInspect(PBP_FILE, &info) == PSP_PBP_ERROR_FORMAT,
          "reject invalid PBP magic");
    CHECK(make_fixture(1, 0), "create invalid offset fixture");
    CHECK(pspPbpInspect(PBP_FILE, &info) == PSP_PBP_ERROR_FORMAT,
          "reject decreasing section offsets");
}
int main(void) {
    test_valid_pbp();
    test_invalid_magic_and_offsets();
    remove(PBP_FILE);
    if (failures) {
        fprintf(stderr, "%d PBP test(s) failed.\n", failures);
        return 1;
    }
    puts("XAVRX PBP parser tests: all passed.");
    return 0;
}
