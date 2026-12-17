; "Supplemental Streaming SIMD Extensions" SSSE3. Introduced with Core 2 Duo "Merom" and AMD "Cat" CPUs

include simd.inc

.code

; Byte shuffle: out.u8[i] = (b.u8[i] & 80h) ? 0 : a.u8[b.u8[i] & 0Fh]
TEST_PROC AsmTestSsse3
    movdqa  xmm0, xmmword ptr [rIn + IN_A]
    pshufb  xmm0, xmmword ptr [rIn + IN_B]
    movdqa  xmmword ptr [rOut], xmm0
TEST_END AsmTestSsse3

end
