; SSE4.2, the remaining SSE4 instructions, introduced with Intel 1st Gen Core i series "Nehalem" and AMD Bulldozer

include simd.inc

.code

; CRC32-C step: out.u32[0] = crc32c(seed = b.u32[0], data = a.u32[0])
TEST_PROC AsmTestSse42
    mov     eax, dword ptr [rIn + IN_B]
    crc32   eax, dword ptr [rIn + IN_A]
    mov     dword ptr [rOut], eax
TEST_END AsmTestSse42

end
