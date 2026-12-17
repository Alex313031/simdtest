; Integer operations now work on 256 bit vector registers too, introduced with Intel 4th Gen Core "Haswell",
; AMD "Excavator" and then Ryzen

include simd.inc

.code

; out.i32[0..7] = low 32 bits of a.i32[i] * b.i32[i]
TEST_PROC AsmTestAvx2
    vmovdqa ymm0, ymmword ptr [rIn + IN_A]
    vpmulld ymm0, ymm0, ymmword ptr [rIn + IN_B]
    vmovdqa ymmword ptr [rOut], ymm0
    vzeroupper
TEST_END AsmTestAvx2

end
