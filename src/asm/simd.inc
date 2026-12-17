; Copyright (c) 2026 Alex313031

; Shared setup and macros for the instruction set test routines.
; MASM syntax: assembles with UASM, JWasm, Asmc, or Microsoft's ml / ml64, and
; the same source serves x86 and x64.
;
; Every test routine has the same C signature (see forwarders.h):
;
;   void __cdecl AsmTestXxx(const TEST_BLOCK* in, TEST_BLOCK* out);
;
; `in` points at three consecutive 64 byte blocks (operands A, B and C), `out`
; at one 64 byte block. Both are 64 byte aligned, so aligned loads and stores
; are safe at any vector width. TEST_PROC puts `in` in rIn and `out` in rOut
; whatever the architecture, which lets the routine bodies be shared.
;
; Rules for the routine bodies:
;   * Only touch registers that are volatile in BOTH calling conventions:
;     eax/ecx/edx, xmm0-xmm5 (ymm/zmm likewise), mm0-mm7, the x87 stack.
;     They are leaf functions with no stack frame, so there is nowhere to
;     save anything else (and no unwind info is needed on x64).
;   * Leave the x87 stack empty, and run emms after touching MMX.
;   * Run vzeroupper after touching ymm/zmm.

ifdef @wordsize
; @wordsize is defined only in JWASM and ASMC and is not defined in MASM
; @wordsize eq 8 for 64-bit x64
if @wordsize eq 8
  x64 equ 1
endif
else
ifdef RAX
  x64 equ 1
endif
endif

ifdef x64
  rIn  equ <rcx>   ; Win64 ABI: first argument
  rOut equ <rdx>   ; Win64 ABI: second argument
else
  .686
  .xmm
  .model flat, c   ; cdecl: public names get their leading underscore
  rIn  equ <ecx>   ; Loaded from the stack by TEST_PROC
  rOut equ <edx>
endif

option casemap:none
OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE

; Offsets of the three operand blocks inside `in`
IN_A equ 0
IN_B equ 64
IN_C equ 128

; Opens a test routine: `name proc`, with the arguments in rIn / rOut.
TEST_PROC macro name:req
  align 16
  name proc
  ifndef x64
    mov ecx, [esp + 4]
    mov edx, [esp + 8]
  endif
endm

; Closes a test routine opened with TEST_PROC.
TEST_END macro name:req
  ret
  name endp
endm
