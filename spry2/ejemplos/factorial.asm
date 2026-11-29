; ============================================================
; Factorial iterativo de N  ->  R1
; Usa el PREPROCESADOR (fase A): #include y #define.
; Resultado esperado para N=5: R1 = 120
; ============================================================
#include "defs.inc"

        LDI $r0, #N          ; R0 = N
        LDI $r1, #UNO        ; R1 = acumulador = 1
        LDI $r2, #UNO        ; R2 = constante 1
LOOP:   CMP $r0, $r2         ; compara R0 con 1
        JZ  FIN              ; si R0 == 1, termina
        MUL $r1, $r1, $r0    ; R1 = R1 * R0
        SUB $r0, $r0, $r2    ; R0 = R0 - 1
        JMP LOOP
FIN:    HLT
