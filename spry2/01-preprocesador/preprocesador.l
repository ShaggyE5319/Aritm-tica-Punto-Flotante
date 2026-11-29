%{
/* ============================================================
 * FASE A - PREPROCESADOR del SPL (Spry 1.0)
 * Metalenguaje: FLEX + C.
 * Responsabilidad UNICA: gestionar macros #include y #define,
 * expandir identificadores definidos. Equivalente en LEX del
 * preprocesador.py de referencia.
 *
 * No conoce la sintaxis del ensamblador ni del compilador:
 * solo transforma texto a texto.
 * ============================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libgen.h>

#define MAX_INCLUDE_DEPTH 10
#define MAX_MACROS        1024

/* --- Tabla de macros (#define) --- */
typedef struct { char *name; char *value; } Macro;
static Macro macros[MAX_MACROS];
static int   n_macros = 0;

static char *dup_str(const char *s) {
    char *d = (char*)malloc(strlen(s) + 1);
    strcpy(d, s);
    return d;
}

static void macro_set(const char *name, const char *value) {
    for (int i = 0; i < n_macros; i++) {
        if (strcmp(macros[i].name, name) == 0) {
            free(macros[i].value);
            macros[i].value = dup_str(value ? value : "");
            return;
        }
    }
    if (n_macros >= MAX_MACROS) {
        fprintf(stderr, "[PREPROC] error: demasiadas macros definidas\n");
        exit(1);
    }
    macros[n_macros].name  = dup_str(name);
    macros[n_macros].value = dup_str(value ? value : "");
    n_macros++;
}

static const char *macro_get(const char *name) {
    for (int i = 0; i < n_macros; i++)
        if (strcmp(macros[i].name, name) == 0) return macros[i].value;
    return NULL;
}

/* --- Pila de directorios base para resolver includes relativos --- */
static char *dir_stack[MAX_INCLUDE_DEPTH + 1];
static int   include_depth = 0;

/* Salida del preprocesador */
static FILE *out = NULL;

/* Expansión recursiva de un identificador, evitando ciclos.
 * resolving[] contiene las macros actualmente en expansión. */
static void expand_identifier(const char *name,
                              const char **resolving, int n_resolving);

/* Imprime 'value' expandiendo identificadores que sean macros. */
static void expand_text(const char *value,
                        const char **resolving, int n_resolving) {
    const char *p = value;
    while (*p) {
        if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || *p == '_') {
            const char *start = p;
            while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
                   (*p >= '0' && *p <= '9') || *p == '_') p++;
            int len = (int)(p - start);
            char id[256];
            if (len < (int)sizeof(id)) { memcpy(id, start, len); id[len] = 0; }
            else { fwrite(start, 1, len, out); continue; }
            expand_identifier(id, resolving, n_resolving);
        } else {
            fputc(*p, out);
            p++;
        }
    }
}

static void expand_identifier(const char *name,
                              const char **resolving, int n_resolving) {
    const char *val = macro_get(name);
    int in_progress = 0;
    for (int i = 0; i < n_resolving; i++)
        if (strcmp(resolving[i], name) == 0) { in_progress = 1; break; }
    if (!val || in_progress) { fputs(name, out); return; }

    const char *next[MAX_MACROS];
    for (int i = 0; i < n_resolving && i < MAX_MACROS; i++) next[i] = resolving[i];
    int nn = n_resolving < MAX_MACROS ? n_resolving : MAX_MACROS - 1;
    next[nn] = name;
    expand_text(val, next, nn + 1);
}

/* Declaración de la rutina que procesa un archivo (recursiva por include). */
static int procesar_archivo(const char *path);

%}

%option noyywrap nounput noinput
%option prefix="pp"

ID   [A-Za-z_][A-Za-z0-9_]*
WS   [ \t]

%x INCLUDE_FN
%x DEFINE_NAME
%x DEFINE_VAL

%%

    /* --- Directiva #include "archivo" (toda la linea en una regla) --- */
^{WS}*#{WS}*include{WS}*\"[^\"\n]+\"[ \t]*  {
        /* extraer el nombre entre comillas */
        char fname[1024];
        const char *s = strchr(yytext, '"');
        s++;
        int i = 0;
        while (*s && *s != '"' && i < (int)sizeof(fname) - 1) fname[i++] = *s++;
        fname[i] = 0;
        char full[2048];
        if (fname[0] == '/')
            snprintf(full, sizeof(full), "%s", fname);
        else
            snprintf(full, sizeof(full), "%s/%s",
                     dir_stack[include_depth], fname);
        if (include_depth + 1 > MAX_INCLUDE_DEPTH) {
            fprintf(stderr, "[PREPROC] error: limite de inclusion (%d) excedido\n",
                    MAX_INCLUDE_DEPTH);
            exit(1);
        }
        if (procesar_archivo(full) != 0) {
            fprintf(stderr, "[PREPROC] error: no se pudo incluir '%s'\n", fname);
            exit(1);
        }
    }

    /* --- Directiva #define NOMBRE valor --- */
^{WS}*#{WS}*define{WS}+      { BEGIN(DEFINE_NAME); }

<DEFINE_NAME>{ID}           {
        /* guardamos el nombre temporalmente en una var estática */
        extern char pp_def_name[256];
        snprintf(pp_def_name, sizeof(pp_def_name), "%s", yytext);
        BEGIN(DEFINE_VAL);
    }
<DEFINE_VAL>[^\n]*          {
        extern char pp_def_name[256];
        /* recortar espacios iniciales y finales del valor */
        char *v = yytext;
        while (*v == ' ' || *v == '\t') v++;
        char *end = v + strlen(v);
        while (end > v && (end[-1] == ' ' || end[-1] == '\t')) end--;
        *end = 0;
        macro_set(pp_def_name, v);
    }
<DEFINE_VAL>\n              { BEGIN(INITIAL); fputc('\n', out); }

    /* --- Comentarios de ensamblador ';' se conservan tal cual --- */

    /* --- Identificadores: posible expansión de macro --- */
{ID}    { expand_identifier(yytext, NULL, 0); }

    /* --- Cualquier otro carácter se copia literal --- */
\n      { fputc('\n', out); }
.       { fputc(yytext[0], out); }

%%

char pp_def_name[256];

static int procesar_archivo(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;

    /* apilar directorio base del archivo incluido */
    char *copy = dup_str(path);
    char *d    = dirname(copy);
    include_depth++;
    dir_stack[include_depth] = dup_str(d);
    free(copy);

    /* guardar buffer y condicion de inicio, procesar el nuevo, restaurar */
    YY_BUFFER_STATE prev = YY_CURRENT_BUFFER;
    int prev_state = YY_START;
    YY_BUFFER_STATE buf  = pp_create_buffer(f, YY_BUF_SIZE);
    pp_switch_to_buffer(buf);
    BEGIN(INITIAL);
    pplex();
    pp_delete_buffer(buf);
    fclose(f);
    if (prev) { pp_switch_to_buffer(prev); BEGIN(prev_state); }

    free(dir_stack[include_depth]);
    include_depth--;
    return 0;
}

int main(int argc, char **argv) {
    const char *in_path = NULL, *out_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (!in_path) in_path = argv[i];
    }
    if (!in_path) {
        fprintf(stderr, "uso: preprocesador <entrada.spry> [-o salida.spp]\n");
        return 1;
    }
    out = out_path ? fopen(out_path, "w") : stdout;
    if (!out) { fprintf(stderr, "[PREPROC] no se pudo abrir salida\n"); return 1; }

    fprintf(stderr, "[PREPROC] procesando '%s'...\n", in_path);

    /* directorio base nivel 0; procesar_archivo apila a partir de 1 */
    dir_stack[0] = dup_str(".");

    if (procesar_archivo(in_path) != 0) {
        fprintf(stderr, "[PREPROC] no se pudo abrir '%s'\n", in_path);
        return 1;
    }

    if (out != stdout) fclose(out);
    fprintf(stderr, "[PREPROC] OK: %d macro(s) definida(s).\n", n_macros);
    return 0;
}
