; "Advanced Encryption Standard New Instructions" - Adds hardware level cryptography support. Introduced with Intel "Westmere",
; one generation before AVX, and with AMD Bulldozer.
; CPUs that also have AVX can run VEX encoded variants of the same instructions, see vaes_vavx.asm.

include simd.inc

.code

; One AES encryption round: out.u8[0..15] = AESENC(state = a, round key = b)
TEST_PROC AsmTestAes
    movdqa  xmm0, xmmword ptr [rIn + IN_A]
    aesenc  xmm0, xmmword ptr [rIn + IN_B]
    movdqa  xmmword ptr [rOut], xmm0
TEST_END AsmTestAes

end
