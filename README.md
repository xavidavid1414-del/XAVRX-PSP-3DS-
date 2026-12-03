# XAVRX PSP 3DS

Experimental PSP compatibility research project for the **New Nintendo 2DS XL / New Nintendo 3DS family**.

## Current state

This repository is **not yet a playable PSP emulator**. The current build is an early homebrew shell and emulation prototype:

- Nintendo 3DS homebrew application with a two-screen menu.
- Scans `sdmc:/PSP/` for `.iso` and `.cso` files.
- Reads ISO-9660 metadata and attempts to parse `PSP_GAME/PARAM.SFO`.
- Detects `.PBP` packages and validates all eight section offsets, exposing section sizes for PARAM.SFO, icons, DATA.PSP and DATA.PSAR.
- Contains an experimental Allegrex/MIPS32 CPU interpreter with integer ALU, branches and delay slots, HI/LO multiply/divide, loads/stores, ROTR, SPECIAL2 MUL/MADD/MADDU/MSUB/MSUBU/CLZ/CLO/MAX/MIN and SPECIAL3 EXT/INS operations.
- Contains a 32 MiB PSP RAM model with cached/uncached user and kernel address aliases, plus a basic ELF32/MIPS segment inspector/loader.
- Runs a small synthetic ELF/CPU self-test from the console menu.
- GitHub Actions builds the `.3dsx` application.

## Not implemented yet

The presence of an ISO in the library does **not** mean it can be launched. The following major emulator systems are still missing or incomplete:

- PSP executable boot pipeline (PBP/PRX decryption and loading).
- Remaining Allegrex instruction coverage, VFPU, coprocessors, load/store edge cases and accurate exceptions.
- PSP kernel/HLE modules, syscalls, threads, timers, interrupts and module loading.
- Graphics Engine command processing and rendering through Citro3D.
- Audio output and PSP audio APIs.
- Controller mapping, savedata, filesystem and timing compatibility.
- CSO decompression and actual game boot from ISO.
- PBP DATA.PSP decryption, PRX relocation and actual EBOOT boot.
- Compatibility testing on real New Nintendo 2DS XL hardware.

A full PSP emulator is a substantial multi-subsystem project. A successful 3DSX compilation only proves that the homebrew application builds; it does not prove that PSP games run.

## Build

The project uses devkitPro/devkitARM and libctru:

```sh
make
```

The output is `XAVRX-PSP-3DS-.3dsx` (plus its SMDH metadata).

## Install for the current prototype

1. Copy the generated `.3dsx` file into `sd:/3ds/XAVRX-PSP-3DS-/`.
2. Put your own legally obtained PSP ISO/CSO files in `sd:/PSP/`.
3. Launch the application through the Homebrew Launcher.

At this stage, the library can list files and inspect supported ISO metadata; it cannot boot commercial PSP games.

## Automated checks

GitHub Actions runs:
- Native host tests for the portable CPU and memory core, including Allegrex SPECIAL2/SPECIAL3 arithmetic and bitfield instructions.
- ELF loader tests covering segment loading, BSS zero-fill and out-of-range rejection.
- PBP parser tests covering section boundaries and malformed headers.
- PSP RAM alias tests verifying that all four virtual aliases share the same backing memory and reject out-of-range accesses.
- A devkitARM build of the Nintendo 3DS application.
- Upload of the resulting `.3dsx` and `.smdh` as a workflow artifact.

## Project principles

- No proprietary PSP firmware, keys, game files or copyrighted assets are included.
- Use homebrew and game dumps you are legally entitled to use.
- Keep the emulator components separate from the 3DS user interface so each subsystem can be tested independently.
