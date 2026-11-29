; ============================================================
; Suma de 5 palabras (64b) de un arreglo en RAM  ->  R2 y RAM[0x140]
; Precargar datos al ejecutar:
;   -d 0x100=10,0x108=20,0x110=30,0x118=40,0x120=50
; Resultado esperado: R2 = 150, RAM[0x140] = 150
; ============================================================
#define BASE_ARR 0x100
#define LONGITUD 5
#define PALABRA  8

        LDI   $r0, #BASE_ARR ; puntero al arreglo
        LDI   $r1, #LONGITUD ; contador de elementos
        LDI   $r2, #0        ; acumulador
        LDI   $r3, #1        ; paso de contador
        LDI   $r5, #PALABRA  ; tamano de palabra en bytes
        LDI   $r6, #0        ; cero (fin de recorrido)
LOOP:   CMP   $r1, $r6
        JZ    FIN
        LOADA $r4, $r0       ; R4 = RAM[R0]
        ADD   $r2, $r2, $r4  ; acumula
        ADD   $r0, $r0, $r5  ; avanza al siguiente elemento
        SUB   $r1, $r1, $r3  ; decrementa contador
        JMP   LOOP
FIN:    STORE $r2, 0x140     ; guarda el total
        HLT
