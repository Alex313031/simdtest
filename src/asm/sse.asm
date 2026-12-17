; Original iteration of SSE (Streaming SIMD Extensions), only operated on 32 bit single precision floats

include simd.inc

.code

; out.f32[0..3] = a.f32[i] * b.f32[i]
TEST_PROC AsmTestSse
    movaps  xmm0, xmmword ptr [rIn + IN_A]
    mulps   xmm0, xmmword ptr [rIn + IN_B]
    movaps  xmmword ptr [rOut], xmm0
TEST_END AsmTestSse

end
