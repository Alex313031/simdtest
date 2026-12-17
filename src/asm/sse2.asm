; SSE2, the modern era, operating on 64 bit floats. Modern compiler baseline since MSVC 2012, GCC 4, and LLVM,
; as well as the x64 (i.e. x86_64, AMD64, EMT64) default.
; Windows 7 updates required SSE2 after 2018, as does Windows 8+.

include simd.inc

.code

; out.f64[0..1] = a.f64[i] * b.f64[i]
TEST_PROC AsmTestSse2
    movapd  xmm0, xmmword ptr [rIn + IN_A]
    mulpd   xmm0, xmmword ptr [rIn + IN_B]
    movapd  xmmword ptr [rOut], xmm0
TEST_END AsmTestSse2

end
