#ifndef SIMDTEST_FORWARDERS_INC_
#define SIMDTEST_FORWARDERS_INC_

// For forwarding assembly function calls for dispatch

#include <cstdint>

// The unit every test routine works in: 64 bytes (one zmm register's worth),
// 64 byte aligned so aligned loads/stores are legal at any vector width, and
// viewable as whichever element type the instruction under test uses.
struct alignas(64) TEST_BLOCK {
  union {
    uint8_t u8[64];
    uint16_t u16[32];
    uint32_t u32[16];
    uint64_t u64[8];
    float f32[16];
    double f64[8];
  };
};

// Number of operand blocks a routine is handed: A, B and C (see simd.inc).
#define TEST_INPUT_BLOCKS 3

// Signature shared by every routine in src/asm/. `in` points at
// TEST_INPUT_BLOCKS consecutive blocks, `out` at one. A routine reads only the
// operands it needs and writes only the lanes its instruction produces; the
// caller zeroes `out` beforehand, so untouched bytes stay zero.
//
// NOTE: These execute the instruction set they are named after
// unconditionally. Calling one the CPU or OS doesn't support is an illegal
// instruction fault - only ever call them through the test table in
// simdtest.cc, which checks ShouldTest() first.
typedef void(__cdecl* AsmTestFn)(const TEST_BLOCK* in, TEST_BLOCK* out);

#ifdef __cplusplus
extern "C" {
#endif

void __cdecl AsmTestX87(const TEST_BLOCK* in, TEST_BLOCK* out);    // x87.asm
void __cdecl AsmTestMmx(const TEST_BLOCK* in, TEST_BLOCK* out);    // mmx.asm
void __cdecl AsmTestSse(const TEST_BLOCK* in, TEST_BLOCK* out);    // sse.asm
void __cdecl AsmTestSse2(const TEST_BLOCK* in, TEST_BLOCK* out);   // sse2.asm
void __cdecl AsmTestSse3(const TEST_BLOCK* in, TEST_BLOCK* out);   // sse3.asm
void __cdecl AsmTestSsse3(const TEST_BLOCK* in, TEST_BLOCK* out);  // ssse3.asm
void __cdecl AsmTestSse41(const TEST_BLOCK* in, TEST_BLOCK* out);  // sse41.asm
void __cdecl AsmTestSse42(const TEST_BLOCK* in, TEST_BLOCK* out);  // sse42.asm
void __cdecl AsmTestSse4a(const TEST_BLOCK* in, TEST_BLOCK* out);  // sse4a.asm
void __cdecl AsmTestPopcnt(const TEST_BLOCK* in, TEST_BLOCK* out); // popcnt.asm
void __cdecl AsmTestLzcnt(const TEST_BLOCK* in, TEST_BLOCK* out);  // popcnt.asm
void __cdecl AsmTestAes(const TEST_BLOCK* in, TEST_BLOCK* out);    // aes.asm
void __cdecl AsmTestAesAvx(const TEST_BLOCK* in, TEST_BLOCK* out); // vaes_vavx.asm
void __cdecl AsmTestVaes(const TEST_BLOCK* in, TEST_BLOCK* out);   // vaes_vavx.asm
void __cdecl AsmTestAvx(const TEST_BLOCK* in, TEST_BLOCK* out);    // avx.asm
void __cdecl AsmTestAvx2(const TEST_BLOCK* in, TEST_BLOCK* out);   // avx2.asm
void __cdecl AsmTestFma3(const TEST_BLOCK* in, TEST_BLOCK* out);   // fma3.asm
void __cdecl AsmTestFma4(const TEST_BLOCK* in, TEST_BLOCK* out);   // fma4.asm
void __cdecl AsmTestAvx512(const TEST_BLOCK* in, TEST_BLOCK* out); // avx512.asm

#ifdef __cplusplus
} // extern "C"
#endif

#endif // SIMDTEST_FORWARDERS_INC_
