; Default Chromium/Electron baseline, almost all x64 CPUs have SSE3, and was introduced with 32 bit Pentium 4 "Prescott" (or Preshot lol)

include simd.inc

.code

; Horizontal add: out.f32 = { a0 + a1, a2 + a3, b0 + b1, b2 + b3 }
TEST_PROC AsmTestSse3
    movaps  xmm0, xmmword ptr [rIn + IN_A]
    haddps  xmm0, xmmword ptr [rIn + IN_B]
    movaps  xmmword ptr [rOut], xmm0
TEST_END AsmTestSse3

end
