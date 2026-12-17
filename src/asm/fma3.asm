; Fused Multiply Add instructions. Added with AMD FX "Piledriver" and Intel 4th Gen "Haswell"

include simd.inc

.code

; out.f32[0..7] = a.f32[i] * b.f32[i] + c.f32[i], rounded once
TEST_PROC AsmTestFma3
    vmovaps     ymm0, ymmword ptr [rIn + IN_A]
    vmovaps     ymm1, ymmword ptr [rIn + IN_B]
    vfmadd213ps ymm0, ymm1, ymmword ptr [rIn + IN_C]   ; ymm0 = ymm1 * ymm0 + c
    vmovaps     ymmword ptr [rOut], ymm0
    vzeroupper
TEST_END AsmTestFma3

end
