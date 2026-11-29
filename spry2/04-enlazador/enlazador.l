%{
/* ============================================================
 * FASE C - ENLAZADOR-CARGADOR del SPL (Spry 1.0)
 * Metalenguaje: FLEX + C.
 * Responsabilidad UNICA: tomar un archivo objeto relocalizable
 * (.obj) y producir una imagen de memoria RAM (.img) ubicada en
 * una direccion base fisica D_base, aplicando la relocalizacion
 * de direcciones de 12 bits (Formatos 5 y 6).
 *
 * Implementa la seccion 7 de la Guia Tecnica:
 *   1. Validacion de limites:  D_base + N <= 4096
 *   2. Transferencia fisica del codigo a RAM desde D_base
 *   3. Relocalizacion:  Dir_fis = (Dir_rel + D_base) mod 4096
 *   5. PC_inicial = D_base + Offset_PC
 *
 * NO ensambla (fase B) ni ejecuta (fase E). El lexico del .obj
 * lo reconoce FLEX; la relocalizacion la realiza C.
 *
 * Estrategia de lexico: el escaner clasifica tokens y, segun la
 * seccion activa (global 'sec') y la posicion del token dentro de
 * la linea ('field'), llena las estructuras de datos del objeto.
 * ============================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RAM_SIZE 4096

typedef enum { S_NONE, S_HEADER, S_CODE, S_SYMBOLS, S_RELOC } Section;
static Section sec = S_NONE;
static int     field = 0;   /* indice de token dentro de la linea */

typedef struct {
    int           offset, nbytes;
    unsigned long code;
    char          src[200];
} Code;
static Code  code[4096];
static int   n_code = 0;
static Code  cur_code;

typedef struct { int offset; char fmt[4]; char label[64]; } Reloc;
static Reloc relocs[4096];
static int   n_reloc = 0;
static Reloc cur_reloc;

static int  hdr_size = 0, hdr_entry = 0;
static char hdr_name[128] = "";
static char header_key[32] = "";

static unsigned long hex2ul(const char *s) { return strtoul(s, NULL, 16); }
%}

%option noyywrap nounput noinput
%option prefix="lnk"

WORD   [^ \t\r\n]+
WS     [ \t\r]+

%%

    /* Marcadores de seccion: solo validos como primer token de linea. */
^"SPRYOBJ"[^\n]*\n   { /* firma */ }
^".header"           { sec = S_HEADER;  field = 0; }
^".code"             { sec = S_CODE;    field = 0; }
^".symbols"          { sec = S_SYMBOLS; field = 0; }
^".reloc"            { sec = S_RELOC;   field = 0; }
^".end"              { sec = S_NONE;    field = 0; }

    /* Comentario fuente en .code: desde ';' hasta fin de linea. */
";"[^\n]*            {
        if (sec == S_CODE)
            snprintf(cur_code.src, sizeof(cur_code.src), "%s", yytext + 1);
    }

{WS}                 { /* separadores: no cuentan como campo */ }

\n                   {
        /* fin de linea: confirmar el registro si esta completo */
        if (sec == S_CODE && field >= 3) {
            code[n_code++] = cur_code;
            cur_code.src[0] = 0;
        } else if (sec == S_RELOC && field >= 3) {
            relocs[n_reloc++] = cur_reloc;
        }
        field = 0;
    }

{WORD}               {
        switch (sec) {
        case S_HEADER:
            if (field == 0) {
                snprintf(header_key, sizeof(header_key), "%s", yytext);
            } else if (field == 1) {
                if (!strcmp(header_key, "name"))  snprintf(hdr_name, sizeof(hdr_name), "%s", yytext);
                else if (!strcmp(header_key, "size"))  hdr_size  = atoi(yytext);
                else if (!strcmp(header_key, "entry")) hdr_entry = (int)hex2ul(yytext);
                /* relocs del header se ignora; se recomputa */
            }
            break;
        case S_CODE:
            if (field == 0)      cur_code.offset = (int)hex2ul(yytext);
            else if (field == 1) cur_code.nbytes = atoi(yytext);
            else if (field == 2) cur_code.code   = hex2ul(yytext);
            break;
        case S_SYMBOLS:
            /* no se necesita para el cargado; las dirs ya estan resueltas */
            break;
        case S_RELOC:
            if (field == 0)      cur_reloc.offset = (int)hex2ul(yytext);
            else if (field == 1) snprintf(cur_reloc.fmt, sizeof(cur_reloc.fmt), "%s", yytext);
            else if (field == 2) snprintf(cur_reloc.label, sizeof(cur_reloc.label), "%s", yytext);
            break;
        default: break;
        }
        field++;
    }

%%

int main(int argc, char **argv) {
    const char *in_path = NULL, *out_path = NULL;
    int base = 0x200;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-o") && i+1 < argc) out_path = argv[++i];
        else if (!strcmp(argv[i], "-b") && i+1 < argc) base = (int)strtol(argv[++i],NULL,0);
        else if (!in_path) in_path = argv[i];
    }
    if (!in_path) { fprintf(stderr,"uso: enlazador <e.obj> [-o s.img] [-b 0xBASE]\n"); return 1; }

    FILE *f = fopen(in_path, "r");
    if (!f) { fprintf(stderr,"[LINK] no se pudo abrir '%s'\n", in_path); return 1; }

    fprintf(stderr, "[LINK] leyendo objeto '%s'...\n", in_path);
    lnkin = f;
    lnklex();
    fclose(f);

    fprintf(stderr, "[LINK] modulo '%s': %d instruccion(es), size=%d, %d reloc.\n",
            hdr_name, n_code, hdr_size, n_reloc);

    /* Fase 1: validacion de limites */
    fprintf(stderr, "[LINK] fase 1: validando limites (D_base=0x%03X, N=%d)...\n",
            base & 0xFFF, hdr_size);
    if (base < 0 || base + hdr_size > RAM_SIZE) {
        fprintf(stderr, "[LINK] error: el modulo no cabe en RAM (0x%03X+%d > %d)\n",
                base, hdr_size, RAM_SIZE);
        return 1;
    }

    /* Fase 3: relocalizacion */
    fprintf(stderr, "[LINK] fase 3: relocalizando %d direccion(es)...\n", n_reloc);
    for (int r = 0; r < n_reloc; r++) {
        int found = -1;
        for (int c = 0; c < n_code; c++)
            if (code[c].offset == relocs[r].offset) { found = c; break; }
        if (found < 0) {
            fprintf(stderr, "[LINK] aviso: reloc a offset %03X sin instruccion\n",
                    relocs[r].offset);
            continue;
        }
        Code *c = &code[found];
        unsigned long newcode = c->code;
        int dir_rel, dir_fis;
        if (!strcmp(relocs[r].fmt, "F6")) {           /* dir en bits [15..4] */
            dir_rel = (int)((c->code >> 4) & 0xFFF);
            dir_fis = (dir_rel + base) & 0xFFF;
            newcode = (c->code & ~(0xFFFUL << 4)) |
                      (((unsigned long)(dir_fis & 0xFFF)) << 4);
        } else if (!strcmp(relocs[r].fmt, "FI")) {    /* inmediato F4 en bits [17..2] */
            dir_rel = (int)((c->code >> 2) & 0xFFF);
            dir_fis = (dir_rel + base) & 0xFFF;
            newcode = (c->code & ~(0xFFFFUL << 2)) |
                      (((unsigned long)(dir_fis & 0xFFF)) << 2);
        } else {                                       /* F5: dir en bits [17..6] */
            dir_rel = (int)((c->code >> 6) & 0xFFF);
            dir_fis = (dir_rel + base) & 0xFFF;
            newcode = (c->code & ~(0xFFFUL << 6)) |
                      (((unsigned long)(dir_fis & 0xFFF)) << 6);
        }
        fprintf(stderr, "        %-10s @%03X: 0x%03X -> 0x%03X\n",
                relocs[r].label, relocs[r].offset, dir_rel, dir_fis);
        c->code = newcode;
    }

    /* Fase 2: transferencia fisica a RAM */
    fprintf(stderr, "[LINK] fase 2: transfiriendo codigo a RAM...\n");
    unsigned char ram[RAM_SIZE];
    memset(ram, 0, sizeof(ram));
    int total_bytes = 0;
    for (int c = 0; c < n_code; c++) {
        int addr = (base + code[c].offset) & 0xFFF;
        for (int b = 0; b < code[c].nbytes; b++) {
            int shift = (code[c].nbytes - 1 - b) * 8;
            ram[(addr + b) & 0xFFF] = (code[c].code >> shift) & 0xFF;
        }
        total_bytes += code[c].nbytes;
    }

    /* Fase 5: PC inicial */
    int pc_inicial = (base + hdr_entry) & 0xFFF;
    fprintf(stderr, "[LINK] fase 5: PC_inicial = 0x%03X (D_base=0x%03X + offset=0x%03X)\n",
            pc_inicial, base & 0xFFF, hdr_entry & 0xFFF);

    /* Emitir imagen .img */
    FILE *o = out_path ? fopen(out_path, "w") : stdout;
    if (!o) { fprintf(stderr, "[LINK] no se pudo abrir salida\n"); return 1; }
    fprintf(o, "SPRYIMG v1\n");
    fprintf(o, "base   %03X\n", base & 0xFFF);
    fprintf(o, "entry  %03X\n", pc_inicial);
    fprintf(o, "size   %d\n", total_bytes);
    fprintf(o, ".ram\n");
    for (int c = 0; c < n_code; c++) {
        int addr = (base + code[c].offset) & 0xFFF;
        for (int b = 0; b < code[c].nbytes; b++)
            fprintf(o, "  %03X  %02X\n", (addr+b)&0xFFF, ram[(addr+b)&0xFFF]);
    }
    fprintf(o, ".end\n");
    if (o != stdout) fclose(o);

    fprintf(stderr, "[LINK] OK: imagen generada (%d bytes en RAM).\n", total_bytes);
    return 0;
}
