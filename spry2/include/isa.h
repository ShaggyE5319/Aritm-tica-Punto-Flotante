/* isa.h - Repertorio de instrucciones de Spry 1.0 (42 + NOP).
 * Tabla compartida de datos (opcodes/formatos). No contiene lógica de fase. */
#ifndef SPRY_ISA_H
#define SPRY_ISA_H

/* Formatos de instrucción y su longitud EN BYTES empaquetados. */
typedef enum {
    F1 = 1, /* NOP            16b -> 2 bytes */
    F2,     /* 1 registro     24b -> 3 bytes */
    F3,     /* ALU / 3 reg    32b -> 4 bytes */
    F4,     /* inmediato/ES   40b -> 5 bytes */
    F5,     /* mem directa    36b -> 5 bytes */
    F6      /* salto          28b -> 4 bytes */
} Formato;

static inline int formato_bytes(Formato f) {
    switch (f) {
        case F1: return 2;
        case F2: return 3;
        case F3: return 4;
        case F4: return 5;
        case F5: return 5;
        case F6: return 4;
    }
    return 0;
}

typedef struct {
    const char *mnem;
    unsigned    opcode; /* 16 bits */
    Formato     fmt;
} InstrDef;

/* Repertorio completo. El NOP va primero. */
static const InstrDef SPRY_ISA[] = {
    { "NOP",      0x0000, F1 },
    /* Cat 1: aritméticas */
    { "ADD",      0x0011, F3 },
    { "SUB",      0x0012, F3 },
    { "MUL",      0x0013, F3 },
    { "DIV",      0x0014, F3 },
    { "MOD",      0x0015, F3 },
    { "ADDI",     0x0016, F4 },
    { "SUBI",     0x0017, F4 },
    { "MULI",     0x0018, F4 },
    { "INC",      0x0019, F2 },
    { "DEC",      0x001A, F2 },
    /* Cat 2: lógicas y desplazamiento */
    { "AND",      0x0021, F3 },
    { "OR",       0x0022, F3 },
    { "XOR",      0x0023, F3 },
    { "NOT",      0x0024, F2 },
    { "CMP",      0x0025, F3 },
    { "SHL",      0x0026, F3 },
    { "SHR",      0x0027, F3 },
    { "ANDI",     0x0028, F4 },
    { "ORI",      0x0029, F4 },
    { "TEST",     0x002A, F3 },
    /* Cat 3: memoria y transferencia */
    { "LOAD",     0x0031, F5 },
    { "STORE",    0x0032, F5 },
    { "MOV",      0x0033, F3 },
    { "LOADA",    0x0034, F3 },
    { "STORER",   0x0035, F3 },
    { "PUSH",     0x0036, F2 },
    { "POP",      0x0037, F2 },
    { "LDI",      0x0038, F4 },
    /* Cat 4: control de flujo */
    { "JMP",      0x0041, F6 },
    { "JZ",       0x0042, F6 },
    { "JNZ",      0x0043, F6 },
    { "JG",       0x0044, F6 },
    { "JL",       0x0045, F6 },
    { "CALL",     0x0046, F6 },
    { "RET",      0x0047, F2 },
    { "HLT",      0x0048, F2 },
    /* Cat 5: E/S, red, interrupciones */
    { "IN",       0x0051, F4 },
    { "OUT",      0x0052, F4 },
    { "NET_SEND", 0x0053, F2 },
    { "NET_RECV", 0x0054, F2 },
    { "WAIT_I",   0x0055, F2 },
    { "INT_EN",   0x0056, F2 },
    /* Extension FPU de Spry 1.0: aritmetica de punto flotante IEEE-754
     * de 64 bits. Los registros guardan el patron de bits del double.
     * Opcodes en el rango reservado 0x006x (no colisiona con las 42). */
    { "FADD",     0x0061, F3 },  /* $rd = $rf1 + $rf2 (real) */
    { "FSUB",     0x0062, F3 },  /* $rd = $rf1 - $rf2 (real) */
    { "FMUL",     0x0063, F3 },  /* $rd = $rf1 * $rf2 (real) */
    { "FDIV",     0x0064, F3 },  /* $rd = $rf1 / $rf2 (real) */
    { "ITOF",     0x0065, F3 },  /* $rd = (real) entero($rf1)  */
    { "FTOI",     0x0066, F3 },  /* $rd = (entero) real($rf1)  */
    { "FCMP",     0x0067, F3 },  /* compara reales, fija Z/N    */
    { "FLDI",     0x0068, F4 },  /* carga milesimos: $rd = inm/1000.0 (real) */
    /* LEA: carga en $rd la DIRECCION (12b) de una etiqueta de datos.
     * El campo inmediato es relocalizable por el enlazador (tipo FI). */
    { "LEA",      0x0069, F4 },
};

#define SPRY_ISA_COUNT (sizeof(SPRY_ISA)/sizeof(SPRY_ISA[0]))

static inline const InstrDef *isa_lookup(const char *mnem) {
    for (unsigned i = 0; i < SPRY_ISA_COUNT; i++) {
        const char *a = SPRY_ISA[i].mnem, *b = mnem;
        /* comparación sin distinguir mayúsculas */
        int eq = 1;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'a' && ca <= 'z') ca -= 32;
            if (cb >= 'a' && cb <= 'z') cb -= 32;
            if (ca != cb) { eq = 0; break; }
            a++; b++;
        }
        if (eq && *a == 0 && *b == 0) return &SPRY_ISA[i];
    }
    return 0;
}

#endif
