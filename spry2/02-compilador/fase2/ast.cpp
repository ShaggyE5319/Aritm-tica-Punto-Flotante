/* Constructores del AST y utilidades de tipos. */
#include <cstdio>
#include <cstring>
#include "ast.h"

Nodo* nodo(NodoClase c) { return new Nodo(c); }

Nodo* nodo_lit_ent(long v)  { Nodo* n = new Nodo(N_LIT_ENT);  n->ival = v; n->tipo = TIPO_ENTERO;  return n; }
Nodo* nodo_lit_real(double v){Nodo* n = new Nodo(N_LIT_REAL); n->dval = v; n->tipo = TIPO_DECIMAL; return n; }
Nodo* nodo_lit_bool(long v) { Nodo* n = new Nodo(N_LIT_BOOL); n->ival = v; n->tipo = TIPO_LOGICO;  return n; }

Nodo* nodo_id(const char* s) { Nodo* n = new Nodo(N_ID); n->sval = s; return n; }

Nodo* nodo_binop(const char* op, Nodo* a, Nodo* b) {
    Nodo* n = new Nodo(N_BINOP); n->sval = op;
    n->hijos.push_back(a); n->hijos.push_back(b); return n;
}
Nodo* nodo_unop(const char* op, Nodo* a) {
    Nodo* n = new Nodo(N_UNOP); n->sval = op;
    n->hijos.push_back(a); return n;
}

TipoDato tipo_desde_nombre(const std::string& s) {
    if (s=="entero")   return TIPO_ENTERO;
    if (s=="decimal")  return TIPO_DECIMAL;
    if (s=="logico")   return TIPO_LOGICO;
    if (s=="caracter") return TIPO_CARACTER;
    if (s=="cadena")   return TIPO_CADENA;
    if (s=="memoria")  return TIPO_MEMORIA;
    if (s=="void")     return TIPO_VOID;
    return TIPO_TDA;
}

const char* nombre_tipo(TipoDato t) {
    switch (t) {
        case TIPO_ENTERO:   return "entero";
        case TIPO_DECIMAL:  return "decimal";
        case TIPO_LOGICO:   return "logico";
        case TIPO_CARACTER: return "caracter";
        case TIPO_CADENA:   return "cadena";
        case TIPO_MEMORIA:  return "memoria";
        case TIPO_VOID:     return "void";
        case TIPO_TDA:      return "tda";
        default:            return "error";
    }
}
