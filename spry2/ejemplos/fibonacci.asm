; ============================================================
; N-esimo termino de Fibonacci  ->  R2
; Resultado esperado para N=7: R2 = 13
; ============================================================
#define N 7

        LDI $r0, #N          ; contador
        LDI $r1, #0          ; fib(0)
        LDI $r2, #1          ; fib(1)
        LDI $r3, #1          ; paso
LOOP:   CMP $r0, $r3         ; compara N con 1
        JZ  FIN
        ADD $r4, $r1, $r2    ; siguiente termino
        MOV $r1, $r2
        MOV $r2, $r4
        SUB $r0, $r0, $r3
        JMP LOOP
FIN:    HLT
