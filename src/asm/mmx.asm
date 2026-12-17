; MMX "Multi-Media eXtensions", intruduced with the Pentium MMX, uses x87 registers for increased speed in matrix math.

include simd.inc

.code

; out.i16[0..3] = low 16 bits of a.i16[i] * b.i16[i]
TEST_PROC AsmTestMmx
    movq    mm0, mmword ptr [rIn + IN_A]
    pmullw  mm0, mmword ptr [rIn + IN_B]
    movq    mmword ptr [rOut], mm0
    emms                                ; Leave MMX state, restore x87
TEST_END AsmTestMmx

end
