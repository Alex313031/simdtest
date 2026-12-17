; AES under AVX. Two different things share this file:
;  * The VEX encoded form of the original 128 bit AES-NI instructions, which any CPU with both AES-NI and AVX has.
;  * "VAES" proper, a separate CPUID bit, which widens them to 256 bit (and 512 bit with AVX-512). Introduced with
;    Intel "Ice Lake" and AMD Zen 3.

include simd.inc

.code

; VEX encoded AES-NI, 128 bit: out.u8[0..15] = AESENC(state = a, round key = b)
TEST_PROC AsmTestAesAvx
    vmovdqa xmm0, xmmword ptr [rIn + IN_A]
    vaesenc xmm0, xmm0, xmmword ptr [rIn + IN_B]
    vmovdqa xmmword ptr [rOut], xmm0
TEST_END AsmTestAesAvx

; VAES, 256 bit: two independent AES rounds at once, one per 128 bit lane.
; out.u8[0..31] = AESENC(state = a, round key = b), per lane
TEST_PROC AsmTestVaes
    vmovdqa ymm0, ymmword ptr [rIn + IN_A]
    vaesenc ymm0, ymm0, ymmword ptr [rIn + IN_B]
    vmovdqa ymmword ptr [rOut], ymm0
    vzeroupper
TEST_END AsmTestVaes

end
