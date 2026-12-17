; A theoretically better FMA instruction set (4 operands, so nothing gets overwritten), only available on AMD
; Bulldozer family CPUs. Zen dropped it.

include simd.inc

.code

; out.f32[0..7] = a.f32[i] * b.f32[i] + c.f32[i], rounded once
TEST_PROC AsmTestFma4
    vmovaps     ymm0, ymmword ptr [rIn + IN_A]
    vmovaps     ymm1, ymmword ptr [rIn + IN_B]
    ; vfmaddps ymm0, ymm0, ymm1, ymmword ptr [rIn + IN_C]  - ymm0 = ymm0 * ymm1 + c
    ; Spelled out as bytes: UASM doesn't know the FMA4 mnemonics. The encoding
    ; is the same for x86 and x64 (rIn is e/rcx).
    db          0C4h, 0E3h, 0FDh, 068h, 081h, 080h, 000h, 000h, 000h, 010h
    vmovaps     ymmword ptr [rOut], ymm0
    vzeroupper
TEST_END AsmTestFma4

end
