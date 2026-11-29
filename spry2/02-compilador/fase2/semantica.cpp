/* ============================================================
 * FASE 2 - ANALIZADOR SEMANTICO del compilador SpryC
 * Lenguaje: C++. Recorre el AST que produjo el parser YACC.
 *
 * Responsabilidades:
 *  - Construir la tabla de simbolos (variables, constantes,
 *    arreglos, matrices, funciones, procedimientos, TDA).
 *  - Verificar que toda variable/funcion usada este declarada.
 *  - Inferir y verificar TIPOS de las expresiones, anotando el
 *    tipo resultante en cada nodo (campo Nodo::tipo) para que el
 *    generador de codigo sepa cuando usar aritmetica de punto
 *    flotante (IEEE-754) frente a entera.
 *  - Promocion entero -> decimal en operaciones mixtas.
 *
 * No genera codigo. Reporta errores semanticos y cuenta.
 * ============================================================ */
#include <cstdio>
#include <map>
#include <vector>
#include <string>
#include "ast.h"
#include "simbolos.h"

int g_errores_sem = 0;

static void err(int linea, const std::string& m) {
    g_errores_sem++;
    std::fprintf(stderr, "[SEMANTICO] error (linea %d): %s\n", linea, m.c_str());
}

/* pila de ambitos: global + locales de funciones */
static TablaSimbolos tabla;

static TipoDato tipo_expr(Nodo* n);

/* promocion de tipos aritmeticos */
static TipoDato combinar(TipoDato a, TipoDato b) {
    if (a == TIPO_DECIMAL || b == TIPO_DECIMAL) return TIPO_DECIMAL;
    return TIPO_ENTERO;
}

static TipoDato tipo_expr(Nodo* n) {
    if (!n) return TIPO_ERROR;
    switch (n->clase) {
        case N_LIT_ENT:  return n->tipo = TIPO_ENTERO;
        case N_LIT_REAL: return n->tipo = TIPO_DECIMAL;
        case N_LIT_BOOL: return n->tipo = TIPO_LOGICO;
        case N_LIT_CAR:  return n->tipo = TIPO_CARACTER;
        case N_LIT_CAD:  return n->tipo = TIPO_CADENA;
        case N_ID: {
            Simbolo* s = tabla.buscar(n->sval);
            if (!s) { err(n->linea, "identificador no declarado: " + n->sval);
                      return n->tipo = TIPO_ERROR; }
            return n->tipo = s->tipo;
        }
        case N_INDICE: {
            /* arreglo[idx] o expr[idx] */
            if (!n->sval.empty()) {
                Simbolo* s = tabla.buscar(n->sval);
                if (!s) { err(n->linea, "arreglo no declarado: " + n->sval);
                          return n->tipo = TIPO_ERROR; }
                tipo_expr(n->hijos[0]);
                return n->tipo = s->tipo;
            } else {
                tipo_expr(n->hijos[0]); tipo_expr(n->hijos[1]);
                return n->tipo = n->hijos[0]->tipo;
            }
        }
        case N_INDICE2: {
            Simbolo* s = tabla.buscar(n->sval);
            if (!s) { err(n->linea, "matriz no declarada: " + n->sval);
                      return n->tipo = TIPO_ERROR; }
            tipo_expr(n->hijos[0]); tipo_expr(n->hijos[1]);
            return n->tipo = s->tipo;
        }
        case N_BINOP: {
            TipoDato a = tipo_expr(n->hijos[0]);
            TipoDato b = tipo_expr(n->hijos[1]);
            const std::string& op = n->sval;
            if (op=="=="||op=="!="||op=="<"||op=="<="||op==">"||op==">="||
                op=="&&"||op=="||")
                return n->tipo = TIPO_LOGICO;
            if (op=="%"||op=="<<"||op==">>")
                return n->tipo = TIPO_ENTERO;
            return n->tipo = combinar(a, b);
        }
        case N_UNOP: {
            TipoDato a = tipo_expr(n->hijos[0]);
            if (n->sval=="!") return n->tipo = TIPO_LOGICO;
            return n->tipo = a;
        }
        case N_TERNARIO: {
            tipo_expr(n->hijos[0]);
            TipoDato a = tipo_expr(n->hijos[1]);
            TipoDato b = tipo_expr(n->hijos[2]);
            return n->tipo = combinar(a, b);
        }
        case N_POSTINC: case N_POSTDEC:
            return n->tipo = tipo_expr(n->hijos[0]);
        case N_LLAMADA: {
            Simbolo* s = tabla.buscar(n->sval);
            for (auto h : n->hijos) tipo_expr(h);
            if (!s) { err(n->linea, "funcion no declarada: " + n->sval);
                      return n->tipo = TIPO_ERROR; }
            return n->tipo = s->tipo;
        }
        case N_DIR_MEM:
            tipo_expr(n->hijos[0]);
            return n->tipo = TIPO_ENTERO;
        case N_CAMPO:
            if (!n->hijos.empty()) tipo_expr(n->hijos[0]);
            return n->tipo = TIPO_ENTERO; /* simplificacion para campos TDA */
        case N_NUEVO:
            return n->tipo = TIPO_TDA;
        default:
            return n->tipo = TIPO_ERROR;
    }
}

static void analizar(Nodo* n);

static void declarar_sim(Nodo* n, Clase clase) {
    if (tabla.existe_local(n->sval)) {
        err(n->linea, "redeclaracion de '" + n->sval + "'");
        return;
    }
    Simbolo s;
    s.nombre = n->sval; s.tipo = n->tipo; s.clase = clase;
    s.tipo_nombre = n->tipo_nombre;
    tabla.declarar(s);
}

static void analizar(Nodo* n) {
    if (!n) return;
    switch (n->clase) {
        case N_PROGRAMA:
        case N_BLOQUE:
        case N_LISTA:
            for (auto h : n->hijos) analizar(h);
            break;

        case N_DECL_VAR:
            declarar_sim(n, C_VARIABLE);
            if (n->hijos.size() > 1) {  /* tiene inicializador */
                TipoDato te = tipo_expr(n->hijos[1]);
                if (n->tipo==TIPO_ENTERO && te==TIPO_DECIMAL)
                    err(n->linea, "asignar decimal a entero '" + n->sval + "'");
            }
            break;
        case N_DECL_CONST:
            declarar_sim(n, C_CONSTANTE);
            tipo_expr(n->hijos[0]);
            break;
        case N_DECL_ARR: {
            tipo_expr(n->hijos[0]);           /* tamano */
            Simbolo s; s.nombre = n->sval; s.tipo = n->tipo; s.clase = C_ARREGLO;
            s.longitud = (n->hijos[0]->clase==N_LIT_ENT)? (int)n->hijos[0]->ival : 0;
            if (tabla.existe_local(n->sval)) err(n->linea,"redeclaracion '"+n->sval+"'");
            else tabla.declarar(s);
            break;
        }
        case N_DECL_MAT: {
            tipo_expr(n->hijos[0]); tipo_expr(n->hijos[1]);
            Simbolo s; s.nombre=n->sval; s.tipo=n->tipo; s.clase=C_MATRIZ;
            s.filas    = (n->hijos[0]->clase==N_LIT_ENT)? (int)n->hijos[0]->ival:0;
            s.columnas = (n->hijos[1]->clase==N_LIT_ENT)? (int)n->hijos[1]->ival:0;
            if (tabla.existe_local(n->sval)) err(n->linea,"redeclaracion '"+n->sval+"'");
            else tabla.declarar(s);
            break;
        }
        case N_DECL_TDA: {
            Simbolo s; s.nombre=n->sval; s.tipo=TIPO_TDA; s.clase=C_TDA;
            tabla.declarar(s);
            break;
        }
        case N_DECL_FUNC:
        case N_DECL_PROC: {
            Simbolo s; s.nombre=n->sval; s.tipo=n->tipo;
            s.clase = (n->clase==N_DECL_FUNC)? C_FUNCION : C_PROCEDIMIENTO;
            tabla.declarar(s);
            tabla.entrar_ambito();
            Nodo* params = n->hijos[0];
            for (auto p : params->hijos) {
                Simbolo ps; ps.nombre=p->sval; ps.tipo=p->tipo; ps.clase=C_PARAMETRO;
                tabla.declarar(ps);
            }
            analizar(n->hijos[1]);            /* cuerpo */
            tabla.salir_ambito();
            break;
        }

        case N_ASIGN: {
            TipoDato td = tipo_expr(n->hijos[0]);
            TipoDato te = tipo_expr(n->hijos[1]);
            if (td==TIPO_ENTERO && te==TIPO_DECIMAL)
                err(n->linea, "asignacion de decimal a destino entero");
            break;
        }
        case N_SI:
            tipo_expr(n->hijos[0]);
            for (size_t i=1;i<n->hijos.size();i++) analizar(n->hijos[i]);
            break;
        case N_MIENTRAS:
        case N_REPETIR:
            tipo_expr(n->hijos[1]);
            analizar(n->hijos[0]);
            break;
        case N_DESDE: {
            /* declara la variable de control como entero si no existe */
            if (!tabla.buscar(n->sval)) {
                Simbolo s; s.nombre=n->sval; s.tipo=TIPO_ENTERO; s.clase=C_VARIABLE;
                tabla.declarar(s);
            }
            tipo_expr(n->hijos[0]); tipo_expr(n->hijos[1]); tipo_expr(n->hijos[2]);
            analizar(n->hijos[3]);
            break;
        }
        case N_SEGUN:
            tipo_expr(n->hijos[0]);
            for (size_t i=1;i<n->hijos.size();i++) analizar(n->hijos[i]);
            break;
        case N_RETORNAR:
            if (!n->hijos.empty()) tipo_expr(n->hijos[0]);
            break;
        case N_LEER:
            for (auto h : n->hijos) tipo_expr(h);
            break;
        case N_MOSTRAR:
            for (auto h : n->hijos) tipo_expr(h);
            break;
        case N_LEER_MEM:
            tipo_expr(n->hijos[0]);
            if (!tabla.buscar(n->sval))
                err(n->linea, "variable no declarada en lectura de memoria: "+n->sval);
            break;
        case N_ESCRIBIR_MEM:
            tipo_expr(n->hijos[0]); tipo_expr(n->hijos[1]);
            break;
        case N_EXPR_SENT:
            tipo_expr(n->hijos[0]);
            break;
        case N_ROMPER:
            break;
        default:
            /* expresiones sueltas */
            tipo_expr(n);
            break;
    }
}

void analizar_semantica(Nodo* raiz) {
    tabla.reiniciar();
    g_errores_sem = 0;
    analizar(raiz);
    if (g_errores_sem == 0)
        std::fprintf(stderr, "[SEMANTICO] OK: sin errores de tipos/declaracion.\n");
    else
        std::fprintf(stderr, "[SEMANTICO] %d error(es) semantico(s).\n", g_errores_sem);
    g_errores += g_errores_sem;
}
