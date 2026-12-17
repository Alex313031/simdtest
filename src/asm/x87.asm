; Original x87 FPU, originally sold as a separate chip from 8087 - 387, 486 integrated it into the die.

include simd.inc

.code

; out.f32[0] = a.f32[0] * b.f32[0]
TEST_PROC AsmTestX87
    fld     dword ptr [rIn + IN_A]      ; st0 = a
    fmul    dword ptr [rIn + IN_B]      ; st0 = st0 * b
    fstp    dword ptr [rOut]            ; out = st0, then pop
TEST_END AsmTestX87

end
