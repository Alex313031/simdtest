; A weird instruction set, only supported on some AMD CPUs, intended to compete/replace SSE4 (what became SSE4.1)

include simd.inc

.code

; Bit field extract: out.u64[0] = (a.u64[0] >> 8) & 0FFFFh
; (The upper half of the register is undefined after extrq, so only the low
; quadword is stored.)
TEST_PROC AsmTestSse4a
    movdqa  xmm0, xmmword ptr [rIn + IN_A]
    ; extrq xmm0, 16, 8 - length 16 bits, starting at bit 8. Spelled out as
    ; bytes: not every MASM-syntax assembler knows the SSE4a mnemonics.
    db      066h, 00Fh, 078h, 0C0h, 16, 8
    movq    mmword ptr [rOut], xmm0
TEST_END AsmTestSse4a

end
