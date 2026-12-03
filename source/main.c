
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <ctype.h>

#include "psp_core.h"
#include "psp_elf.h"
#include "psp_pbp.h"

#define MAX_GAMES 20
#define NAME_SIZE 128
#define SECTOR_SIZE 2048

static PrintConsole topScreen, bottomScreen;

static char games[MAX_GAMES][NAME_SIZE];
static char isoInfo[700];
static char cpuTestInfo[500] = "Prueba pendiente.";

static int gameCount = 0;
static int selected = 0;
static int page = 0;

static const char *options[] = {
    "BIBLIOTECA PSP",
    "PRUEBA CARGADOR ELF",
    "CONFIGURACION",
    "ACERCA DE XAVRX"
};

static unsigned int readLE16(const unsigned char *p)
{
    return (unsigned int)p[0] |
           ((unsigned int)p[1] << 8);
}

static unsigned int readLE32(const unsigned char *p)
{
    return (unsigned int)p[0] |
           ((unsigned int)p[1] << 8) |
           ((unsigned int)p[2] << 16) |
           ((unsigned int)p[3] << 24);
}

static void writeLE16(unsigned char *p, unsigned short v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static void writeLE32(unsigned char *p, unsigned int v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static int hasExtension(const char *name, const char *extension) {
    size_t nameLength = strlen(name);
    size_t extensionLength = strlen(extension);
    if (nameLength < extensionLength) return 0;
    const char *actual = name + nameLength - extensionLength;
    for (size_t i = 0; i < extensionLength; i++) {
        if (tolower((unsigned char)actual[i]) !=
            tolower((unsigned char)extension[i])) return 0;
    }
    return 1;
}

static int isPSPFile(const char *name) {
    return hasExtension(name, ".iso") ||
           hasExtension(name, ".cso") ||
           hasExtension(name, ".pbp");
}

static int isPBP(const char *name) {
    return hasExtension(name, ".pbp");
}

static int isISO(const char *name)
{
    size_t len = strlen(name);

    return len >= 4 &&
        tolower((unsigned char)name[len-3]) == 'i' &&
        tolower((unsigned char)name[len-2]) == 's' &&
        tolower((unsigned char)name[len-1]) == 'o';
}

static void scanGames(void)
{
    gameCount = 0;

    DIR *dir = opendir("sdmc:/PSP");

    if (!dir)
        return;

    struct dirent *entry;

    while ((entry = readdir(dir)) != NULL &&
           gameCount < MAX_GAMES)
    {
        if (entry->d_name[0] == '.')
            continue;

        if (isPSPFile(entry->d_name))
        {
            snprintf(
                games[gameCount],
                NAME_SIZE,
                "%s",
                entry->d_name
            );

            gameCount++;
        }
    }

    closedir(dir);
}

static int sameName(
    const unsigned char *name,
    int length,
    const char *wanted
)
{
    int i = 0;

    while (i < length && name[i] != ';')
    {
        if (toupper((unsigned char)name[i]) !=
            toupper((unsigned char)wanted[i]))
            return 0;

        i++;
    }

    return wanted[i] == '\0';
}

static int findISOEntry(
    FILE *f,
    unsigned int extent,
    unsigned int size,
    const char *wanted,
    unsigned int *foundExtent,
    unsigned int *foundSize
)
{
    unsigned int pos = 0;
    unsigned char record[256];

    while (pos < size)
    {
        unsigned int offset = pos % SECTOR_SIZE;

        if (fseek(
            f,
            (long)extent * SECTOR_SIZE + pos,
            SEEK_SET
        ) != 0)
            return 0;

        int length = fgetc(f);

        if (length <= 0)
        {
            pos += SECTOR_SIZE - offset;
            continue;
        }

        if (length < 34 ||
            length > 255 ||
            pos + (unsigned int)length > size)
        {
            pos += SECTOR_SIZE - offset;
            continue;
        }

        record[0] = (unsigned char)length;

        if (fread(
            record + 1,
            1,
            length - 1,
            f
        ) != (size_t)(length - 1))
            return 0;

        int nameLength = record[32];

        if (nameLength > 0 &&
            33 + nameLength <= length &&
            sameName(
                record + 33,
                nameLength,
                wanted
            ))
        {
            *foundExtent = readLE32(record + 2);
            *foundSize = readLE32(record + 10);

            return 1;
        }

        pos += (unsigned int)length;
    }

    return 0;
}

static int readSFO(
    FILE *f,
    unsigned int extent,
    unsigned int size,
    char *title,
    char *gameID,
    char *version
)
{
    unsigned char header[20];

    if (size < 20 ||
        fseek(f, (long)extent * SECTOR_SIZE, SEEK_SET) != 0 ||
        fread(header, 1, 20, f) != 20)
        return 0;

    if (memcmp(header, "\0PSF", 4) != 0)
        return 0;

    unsigned int keyOffset = readLE32(header + 8);
    unsigned int dataOffset = readLE32(header + 12);
    unsigned int entries = readLE32(header + 16);

    if (entries > 128 ||
        keyOffset >= size ||
        dataOffset >= size)
        return 0;

    title[0] = '\0';
    gameID[0] = '\0';
    version[0] = '\0';

    for (unsigned int i = 0; i < entries; i++)
    {
        unsigned char entry[16];
        unsigned int entryPos = 20 + i * 16;

        if (entryPos + 16 > size ||
            fseek(
                f,
                (long)extent * SECTOR_SIZE + entryPos,
                SEEK_SET
            ) != 0 ||
            fread(entry, 1, 16, f) != 16)
            return 0;

        unsigned int key = readLE16(entry);
        unsigned int format = readLE16(entry + 2);
        unsigned int dataLength = readLE32(entry + 4);
        unsigned int dataPos = readLE32(entry + 12);

        if (format != 0x0204 ||
            dataLength == 0 ||
            dataLength > 127 ||
            dataPos > size - dataOffset ||
            dataLength > size - dataOffset - dataPos ||
            key >= size - keyOffset)
            continue;

        char keyName[64];
        unsigned int j = 0;

        while (j < 63 && key + j < size - keyOffset)
        {
            if (fseek(
                f,
                (long)extent * SECTOR_SIZE +
                keyOffset + key + j,
                SEEK_SET
            ) != 0)
                break;

            int c = fgetc(f);

            if (c == EOF || c == 0)
                break;

            keyName[j++] = (char)c;
        }

        keyName[j] = '\0';

        char value[128];

        if (fseek(
            f,
            (long)extent * SECTOR_SIZE +
            dataOffset + dataPos,
            SEEK_SET
        ) != 0)
            continue;

        if (fread(value, 1, dataLength, f) != dataLength)
            continue;

        value[dataLength] = '\0';

        if (strcmp(keyName, "TITLE") == 0)
            snprintf(title, 128, "%s", value);

        if (strcmp(keyName, "DISC_ID") == 0)
            snprintf(gameID, 32, "%s", value);

        if (strcmp(keyName, "DISC_VERSION") == 0)
            snprintf(version, 32, "%s", value);
    }

    return 1;
}

static void analyzeISO(const char *name)
{
    char path[256];
    unsigned char pvd[SECTOR_SIZE];

    unsigned int rootExtent, rootSize;
    unsigned int pspExtent, pspSize;
    unsigned int sfoExtent, sfoSize;

    char title[128] = "No disponible";
    char gameID[32] = "No disponible";
    char version[32] = "No disponible";

    snprintf(
        path,
        sizeof(path),
        "sdmc:/PSP/%s",
        name
    );

    FILE *f = fopen(path, "rb");

    if (!f)
    {
        snprintf(isoInfo, sizeof(isoInfo),
                 "No se pudo abrir el ISO.");
        return;
    }

    if (fseek(f, 16L * SECTOR_SIZE, SEEK_SET) != 0 ||
        fread(pvd, 1, SECTOR_SIZE, f) != SECTOR_SIZE ||
        pvd[0] != 1 ||
        memcmp(pvd + 1, "CD001", 5) != 0 ||
        pvd[6] != 1)
    {
        snprintf(isoInfo, sizeof(isoInfo),
                 "ISO 9660 no valido.");

        fclose(f);
        return;
    }

    rootExtent = readLE32(pvd + 158);
    rootSize = readLE32(pvd + 166);

    if (!findISOEntry(
        f, rootExtent, rootSize,
        "PSP_GAME", &pspExtent, &pspSize
    ))
    {
        snprintf(isoInfo, sizeof(isoInfo),
                 "No se encontro PSP_GAME.");

        fclose(f);
        return;
    }

    if (!findISOEntry(
        f, pspExtent, pspSize,
        "PARAM.SFO", &sfoExtent, &sfoSize
    ))
    {
        snprintf(isoInfo, sizeof(isoInfo),
                 "No se encontro PARAM.SFO.");

        fclose(f);
        return;
    }

    if (!readSFO(
        f, sfoExtent, sfoSize,
        title, gameID, version
    ))
    {
        snprintf(isoInfo, sizeof(isoInfo),
                 "Error al leer PARAM.SFO.");

        fclose(f);
        return;
    }

    snprintf(
        isoInfo,
        sizeof(isoInfo),
        "INFORMACION DEL JUEGO\n\n"
        "Archivo: %.90s\n"
        "Titulo: %.100s\n"
        "Game ID: %.20s\n"
        "Version: %.20s\n\n"
        "PARAM.SFO analizado.",
        name,
        title,
        gameID,
        version
    );

    fclose(f);
}

static void analyzePBP(const char *name) {
    static const char *sectionNames[PSP_PBP_SECTION_COUNT] = {
        "PARAM.SFO", "ICON0.PNG", "ICON1.PMF", "PIC0.PNG",
        "PIC1.PNG", "SND0.AT3", "DATA.PSP", "DATA.PSAR"
    };
    char path[256];
    PSPPBPInfo info;
    snprintf(path, sizeof(path), "sdmc:/PSP/%s", name);
    PSPPBPError error = pspPbpInspect(path, &info);
    if (error != PSP_PBP_OK) {
        snprintf(isoInfo, sizeof(isoInfo),
                 "PBP invalido o no compatible.\nCodigo: %d", error);
        return;
    }
    int used = snprintf(isoInfo, sizeof(isoInfo),
        "CONTENEDOR PBP\n\nArchivo: %.100s\n"
        "Version: 0x%08lX\nTamano: %lu bytes\n\n",
        name, (unsigned long)info.version,
        (unsigned long)info.fileSize);
    for (unsigned i = 0; i < PSP_PBP_SECTION_COUNT && used > 0 &&
         (size_t)used < sizeof(isoInfo); i++) {
        int written = snprintf(isoInfo + used, sizeof(isoInfo) - (size_t)used,
            "%s: %lu bytes\n", sectionNames[i],
            (unsigned long)info.sizes[i]);
        if (written < 0) break;
        used += written;
    }
    if (used > 0 && (size_t)used < sizeof(isoInfo))
        snprintf(isoInfo + used, sizeof(isoInfo) - (size_t)used,
                 "\nDATA.PSP puede contener un ejecutable PRX cifrado.\n"
                 "Descifrado y arranque aun no implementados.");
}

/* GENERADOR DE ELF DE PRUEBA */

static int createTestELF(const char *path)
{
    unsigned char elf[0x110];

    memset(elf, 0, sizeof(elf));

    /* Identificacion ELF */

    elf[0] = 0x7F;
    elf[1] = 'E';
    elf[2] = 'L';
    elf[3] = 'F';
    elf[4] = 1;
    elf[5] = 1;
    elf[6] = 1;

    /* Cabecera ELF */

    writeLE16(&elf[16], 2);
    writeLE16(&elf[18], 8);
    writeLE32(&elf[20], 1);

    writeLE32(
        &elf[24],
        PSP_RAM_BASE + 0x1000
    );

    writeLE32(&elf[28], 52);

    writeLE16(&elf[40], 52);
    writeLE16(&elf[42], 32);
    writeLE16(&elf[44], 1);

    /* Program header */

    writeLE32(&elf[52], 1);
    writeLE32(&elf[56], 0x100);

    writeLE32(
        &elf[60],
        PSP_RAM_BASE + 0x1000
    );

    writeLE32(
        &elf[64],
        PSP_RAM_BASE + 0x1000
    );

    writeLE32(&elf[68], 16);
    writeLE32(&elf[72], 16);
    writeLE32(&elf[76], 5);
    writeLE32(&elf[80], 0x1000);

    /* Programa MIPS */

    writeLE32(&elf[0x100], 0x2408000A);
    writeLE32(&elf[0x104], 0x24090014);
    writeLE32(&elf[0x108], 0x01095021);
    writeLE32(&elf[0x10C], 0x0000000D);

    FILE *file = fopen(path, "wb");

    if (!file)
        return 0;

    int success =
        fwrite(elf, 1, sizeof(elf), file) == sizeof(elf);

    if (fclose(file) != 0)
        success = 0;

    return success;
}

/* PRUEBA DEL CARGADOR ELF REAL */

static void runCoreTest(void)
{
    PSPSystem system;
    PSPELFInfo info;

    const char *path = "sdmc:/PSP/TEST.ELF";

    snprintf(
        cpuTestInfo,
        sizeof(cpuTestInfo),
        "CREANDO TEST.ELF..."
    );

    if (!createTestELF(path))
    {
        snprintf(
            cpuTestInfo,
            sizeof(cpuTestInfo),
            "ERROR: No se pudo crear TEST.ELF."
        );
        return;
    }

    PSPELFError inspectResult =
        pspElfInspect(path, &info);

    if (inspectResult != PSP_ELF_OK)
    {
        snprintf(
            cpuTestInfo,
            sizeof(cpuTestInfo),
            "ERROR DE INSPECCION ELF\n\nCodigo: %d",
            inspectResult
        );
        return;
    }

    if (pspSystemInit(&system) != PSP_CORE_OK)
    {
        snprintf(
            cpuTestInfo,
            sizeof(cpuTestInfo),
            "ERROR: No se pudo iniciar el sistema."
        );
        return;
    }

    int loadResult =
        pspSystemLoadELF(&system, path);

    if (loadResult != PSP_CORE_OK)
    {
        snprintf(
            cpuTestInfo,
            sizeof(cpuTestInfo),
            "ERROR AL CARGAR ELF\n\n"
            "Codigo: %d\n"
            "Entrada: 0x%08lX",
            loadResult,
            (unsigned long)info.entryPoint
        );

        pspSystemDestroy(&system);
        return;
    }

    int execution =
        pspSystemRun(&system, 16);

    int passed =
        execution == 0 &&
        system.cpu.halted &&
        system.cpu.exception == 4 &&
        system.cpu.r[10] == 30 &&
        system.cpu.instructions == 4;

    snprintf(
        cpuTestInfo,
        sizeof(cpuTestInfo),
        "CARGADOR ELF: CORRECTO\n\n"
        "Ejecucion: %s\n"
        "Entrada: 0x%08lX\n"
        "Instrucciones: %lu\n"
        "Registro T2: %lu\n"
        "Resultado: %s",
        passed ? "CORRECTA" : "FALLIDA",
        (unsigned long)info.entryPoint,
        (unsigned long)system.cpu.instructions,
        (unsigned long)system.cpu.r[10],
        passed ? "CORRECTO" : "ERROR"
    );

    pspSystemDestroy(&system);
}

/* INTERFAZ */

static void drawHeader(const char *subtitle)
{
    consoleSelect(&topScreen);
    consoleClear();

    printf("\x1b[36;1m");
    printf("================================\n");
    printf("          X A V R X\n");
    printf("================================\n");

    printf("\x1b[37m");
    printf("       PSP EMULATOR 3DS\n");

    printf("\x1b[36m");
    printf("       %s\n", subtitle);

    printf("\x1b[37m\n");
}

static void drawMenu(void)
{
    if (page == 0)
    {
        drawHeader("MAIN MENU");

        printf("  SELECT MODULE\n\n");

        for (int i = 0; i < 4; i++)
        {
            if (i == selected)
                printf("\x1b[32;1m > ");
            else
                printf("   ");

            printf("%s\n\n", options[i]);
            printf("\x1b[37m");
        }

        printf("\n--------------------------------\n");
        printf("SYSTEM: READY\n");
        printf("BUILD: XAVRX 0.15");
    }
    else if (page == 1)
    {
        drawHeader("GAME LIBRARY");

        printf("  ARCHIVOS: %d\n\n", gameCount);

        if (gameCount == 0)
        {
            printf("No hay juegos detectados.\n");
            printf("Carpeta: sdmc:/PSP/");
        }
        else
        {
            for (int i = 0; i < gameCount; i++)
            {
                printf(
                    "%s %s\n",
                    i == selected ? ">" : " ",
                    games[i]
                );
            }
        }

        printf("\nA: Analizar");
        printf("\nX: Actualizar");
    }
    else if (page == 2)
    {
        drawHeader("ELF LOADER TEST");

        printf("  PRUEBA DEL CARGADOR\n\n");
        printf("%s\n", cpuTestInfo);

        printf("\nA: Ejecutar prueba ELF");
    }
    else if (page == 3)
    {
        drawHeader("SETTINGS");

        printf("  CONFIGURACION\n\n");
        printf("  Biblioteca: sdmc:/PSP/\n");
        printf("  Formato ISO: Experimental\n");
        printf("  Formato CSO: Pendiente\n");
        printf("  CPU PSP: Experimental\n");
        printf("  GPU PSP: Pendiente\n");
        printf("  Audio PSP: Pendiente\n");
    }
    else if (page == 4)
    {
        drawHeader("ABOUT XAVRX");

        printf("  Proyecto: XAVRX PSP 3DS\n\n");
        printf("  Version: 0.15\n");
        printf("  Plataforma: Nintendo 2DS XL\n");
        printf("  Motor: Experimental\n\n");
        printf("  Proyecto de emulacion PSP.\n");
    }
    else if (page == 5)
    {
        drawHeader("GAME INFORMATION");
        printf("%s\n", isoInfo);
    }

    consoleSelect(&bottomScreen);
    consoleClear();

    printf("\x1b[36;1m");
    printf("       XAVRX CONTROLS\n\n");

    printf("\x1b[37m");
    printf("  UP / DOWN  Navigate\n");
    printf("  A          Select\n");
    printf("  B          Back\n");
    printf("  X          Refresh library\n");
    printf("  START      Exit\n\n");

    printf("--------------------------------\n");
    printf("  XAVRX PSP 3DS v0.15\n");
}

/* MAIN */

int main(void)
{
    gfxInitDefault();

    consoleInit(GFX_TOP, &topScreen);
    consoleInit(GFX_BOTTOM, &bottomScreen);

    scanGames();
    drawMenu();

    while (aptMainLoop())
    {
        hidScanInput();

        u32 keys = hidKeysDown();

        if (page == 0)
        {
            if (keys & KEY_UP)
            {
                selected = (selected + 3) % 4;
                drawMenu();
            }

            if (keys & KEY_DOWN)
            {
                selected = (selected + 1) % 4;
                drawMenu();
            }

            if (keys & KEY_A)
            {
                page = selected + 1;
                selected = 0;

                if (page == 1)
                    scanGames();

                if (page == 2)
                {
                    snprintf(
                        cpuTestInfo,
                        sizeof(cpuTestInfo),
                        "Pulsa A para ejecutar la prueba ELF."
                    );
                }

                drawMenu();
            }
        }
        else if (page == 1)
        {
            if (keys & KEY_UP)
            {
                if (gameCount > 0)
                    selected = (selected + gameCount - 1)
                               % gameCount;

                drawMenu();
            }

            if (keys & KEY_DOWN)
            {
                if (gameCount > 0)
                    selected = (selected + 1) % gameCount;

                drawMenu();
            }

            if ((keys & KEY_A) && gameCount > 0)
            {
                if (isISO(games[selected]))
                    analyzeISO(games[selected]);
                else if (isPBP(games[selected]))
                    analyzePBP(games[selected]);
                else
                    snprintf(
                        isoInfo,
                        sizeof(isoInfo),
                        "CSO detectado. Descompresion pendiente."
                    );

                page = 5;
                drawMenu();
            }

            if (keys & KEY_X)
            {
                scanGames();
                selected = 0;
                drawMenu();
            }
        }
        else if (page == 2)
        {
            if (keys & KEY_A)
            {
                runCoreTest();
                drawMenu();
            }
        }

        if (keys & KEY_B)
        {
            if (page != 0)
            {
                page = 0;
                selected = 0;
                drawMenu();
            }
        }

        if (keys & KEY_START)
            break;

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    gfxExit();

    return 0;
}
