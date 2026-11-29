; ============================================================
; Aritmetica de punto flotante (extension FPU IEEE-754 de Spry 1.0)
; FLDI carga inmediato/1000 como real.
;   (3.140 + 2.000) * 2.000 / 2.000 = 5.140
; Mostrar con el emulador:  -f 0,1,2,3,4
; ============================================================
        FLDI $r0, #3140      ; r0 = 3.140
        FLDI $r1, #2000      ; r1 = 2.000
        FADD $r2, $r0, $r1   ; r2 = 5.140
        FMUL $r3, $r2, $r1   ; r3 = 10.280
        FDIV $r4, $r3, $r1   ; r4 = 5.140
        HLT
