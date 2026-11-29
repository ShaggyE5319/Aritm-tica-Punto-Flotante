%{
/* ============================================================
 * FASE B - ENSAMBLADOR del SPL (Spry 1.0)
 * Metalenguaje: FLEX + C.
 * Responsabilidad UNICA: traducir ensamblador Spry 1.0 (.asm)
 * a un archivo objeto relocalizable (.obj) con código máquina,
 * tabla de símbolos y tabla de relocalización.
 *
 * NO preprocesa (eso lo hace la fase A), NO enlaza (fase C),
 * NO ejecuta (fase E).
 *
 * Estrategia de dos pasadas:
 *   Pasada 1: calcula offsets relativos y registra etiquetas.
 *   Pasada 2: codifica cada instrucción y resuelve etiquetas,
 *             anotando las que requieren relocalización (F5/F6).
 *
 * El léxico (tokens de una línea de ensamblador) lo reconoce
 * FLEX; la codificación binaria la hace C usando include/isa.h.
 * ============================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "isa.h"

#define MAX_LABELS 2048
#define MAX_TOK    8

/* Un token de una línea ya clasificado por FLEX. */
typedef enum { T_MNEM, T_REG, T_IMM, T_DIR, T_LABEL_REF, T_LABEL_DEF,
               T_DIR_WORD, T_DIR_SPACE } TokType;
typedef struct {
    TokType type;
    char    text[64];
    long    value;   /* para T_REG, T_IMM, T_DIR ya numérico */
} Tok;

static Tok   line_tok[MAX_TOK];
static int   n_line_tok = 0;

/* Tabla de símbolos (etiquetas -> offset relativo en bytes). */
typedef struct { char name[64]; int offset; } Sym;
static Sym   syms[MAX_LABELS];
static int   n_syms = 0;

/* Registro de código generado (para la pasada 2 / salida). */
typedef struct {
    int           offset;        /* offset relativo en bytes */
    int           nbytes;
    unsigned long code;          /* valor empaquetado big-endian lógico */
    char          src[256];      /* texto fuente para comentario */
    int           reloc;         /* 1 si tiene campo dir a relocalizar */
    char          reloc_label[64];
    Formato       fmt;
    int           dir_resolved;  /* dir de 12 bits ya resuelta (relativa) */
} Emit;
static Emit  emits[MAX_LABELS];
static int   n_emits = 0;

static int   pass = 1;
static int   cur_offset = 0;      /* offset relativo acumulado */
static int   entry_offset = 0;
static char  mod_name[128] = "modulo";

/* --- utilidades de tabla de símbolos --- */
static void sym_add(const char *name, int offset) {
    for (int i = 0; i < n_syms; i++)
        if (strcmp(syms[i].name, name) == 0) {
            fprintf(stderr, "[ASM] error: etiqueta duplicada '%s'\n", name);
            exit(1);
        }
    snprintf(syms[n_syms].name, sizeof(syms[n_syms].name), "%s", name);
    syms[n_syms].offset = offset;
    n_syms++;
}
static int sym_lookup(const char *name, int *ok) {
    for (int i = 0; i < n_syms; i++)
        if (strcmp(syms[i].name, name) == 0) { *ok = 1; return syms[i].offset; }
    *ok = 0; return 0;
}

/* Parse de registro $rN o $rd etc. -> número 0..15 */
static int parse_reg(const char *s) {
    /* formatos aceptados: $r0..$r15, $R0, r0, R15 */
    const char *p = s;
    if (*p == '$') p++;
    if (*p == 'r' || *p == 'R') p++;
    return (int)strtol(p, NULL, 10);
}

/* Parse de inmediato #valor (admite hex 0x..) */
static long parse_imm(const char *s) {
    const char *p = s;
    if (*p == '#') p++;
    return strtol(p, NULL, 0);
}
/* Parse de dirección/valor 0x... o decimal (64 bits para .word/.dword) */
static long parse_dir(const char *s) { return (long)strtoull(s, NULL, 0); }

/* Añade un token a la línea actual */
static void push_tok(TokType t, const char *text, long value) {
    if (n_line_tok >= MAX_TOK) return;
    line_tok[n_line_tok].type  = t;
    line_tok[n_line_tok].value = value;
    snprintf(line_tok[n_line_tok].text, sizeof(line_tok[n_line_tok].text), "%s", text);
    n_line_tok++;
}

/* Procesa la línea acumulada: calcula/codifica una instrucción.
 * Llamada al final de cada línea lógica. */
static void flush_line(const char *raw);

%}

%option noyywrap nounput noinput
%option prefix="asm_"

REG     \$[rR][0-9]+
IMM     #-?(0[xX][0-9A-Fa-f]+|[0-9]+)
DIR     (0[xX][0-9A-Fa-f]+)
NUM     [0-9]+
ID      [A-Za-z_][A-Za-z0-9_\.]*
WS      [ \t\r]+

%%

";"[^\n]*        { /* comentario: ignorar */ }
{WS}             { /* separadores */ }
","              { /* separador de operandos: ignorar */ }

{ID}:            {   /* definición de etiqueta: ETIQUETA: */
                     char name[64];
                     int n = (int)strlen(yytext);
                     if (n > 0) { snprintf(name, sizeof(name), "%.*s", n-1, yytext); }
                     push_tok(T_LABEL_DEF, name, 0);
                 }

    /* Directivas de datos: reservan palabras de 64 bits (8 bytes). */
"\.word"|"\.WORD"   { push_tok(T_DIR_WORD, yytext, 0); }
"\.space"|"\.SPACE" { push_tok(T_DIR_SPACE, yytext, 0); }

{REG}            { push_tok(T_REG, yytext, parse_reg(yytext)); }
{IMM}            { push_tok(T_IMM, yytext, parse_imm(yytext)); }
{DIR}            { push_tok(T_DIR, yytext, parse_dir(yytext)); }
{NUM}            { push_tok(T_DIR, yytext, parse_dir(yytext)); }

{ID}             {
                    /* Puede ser mnemónico o referencia a etiqueta.
                     * Decidimos según posición: si es el primer token de
                     * la línea (tras posibles etiquetas), es mnemónico. */
                    int is_mnem = 1;
                    for (int i = 0; i < n_line_tok; i++)
                        if (line_tok[i].type != T_LABEL_DEF) { is_mnem = 0; break; }
                    if (is_mnem && isa_lookup(yytext))
                        push_tok(T_MNEM, yytext, 0);
                    else
                        push_tok(T_LABEL_REF, yytext, 0);
                 }

\n               { flush_line(yytext); n_line_tok = 0; }

.                { fprintf(stderr, "[ASM] aviso: caracter '%s' ignorado\n", yytext); }

%%

/* Codifica la instrucción según su formato y operandos.
 *
 * CONVENCION DE EMPAQUETADO (acordada con el emulador, fase E):
 * el OPCODE de 16 bits ocupa SIEMPRE los 16 bits mas significativos
 * del contenedor de bytes. Los operandos ocupan los bits inferiores.
 * Asi el emulador puede leer 2 bytes, identificar la instruccion y su
 * longitud, y luego decodificar el resto. El padding de alineacion
 * queda en los bits bajos. Ver include/formatos.md.
 */
static unsigned long encode(const InstrDef *def, int *operand_idx,
                            int *reloc, char *reloc_label, int *dir_val) {
    unsigned long op = def->opcode & 0xFFFF;
    *reloc = 0;
    Tok *t = line_tok;
    int i = *operand_idx;
    int total_bits = formato_bytes(def->fmt) * 8;  /* bits del contenedor */

    switch (def->fmt) {
    case F1: /* 16b: solo opcode */
        return op;
    case F2: { /* 24b: [op:16][modo:2][reg:4][pad:2] */
        int reg = 0;
        if (i < n_line_tok && t[i].type == T_REG) reg = (int)t[i].value;
        return (op << 8) | ((0 & 0x3) << 6) | ((reg & 0xF) << 2);
    }
    case F3: { /* 32b: [op:16][modos:4][rd:4][rf1:4][rf2:4] */
        int rd = 0, rf1 = 0, rf2 = 0;
        int regs[3], nr = 0;
        for (int k = i; k < n_line_tok && nr < 3; k++)
            if (t[k].type == T_REG) regs[nr++] = (int)t[k].value;
        if (nr == 3)      { rd = regs[0]; rf1 = regs[1]; rf2 = regs[2]; }
        else if (nr == 2) {
            unsigned o = def->opcode;
            if (o == 0x0025 /*CMP*/ || o == 0x002A /*TEST*/) {
                /* dos fuentes: rf1, rf2; rd no se usa */
                rf1 = regs[0]; rf2 = regs[1];
            } else { /* MOV/LOADA/STORER: rd, rf1 */
                rd = regs[0]; rf1 = regs[1];
            }
        }
        else if (nr == 1) { rd = regs[0]; }
        return (op << 16) | ((0 & 0xF) << 12) |
               ((rd & 0xF) << 8) | ((rf1 & 0xF) << 4) | (rf2 & 0xF);
    }
    case F4: { /* 40b: [op:16][modo:2][rd:4][inm:16][pad:2] */
        int rd = 0; long inm = 0; int mode = 1; /* 01 inmediato */
        int got_reg = 0;
        for (int k = i; k < n_line_tok; k++) {
            if (t[k].type == T_REG && !got_reg) { rd = (int)t[k].value; got_reg = 1; }
            else if (t[k].type == T_IMM) inm = t[k].value;
            else if (t[k].type == T_DIR) inm = t[k].value;
            else if (t[k].type == T_LABEL_REF) {
                /* LEA $rd, etiqueta: el inmediato es una direccion relocalizable */
                *reloc = 2;  /* 2 = relocalizacion de inmediato (FI) */
                snprintf(reloc_label, 64, "%s", t[k].text);
            }
        }
        return (op << 24) | ((mode & 0x3) << 22) | ((rd & 0xF) << 18) |
               (((unsigned long)(inm & 0xFFFF)) << 2);
    }
    case F5: { /* 40b (logico 36): [op:16][modo:2][reg:4][dir:12][pad:6] */
        int reg = 0; long dir = 0; int mode = 2; /* 10 directo */
        int got_reg = 0;
        for (int k = i; k < n_line_tok; k++) {
            if (t[k].type == T_REG && !got_reg) { reg = (int)t[k].value; got_reg = 1; }
            else if (t[k].type == T_DIR) dir = t[k].value;
            else if (t[k].type == T_LABEL_REF) {
                *reloc = 1; snprintf(reloc_label, 64, "%s", t[k].text);
            }
        }
        *dir_val = (int)(dir & 0xFFF);
        /* opcode en bits [39..24]; dir en bits [17..6] */
        return (op << 24) | ((unsigned long)(mode & 0x3) << 22) |
               ((unsigned long)(reg & 0xF) << 18) |
               (((unsigned long)(dir & 0xFFF)) << 6);
    }
    case F6: { /* 32b (logico 28): [op:16][dir:12][pad:4] */
        long dir = 0;
        for (int k = i; k < n_line_tok; k++) {
            if (t[k].type == T_DIR) dir = t[k].value;
            else if (t[k].type == T_LABEL_REF) {
                *reloc = 1; snprintf(reloc_label, 64, "%s", t[k].text);
            }
        }
        *dir_val = (int)(dir & 0xFFF);
        /* opcode en bits [31..16]; dir en bits [15..4] */
        return (op << 16) | (((unsigned long)(dir & 0xFFF)) << 4);
    }
    }
    (void)total_bits;
    return op;
}

static void flush_line(const char *raw) {
    (void)raw;
    if (n_line_tok == 0) return;

    /* 1) registrar etiquetas definidas al offset actual */
    int idx = 0;
    while (idx < n_line_tok && line_tok[idx].type == T_LABEL_DEF) {
        if (pass == 1) sym_add(line_tok[idx].text, cur_offset);
        idx++;
    }

    /* 2) ¿hay mnemónico? */
    if (idx >= n_line_tok) return;        /* línea solo con etiqueta */

    /* --- Directivas de datos (.word / .space) --- */
    if (line_tok[idx].type == T_DIR_WORD || line_tok[idx].type == T_DIR_SPACE) {
        int is_word = (line_tok[idx].type == T_DIR_WORD);
        if (is_word) {
            /* una palabra de 64 bits (8 bytes) con valor inicial opcional */
            long val = 0;
            if (idx+1 < n_line_tok) val = line_tok[idx+1].value;
            if (pass == 2) {
                Emit *e = &emits[n_emits++];
                e->offset = cur_offset; e->nbytes = 8;
                e->code = (unsigned long)val; e->fmt = F1; e->reloc = 0;
                e->reloc_label[0] = 0; e->dir_resolved = 0;
                snprintf(e->src, sizeof(e->src), ".word %ld", val);
            }
            cur_offset += 8;
        } else {
            /* .space N -> N palabras de 64 bits a cero */
            long n = (idx+1 < n_line_tok) ? line_tok[idx+1].value : 1;
            if (n < 1) n = 1;
            for (long w = 0; w < n; w++) {
                if (pass == 2) {
                    Emit *e = &emits[n_emits++];
                    e->offset = cur_offset; e->nbytes = 8;
                    e->code = 0; e->fmt = F1; e->reloc = 0;
                    e->reloc_label[0] = 0; e->dir_resolved = 0;
                    snprintf(e->src, sizeof(e->src), ".space");
                }
                cur_offset += 8;
            }
        }
        return;
    }

    if (line_tok[idx].type != T_MNEM) {
        fprintf(stderr, "[ASM] error: se esperaba instruccion, token '%s'\n",
                line_tok[idx].text);
        exit(1);
    }

    const InstrDef *def = isa_lookup(line_tok[idx].text);
    if (!def) { fprintf(stderr, "[ASM] error: mnemonico desconocido '%s'\n",
                        line_tok[idx].text); exit(1); }
    int nbytes = formato_bytes(def->fmt);

    if (pass == 1) {
        cur_offset += nbytes;
        return;
    }

    /* pasada 2: codificar */
    int operand_idx = idx + 1;
    int reloc = 0, dir_val = 0; char reloc_label[64] = "";
    unsigned long code = encode(def, &operand_idx, &reloc, reloc_label, &dir_val);

    /* reconstruir texto fuente legible */
    char src[256]; int sp = 0;
    for (int k = idx; k < n_line_tok && sp < (int)sizeof(src)-2; k++) {
        sp += snprintf(src+sp, sizeof(src)-sp, "%s ", line_tok[k].text);
    }

    Emit *e = &emits[n_emits++];
    e->offset = cur_offset;
    e->nbytes = nbytes;
    e->code   = code;
    e->fmt    = def->fmt;
    e->reloc  = reloc;
    e->dir_resolved = dir_val;
    snprintf(e->reloc_label, sizeof(e->reloc_label), "%s", reloc_label);
    snprintf(e->src, sizeof(e->src), "%s", src);

    cur_offset += nbytes;
}

/* Reinicia el escáner para una segunda pasada sobre el mismo archivo. */
static void run_pass(FILE *f) {
    rewind(f);
    cur_offset = 0;
    n_line_tok = 0;
    asm_restart(f);
    asm_lex();
    /* por si el archivo no termina en \n, vaciar la última línea */
    flush_line("\n");
    n_line_tok = 0;
}

int main(int argc, char **argv) {
    const char *in_path = NULL, *out_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i+1 < argc) out_path = argv[++i];
        else if (strcmp(argv[i], "-n") == 0 && i+1 < argc)
            snprintf(mod_name, sizeof(mod_name), "%s", argv[++i]);
        else if (!in_path) in_path = argv[i];
    }
    if (!in_path) { fprintf(stderr, "uso: ensamblador <e.asm> [-o s.obj] [-n nombre]\n"); return 1; }

    FILE *f = fopen(in_path, "r");
    if (!f) { fprintf(stderr, "[ASM] no se pudo abrir '%s'\n", in_path); return 1; }

    fprintf(stderr, "[ASM] ensamblando '%s'...\n", in_path);

    /* --- PASADA 1: símbolos y offsets --- */
    pass = 1;
    run_pass(f);
    fprintf(stderr, "[ASM] pasada 1: %d etiqueta(s), %d bytes de codigo.\n",
            n_syms, cur_offset);
    int total_size = cur_offset;

    /* --- PASADA 2: codificación --- */
    pass = 2;
    n_emits = 0;
    run_pass(f);
    fclose(f);

    /* resolver etiquetas de relocalización a offsets relativos */
    int n_reloc = 0;
    for (int i = 0; i < n_emits; i++) {
        if (emits[i].reloc) {
            int ok; int off = sym_lookup(emits[i].reloc_label, &ok);
            if (!ok) { fprintf(stderr, "[ASM] error: etiqueta no definida '%s'\n",
                               emits[i].reloc_label); return 1; }
            emits[i].dir_resolved = off & 0xFFF;
            /* re-insertar la dir resuelta en el código (bits segun formato) */
            if (emits[i].reloc == 2) {
                /* FI: inmediato de F4 en bits [17..2] */
                emits[i].code = (emits[i].code & ~(0xFFFFUL << 2)) |
                                (((unsigned long)(off & 0xFFF)) << 2);
            } else if (emits[i].fmt == F6)
                emits[i].code = (emits[i].code & ~(0xFFFUL << 4)) |
                                (((unsigned long)(off & 0xFFF)) << 4);
            else if (emits[i].fmt == F5)
                emits[i].code = (emits[i].code & ~(0xFFFUL << 6)) |
                                (((unsigned long)(off & 0xFFF)) << 6);
            n_reloc++;
        }
    }

    /* --- Emitir archivo objeto --- */
    FILE *o = out_path ? fopen(out_path, "w") : stdout;
    if (!o) { fprintf(stderr, "[ASM] no se pudo abrir salida\n"); return 1; }

    fprintf(o, "SPRYOBJ v1\n");
    fprintf(o, ".header\n");
    fprintf(o, "  name   %s\n", mod_name);
    fprintf(o, "  size   %d\n", total_size);
    fprintf(o, "  entry  %03X\n", entry_offset & 0xFFF);
    fprintf(o, "  relocs %d\n", n_reloc);
    fprintf(o, ".code\n");
    for (int i = 0; i < n_emits; i++) {
        /* imprimir hex a nbytes */
        char hex[32];
        int digits = emits[i].nbytes * 2;
        snprintf(hex, sizeof(hex), "%0*lX", digits, emits[i].code);
        fprintf(o, "  %03X  %d  %s  ; %s\n",
                emits[i].offset & 0xFFF, emits[i].nbytes, hex, emits[i].src);
    }
    fprintf(o, ".symbols\n");
    for (int i = 0; i < n_syms; i++)
        fprintf(o, "  %-16s %03X\n", syms[i].name, syms[i].offset & 0xFFF);
    fprintf(o, ".reloc\n");
    for (int i = 0; i < n_emits; i++) {
        if (emits[i].reloc) {
            const char *tipo = (emits[i].reloc == 2) ? "FI" :
                               (emits[i].fmt == F6)   ? "F6" : "F5";
            fprintf(o, "  %03X  %s  %s\n",
                    emits[i].offset & 0xFFF, tipo, emits[i].reloc_label);
        }
    }
    fprintf(o, ".end\n");

    if (o != stdout) fclose(o);
    fprintf(stderr, "[ASM] OK: %d instruccion(es), %d reloc, %d bytes.\n",
            n_emits, n_reloc, total_size);
    return 0;
}
