/* ============================================================
 * AST del compilador SpryC (Fase 2)
 * Arbol de sintaxis abstracta construido por el parser YACC
 * (comp2_parser.y) y recorrido por el analizador semantico y
 * el generador de codigo (semantica.cpp / codegen.cpp).
 * ============================================================ */
#ifndef SPRY_AST_H
#define SPRY_AST_H

#include <string>
#include <vector>

/* --- Tipos del lenguaje --- */
enum TipoDato {
    TIPO_ENTERO, TIPO_DECIMAL, TIPO_LOGICO, TIPO_CARACTER,
    TIPO_CADENA, TIPO_MEMORIA, TIPO_VOID, TIPO_TDA, TIPO_ERROR
};

/* Valor semantico de la regla 'tipo' del parser: el tipo y, si es un tipo
 * definido por el usuario (TDA), el nombre. Es POD para poder ir en %union. */
struct TipoInfo {
    int   t;   /* TipoDato */
    char* n;   /* nombre del TDA, o nullptr para los tipos primitivos */
};

/* --- Clases de nodo del AST --- */
enum NodoClase {
    /* expresiones */
    N_LIT_ENT, N_LIT_REAL, N_LIT_BOOL, N_LIT_CAR, N_LIT_CAD,
    N_ID, N_INDICE, N_INDICE2, N_CAMPO, N_LLAMADA, N_DIR_MEM, N_NUEVO,
    N_BINOP, N_UNOP, N_TERNARIO, N_ASIGN, N_POSTINC, N_POSTDEC,
    /* sentencias */
    N_BLOQUE, N_SI, N_MIENTRAS, N_REPETIR, N_DESDE, N_SEGUN,
    N_RETORNAR, N_LEER, N_MOSTRAR, N_LEER_MEM, N_ESCRIBIR_MEM,
    N_ROMPER, N_EXPR_SENT,
    /* declaraciones */
    N_DECL_VAR, N_DECL_CONST, N_DECL_ARR, N_DECL_MAT, N_DECL_TDA,
    N_DECL_FUNC, N_DECL_PROC, N_PARAM, N_CAMPO_TDA,
    /* programa */
    N_PROGRAMA, N_LISTA
};

struct Nodo {
    NodoClase clase;
    int       linea = 0;

    /* valores de literales / nombres */
    long        ival = 0;
    double      dval = 0;
    std::string sval;         /* identificador, cadena, operador */

    /* tipo (declaraciones / resultado de expresion) */
    TipoDato    tipo = TIPO_ERROR;
    std::string tipo_nombre;  /* para tipos definidos por el usuario (TDA) */

    /* hijos */
    std::vector<Nodo*> hijos;

    Nodo(NodoClase c) : clase(c) {}
};

/* Constructores de conveniencia */
Nodo* nodo(NodoClase c);
Nodo* nodo_lit_ent(long v);
Nodo* nodo_lit_real(double v);
Nodo* nodo_lit_bool(long v);
Nodo* nodo_id(const char* s);
Nodo* nodo_binop(const char* op, Nodo* a, Nodo* b);
Nodo* nodo_unop(const char* op, Nodo* a);

/* raiz del programa (la fija el parser) */
extern Nodo* g_raiz;
extern int   g_errores;

/* nombre de tipo -> enum */
TipoDato tipo_desde_nombre(const std::string& s);
const char* nombre_tipo(TipoDato t);

/* fases posteriores */
void analizar_semantica(Nodo* raiz);
/* devuelve el numero de errores del generador (0 = el .asm es valido) */
int generar_codigo(Nodo* raiz, FILE* out, const char* fuente);

#endif
