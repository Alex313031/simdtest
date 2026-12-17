; Original implementation of SSE4, introduced with Intel Core 2 Duo "Penryn" in 2007 and included in AMD Bulldozer CPUs as well.

include simd.inc

.code

; out.i32[0..3] = low 32 bits of a.i32[i] * b.i32[i]
TEST_PROC AsmTestSse41
    movdqa  xmm0, xmmword ptr [rIn + IN_A]
    pmulld  xmm0, xmmword ptr [rIn + IN_B]
    movdqa  xmmword ptr [rOut], xmm0
TEST_END AsmTestSse41

end
