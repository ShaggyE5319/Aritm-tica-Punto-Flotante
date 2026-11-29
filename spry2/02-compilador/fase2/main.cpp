/* ============================================================
 * Compilador SpryC (Fase 2) - controlador principal.
 * Encadena: lexico (FLEX) -> sintactico (YACC/Bison, construye
 * AST) -> semantico (tipos) -> generacion de codigo (.asm).
 * ============================================================ */
#include <cstdio>
#include <cstring>
#include "ast.h"

extern int yyparse();
extern FILE* yyin;

int main(int argc, char** argv) {
    const char* in_path = nullptr;
    const char* out_path = nullptr;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-o") && i+1 < argc) out_path = argv[++i];
        else if (!in_path) in_path = argv[i];
    }

    if (in_path) {
        yyin = fopen(in_path, "r");
        if (!yyin) { std::fprintf(stderr, "[COMP] no se pudo abrir '%s'\n", in_path); return 1; }
    }

    std::fprintf(stderr, "[COMP] === Compilador SpryC (Fase 2) ===\n");
    std::fprintf(stderr, "[COMP] fuente: %s\n", in_path ? in_path : "<stdin>");

    std::fprintf(stderr, "[COMP] 1) analisis lexico + sintactico (YACC)...\n");
    yyparse();
    if (g_errores > 0 || !g_raiz) {
        std::fprintf(stderr, "[COMP] abortado: %d error(es) sintactico(s).\n", g_errores);
        return 1;
    }
    std::fprintf(stderr, "[COMP]    AST construido.\n");

    std::fprintf(stderr, "[COMP] 2) analisis semantico (tipos, simbolos)...\n");
    analizar_semantica(g_raiz);
    if (g_errores > 0) {
        std::fprintf(stderr, "[COMP] abortado: %d error(es) semantico(s).\n", g_errores);
        return 1;
    }

    std::fprintf(stderr, "[COMP] 3) generacion de codigo ensamblador...\n");
    FILE* out = out_path ? fopen(out_path, "w") : stdout;
    if (!out) { std::fprintf(stderr, "[COMP] no se pudo abrir salida\n"); return 1; }
    int errores_cg = generar_codigo(g_raiz, out, in_path ? in_path : "<stdin>");
    if (out != stdout) fclose(out);
    if (errores_cg > 0) {
        /* no se deja un .asm a medias: el pipeline no debe ensamblarlo */
        if (out_path) remove(out_path);
        std::fprintf(stderr, "[COMP] abortado: %d error(es) en la generacion de codigo.\n", errores_cg);
        return 1;
    }

    std::fprintf(stderr, "[COMP] OK: compilacion completada.\n");
    if (in_path) fclose(yyin);
    return 0;
}
