; POPCNT and LZCNT, part of the SSE4 series, they get their own ASM file because Windows 11 now requires it (unsure why)

include simd.inc

.code

; out.u32[0] = number of set bits in a.u32[0]
TEST_PROC AsmTestPopcnt
    popcnt  eax, dword ptr [rIn + IN_A]
    mov     dword ptr [rOut], eax
TEST_END AsmTestPopcnt

; out.u32[0] = number of leading zero bits in a.u32[1]
; NOTE: On a CPU without LZCNT this encoding silently executes as BSR, which
; gives a different answer - one more reason it is only run when CPUID says so.
TEST_PROC AsmTestLzcnt
    lzcnt   eax, dword ptr [rIn + IN_A + 4]
    mov     dword ptr [rOut], eax
TEST_END AsmTestLzcnt

end
