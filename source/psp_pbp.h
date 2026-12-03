#ifndef PSP_PBP_H
#define PSP_PBP_H

#include <stdint.h>

#define PSP_PBP_SECTION_COUNT 8

typedef struct {
    uint32_t version;
    uint32_t fileSize;
    uint32_t offsets[PSP_PBP_SECTION_COUNT];
    uint32_t sizes[PSP_PBP_SECTION_COUNT];
} PSPPBPInfo;

typedef enum {
    PSP_PBP_OK = 0,
    PSP_PBP_ERROR_ARGUMENT = -1,
    PSP_PBP_ERROR_OPEN = -2,
    PSP_PBP_ERROR_HEADER = -3,
    PSP_PBP_ERROR_FORMAT = -4,
    PSP_PBP_ERROR_READ = -5
} PSPPBPError;

PSPPBPError pspPbpInspect(const char *path, PSPPBPInfo *info);

#endif
