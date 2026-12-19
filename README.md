# SIMDTest <img src="assets/48.png" width="38"/>

A small win32 GUI app for viewing and testing your CPU's SIMD capabilities.

![Screenshot on Windows XP](./assets/screenshot.png)

## About

SIMDTest shows which x86 instruction sets your CPU has, from the x87 FPU and MMX up through
SSE, AVX and AVX-512, along with its model, clock speed, core count and cache sizes.

Having an instruction set is not the same as being able to use it: the operating system has to
save the registers it uses. Windows XP, for example, runs fine on an AVX capable CPU, but any
AVX code crashes there. SIMDTest checks both, and marks each set as usable, present but not
enabled by the OS, or absent.

It then runs a small hand written assembly routine for each usable set, checks the result
against a known answer, and times it. Everything is logged in color to a single window that
can be copied out as text.

Runs on Windows 2000 and later, 32 and 64 bit. Pass `--no-avx` to stop the tests at the SSE
family, or `--help` for all options.

Windows NT 4.0 is not supported: it does not enable anything beyond MMX, so there would be
little to test, and there are plenty of CPU identification utilities for it already.

## Building

The instruction tests in `src/asm/` are in MASM syntax, so a MASM-compatible assembler
([UASM](https://github.com/Terraspace/UASM), Asmc or JWasm) has to be on your `PATH`.

 - GN/Ninja (under gn-legacy): `ninja -C out/<dir> simdtest`. Set `simdtest_asm` in `args.gn` to use an assembler other than `uasm`.
 - MinGW: `make` (32 bit), or `make ARCH=x86_64` (64 bit). The `.exe` lands in `out/<x86\|x64>/<Debug\|Release>/`, with its objects in `obj/` beside it. Builds are release builds; add `BUILDTYPE=Debug` for a debug one, and `ASM=<assembler>` to use an assembler other than `uasm`.

### License
This repo is licensed under the [BSD-3 Clause License](./LICENSE.md).
