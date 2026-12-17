; Current compiler max, AVX now operates on 512 bit vector registers. CPUs have had this off and on since Skylake, 
; and AMD only got it with 7000 series+, it is a mess of compatibility and only the "foundation" instructions are reliable on all platforms.

include simd.inc

.code

; AVX-512 Foundation: out.f32[0..15] = a.f32[i] * b.f32[i]
; The EVEX instructions are spelled out as bytes: MASM-syntax assemblers either
; don't know zmm registers at all or need an assembler-specific switch for
; them. The encodings are the same for x86 and x64 (rIn is e/rcx, rOut e/rdx).
TEST_PROC AsmTestAvx512
    db      062h, 0F1h, 07Ch, 048h, 028h, 001h          ; vmovaps zmm0, zmmword ptr [rIn + IN_A]
    db      062h, 0F1h, 07Ch, 048h, 059h, 041h, 001h    ; vmulps  zmm0, zmm0, zmmword ptr [rIn + IN_B]
    db      062h, 0F1h, 07Ch, 048h, 029h, 002h          ; vmovaps zmmword ptr [rOut], zmm0
    vzeroupper
TEST_END AsmTestAvx512

end
