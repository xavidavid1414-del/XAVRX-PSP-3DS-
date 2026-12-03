#include "psp_pbp.h"

#include <stdio.h>
#include <string.h>
#include <limits.h>

#define PSP_PBP_HEADER_SIZE 40

static uint32_t readLE32(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

PSPPBPError pspPbpInspect(const char *path, PSPPBPInfo *info) {
    if (!path || !info)
        return PSP_PBP_ERROR_ARGUMENT;

    memset(info, 0, sizeof(*info));

    FILE *file = fopen(path, "rb");
    if (!file)
        return PSP_PBP_ERROR_OPEN;

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return PSP_PBP_ERROR_READ;
    }

    long length = ftell(file);
    if (length < PSP_PBP_HEADER_SIZE || (unsigned long)length > UINT32_MAX) {
        fclose(file);
        return PSP_PBP_ERROR_HEADER;
    }

    uint8_t header[PSP_PBP_HEADER_SIZE];
    if (fseek(file, 0, SEEK_SET) != 0 ||
        fread(header, 1, sizeof(header), file) != sizeof(header)) {
        fclose(file);
        return PSP_PBP_ERROR_READ;
    }
    fclose(file);

    if (memcmp(header, "\\0PBP", 4) != 0)
        return PSP_PBP_ERROR_FORMAT;

    info->version = readLE32(header + 4);
    info->fileSize = (uint32_t)length;

    uint32_t previous = PSP_PBP_HEADER_SIZE;
    for (unsigned i = 0; i < PSP_PBP_SECTION_COUNT; i++) {
        uint32_t offset = readLE32(header + 8 + i * 4);
        if (offset < previous || offset > info->fileSize)
            return PSP_PBP_ERROR_FORMAT;

        info->offsets[i] = offset;
        previous = offset;
    }

    for (unsigned i = 0; i < PSP_PBP_SECTION_COUNT; i++) {
        uint32_t end = (i + 1 < PSP_PBP_SECTION_COUNT)
            ? info->offsets[i + 1] : info->fileSize;
        if (end < info->offsets[i])
            return PSP_PBP_ERROR_FORMAT;
        info->sizes[i] = end - info->offsets[i];
    }

    return PSP_PBP_OK;
}
