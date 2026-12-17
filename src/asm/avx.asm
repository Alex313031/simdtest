; The new era, "Advanced Vector eXtensions", widening floating point vectors to 256 bit (ymm registers) and adding
; the non-destructive 3 operand VEX encoding.
; Introduced with Intel 2nd Gen Core "Sandy Bridge" and AMD FX "Bulldozer"

include simd.inc

.code

; out.f32[0..7] = a.f32[i] * b.f32[i]
TEST_PROC AsmTestAvx
    vmovaps ymm0, ymmword ptr [rIn + IN_A]
    vmulps  ymm0, ymm0, ymmword ptr [rIn + IN_B]
    vmovaps ymmword ptr [rOut], ymm0
    vzeroupper                          ; Avoid the AVX <-> SSE transition penalty
TEST_END AsmTestAvx

end
