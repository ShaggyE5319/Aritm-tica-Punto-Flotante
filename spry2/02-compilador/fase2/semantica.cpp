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
 *  - Funciones: firma (parametros) registrada ANTES de analizar los
 *    cuerpos (permite recursion mutua), numero y tipo de argumentos
 *    en cada llamada, tipo del valor retornado.
 *  - TDA: campos por nombre, tipo de cada acceso 'x.campo', 'nuevo'.
 *  - Constantes: no pueden modificarse.
 *  - Ambitos: cada bloque { } abre un ambito (igual que codegen.cpp).
 *
 * No genera codigo. Reporta errores semanticos y cuenta.
 * ============================================================ */
#include <cstdio>
#include <map>
#include <set>
#include <vector>
#include <string>
#include "ast.h"
#include "simbolos.h"

int g_errores_sem = 0;

/* El convenio de llamada pasa los argumentos por R1..R8. */
static const int MAX_PARAMS = 8;

static void err(int linea, const std::string& m) {
    g_errores_sem++;
    std::fprintf(stderr, "[SEMANTICO] error (linea %d): %s\n", linea, m.c_str());
}

/* pila de ambitos: global + locales de funciones y bloques */
static TablaSimbolos tabla;

/* contexto de la funcion que se esta analizando */
static bool     en_funcion = false;
static TipoDato ret_actual = TIPO_VOID;

/* funciones y TDA ya registrados en la pre-pasada (no se registran dos veces) */
static std::set<Nodo*> registrados;

static TipoDato tipo_expr(Nodo* n);

static bool es_numerico(TipoDato t) {
    return t == TIPO_ENTERO || t == TIPO_DECIMAL || t == TIPO_LOGICO || t == TIPO_CARACTER;
}

/* promocion de tipos aritmeticos */
static TipoDato combinar(TipoDato a, TipoDato b) {
    if (a == TIPO_DECIMAL || b == TIPO_DECIMAL) return TIPO_DECIMAL;
    return TIPO_ENTERO;
}

static Simbolo* buscar_tda(const std::string& nombre) {
    Simbolo* s = tabla.buscar(nombre);
    return (s && s->clase == C_TDA) ? s : nullptr;
}

/* variable raiz de un destino: a, a[i], a[i][j], p.x, p.v[i] ... */
static Simbolo* simbolo_raiz(Nodo* n) {
    while (n) {
        if (n->clase == N_ID) return tabla.buscar(n->sval);
        if ((n->clase == N_INDICE || n->clase == N_INDICE2) && !n->sval.empty())
            return tabla.buscar(n->sval);
        if (n->clase == N_INDICE || n->clase == N_CAMPO) {
            if (n->hijos.empty()) return nullptr;
            n = n->hijos[0];
            continue;
        }
        return nullptr;
    }
    return nullptr;
}

static void comprobar_modificable(Nodo* destino, int linea) {
    Simbolo* r = simbolo_raiz(destino);
    if (r && r->clase == C_CONSTANTE)
        err(linea, "no se puede modificar la constante '" + r->nombre + "'");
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
            n->tipo_nombre = s->tipo_nombre;
            return n->tipo = s->tipo;
        }
        case N_INDICE: {
            /* arreglo[idx] (destino) o expr[idx] (expresion postfija) */
            if (!n->sval.empty()) {
                Simbolo* s = tabla.buscar(n->sval);
                if (!s) { err(n->linea, "arreglo no declarado: " + n->sval);
                          return n->tipo = TIPO_ERROR; }
                tipo_expr(n->hijos[0]);
                n->tipo_nombre = s->tipo_nombre;
                return n->tipo = s->tipo;
            } else {
                tipo_expr(n->hijos[0]); tipo_expr(n->hijos[1]);
                n->tipo_nombre = n->hijos[0]->tipo_nombre;
                return n->tipo = n->hijos[0]->tipo;
            }
        }
        case N_INDICE2: {
            Simbolo* s = tabla.buscar(n->sval);
            if (!s) { err(n->linea, "matriz no declarada: " + n->sval);
                      return n->tipo = TIPO_ERROR; }
            tipo_expr(n->hijos[0]); tipo_expr(n->hijos[1]);
            n->tipo_nombre = s->tipo_nombre;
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
            comprobar_modificable(n->hijos[0], n->linea);
            return n->tipo = tipo_expr(n->hijos[0]);
        case N_LLAMADA: {
            Simbolo* s = tabla.buscar(n->sval);
            for (auto h : n->hijos) tipo_expr(h);
            if (!s || (s->clase != C_FUNCION && s->clase != C_PROCEDIMIENTO)) {
                err(n->linea, "funcion no declarada: " + n->sval);
                return n->tipo = TIPO_ERROR;
            }
            if (n->hijos.size() != s->parametros.size()) {
                err(n->linea, "numero de argumentos incorrecto en la llamada a '" + n->sval +
                    "': se esperaban " + std::to_string(s->parametros.size()) +
                    " y se dieron " + std::to_string(n->hijos.size()));
            } else {
                for (size_t i = 0; i < n->hijos.size(); i++) {
                    TipoDato pa = s->parametros[i].tipo, ta = n->hijos[i]->tipo;
                    if (ta == TIPO_ERROR) continue;
                    if (pa == TIPO_ENTERO && ta == TIPO_DECIMAL)
                        err(n->linea, "argumento " + std::to_string(i + 1) + " de '" + n->sval +
                            "': se pasa un decimal a un parametro entero");
                    else if (pa == TIPO_DECIMAL && !es_numerico(ta))
                        err(n->linea, "argumento " + std::to_string(i + 1) + " de '" + n->sval +
                            "': se esperaba un valor numerico");
                }
            }
            return n->tipo = s->tipo;
        }
        case N_DIR_MEM:
            tipo_expr(n->hijos[0]);
            return n->tipo = TIPO_ENTERO;
        case N_CAMPO: {
            /* base.campo : el tipo sale de la declaracion del TDA */
            if (n->hijos.empty()) return n->tipo = TIPO_ERROR;
            TipoDato tb = tipo_expr(n->hijos[0]);
            if (tb == TIPO_ERROR) return n->tipo = TIPO_ERROR;
            if (tb != TIPO_TDA) {
                err(n->linea, "se accede al campo '" + n->sval + "' de algo que no es un TDA");
                return n->tipo = TIPO_ERROR;
            }
            Simbolo* t = buscar_tda(n->hijos[0]->tipo_nombre);
            if (!t) {
                err(n->linea, "tipo TDA no declarado: '" + n->hijos[0]->tipo_nombre + "'");
                return n->tipo = TIPO_ERROR;
            }
            auto it = t->campos.find(n->sval);
            if (it == t->campos.end()) {
                err(n->linea, "el TDA '" + t->nombre + "' no tiene el campo '" + n->sval + "'");
                return n->tipo = TIPO_ERROR;
            }
            n->tipo_nombre = it->second.tipo_nombre;
            return n->tipo = it->second.tipo;
        }
        case N_NUEVO: {
            for (auto h : n->hijos) tipo_expr(h);
            Simbolo* t = buscar_tda(n->sval);
            if (!t) {
                err(n->linea, "tipo TDA no declarado en 'nuevo': '" + n->sval + "'");
                return n->tipo = TIPO_ERROR;
            }
            n->tipo_nombre = n->sval;
            if (n->hijos.size() > t->orden_campos.size()) {
                err(n->linea, "'nuevo " + n->sval + "' recibe " + std::to_string(n->hijos.size()) +
                    " argumentos pero el TDA solo tiene " +
                    std::to_string(t->orden_campos.size()) + " campos");
            } else {
                for (size_t i = 0; i < n->hijos.size(); i++) {
                    const CampoInfo& c = t->campos[t->orden_campos[i]];
                    TipoDato ta = n->hijos[i]->tipo;
                    if (ta == TIPO_ERROR) continue;
                    if (c.tipo == TIPO_TDA || !c.dims.empty())
                        err(n->linea, "'nuevo " + n->sval + "': el campo '" + c.nombre +
                            "' (TDA, arreglo o matriz) no puede inicializarse con un argumento");
                    else if (c.tipo == TIPO_ENTERO && ta == TIPO_DECIMAL)
                        err(n->linea, "'nuevo " + n->sval + "': se asigna un decimal al campo entero '" +
                            c.nombre + "'");
                }
            }
            return n->tipo = TIPO_TDA;
        }
        default:
            return n->tipo = TIPO_ERROR;
    }
}

/* ------------------------------------------------------------
 * Pre-pasada: TDA y firmas de funciones (declaraciones globales)
 * ------------------------------------------------------------ */
static void registrar_tda(Nodo* n) {
    registrados.insert(n);
    if (tabla.existe_local(n->sval)) {
        err(n->linea, "redeclaracion de '" + n->sval + "'");
        return;
    }
    Simbolo s;
    s.nombre = n->sval; s.tipo = TIPO_TDA; s.clase = C_TDA;
    s.tipo_nombre = n->sval; s.linea_declaracion = n->linea;
    for (auto c : n->hijos) {                       /* N_CAMPO_TDA */
        if (s.campos.count(c->sval)) {
            err(c->linea, "campo duplicado '" + c->sval + "' en el TDA '" + n->sval + "'");
            continue;
        }
        CampoInfo ci;
        ci.nombre = c->sval; ci.tipo = c->tipo; ci.tipo_nombre = c->tipo_nombre;
        if (!c->hijos.empty())
            for (auto d : c->hijos[0]->hijos) {
                if (d->clase != N_LIT_ENT)
                    err(c->linea, "la dimension del campo '" + c->sval + "' debe ser un literal entero");
                else
                    ci.dims.push_back((int)d->ival);
            }
        s.campos[c->sval] = ci;
        s.orden_campos.push_back(c->sval);
    }
    tabla.declarar(s);
}

/* ¿el TDA 'desde' contiene (directa o indirectamente) un campo del TDA 'objetivo'? */
static bool contiene_tda(const std::string& desde, const std::string& objetivo,
                         std::set<std::string>& visto) {
    Simbolo* t = buscar_tda(desde);
    if (!t) return false;
    for (const std::string& nombre : t->orden_campos) {
        const CampoInfo& c = t->campos[nombre];
        if (c.tipo != TIPO_TDA) continue;
        if (c.tipo_nombre == objetivo) return true;
        if (visto.insert(c.tipo_nombre).second && contiene_tda(c.tipo_nombre, objetivo, visto))
            return true;
    }
    return false;
}

/* con todos los TDA ya registrados: los campos de tipo TDA deben existir,
 * un TDA no puede contenerse a si mismo y los valores iniciales de los
 * campos deben tener tipo compatible */
static void validar_tda(Nodo* n) {
    std::set<std::string> visto;
    if (contiene_tda(n->sval, n->sval, visto))
        err(n->linea, "el TDA '" + n->sval + "' se contiene a si mismo");
    for (auto c : n->hijos) {
        if (c->tipo == TIPO_TDA && !buscar_tda(c->tipo_nombre))
            err(c->linea, "tipo '" + c->tipo_nombre + "' no declarado en el campo '" + c->sval + "'");
        if (c->hijos.size() > 1) {
            TipoDato te = tipo_expr(c->hijos[1]);
            if (c->tipo == TIPO_ENTERO && te == TIPO_DECIMAL)
                err(c->linea, "valor inicial decimal para el campo entero '" + c->sval + "'");
        }
    }
}

static void registrar_func(Nodo* n) {
    registrados.insert(n);
    if (tabla.existe_local(n->sval)) {
        err(n->linea, "redeclaracion de '" + n->sval + "'");
        return;
    }
    Simbolo s;
    s.nombre = n->sval; s.tipo = n->tipo; s.tipo_nombre = n->tipo_nombre;
    s.clase = (n->clase == N_DECL_FUNC) ? C_FUNCION : C_PROCEDIMIENTO;
    s.linea_declaracion = n->linea;
    Nodo* params = n->hijos[0];
    if ((int)params->hijos.size() > MAX_PARAMS)
        err(n->linea, "'" + n->sval + "' declara " + std::to_string(params->hijos.size()) +
            " parametros: mas de 8 parametros no se admiten (el convenio de llamada usa R1..R8)");
    for (auto p : params->hijos) {
        int lp = p->linea ? p->linea : n->linea;
        if (p->tipo == TIPO_TDA)
            err(lp, "parametro de tipo TDA no soportado: '" + p->sval + "' en '" + n->sval + "'");
        if (!p->hijos.empty())
            err(lp, "parametro de tipo arreglo o matriz no soportado: '" + p->sval +
                "' en '" + n->sval + "'");
        ParamInfo pi; pi.nombre = p->sval; pi.tipo = p->tipo; pi.tipo_nombre = p->tipo_nombre;
        s.parametros.push_back(pi);
    }
    if (n->tipo == TIPO_TDA)
        err(n->linea, "retorno de tipo TDA no soportado en '" + n->sval + "'");
    tabla.declarar(s);
}

/* ------------------------------------------------------------
 * Compatibilidad de una asignacion / inicializacion
 * ------------------------------------------------------------ */
static void verificar_compat(TipoDato td, const std::string& tdn, Nodo* val, TipoDato te,
                             int linea, const std::string& msg_decimal, const std::string& que) {
    if (td == TIPO_ERROR || te == TIPO_ERROR) return;
    if (val->clase == N_NUEVO) {
        if (td != TIPO_TDA)
            err(linea, "'nuevo' solo puede asignarse a una variable de tipo TDA");
        else if (val->sval != tdn)
            err(linea, "no se puede asignar 'nuevo " + val->sval + "' a " + que +
                " de tipo TDA '" + tdn + "'");
        return;
    }
    if (td == TIPO_TDA || te == TIPO_TDA) {
        if (td != te || tdn != val->tipo_nombre)
            err(linea, "tipos TDA incompatibles en la asignacion a " + que);
        return;
    }
    if (td == TIPO_ENTERO && te == TIPO_DECIMAL)
        err(linea, msg_decimal);
}

static void analizar(Nodo* n);

static std::vector<int> dims_literales(Nodo* lista, int linea, const std::string& nombre) {
    std::vector<int> d;
    if (!lista) return d;
    for (auto e : lista->hijos) {
        if (e->clase != N_LIT_ENT) {
            err(linea, "la dimension de '" + nombre + "' debe ser un literal entero");
            continue;
        }
        d.push_back((int)e->ival);
    }
    return d;
}

static void declarar_sim(Nodo* n, Clase clase) {
    if (tabla.existe_local(n->sval)) {
        err(n->linea, "redeclaracion de '" + n->sval + "'");
        return;
    }
    Simbolo s;
    s.nombre = n->sval; s.tipo = n->tipo; s.clase = clase;
    s.tipo_nombre = n->tipo_nombre; s.linea_declaracion = n->linea;
    tabla.declarar(s);
}

static void analizar(Nodo* n) {
    if (!n) return;
    switch (n->clase) {
        case N_PROGRAMA:
            /* El cuerpo del programa (con las declaraciones globales antepuestas)
             * comparte el ambito global. Primero TDA y firmas de funciones. */
            for (auto b : n->hijos) {
                for (auto h : b->hijos) if (h->clase == N_DECL_TDA) registrar_tda(h);
                for (auto h : b->hijos) if (h->clase == N_DECL_TDA) validar_tda(h);
                for (auto h : b->hijos)
                    if (h->clase == N_DECL_FUNC || h->clase == N_DECL_PROC) registrar_func(h);
                for (auto h : b->hijos) analizar(h);
            }
            break;

        case N_BLOQUE:
            tabla.entrar_ambito();
            for (auto h : n->hijos) analizar(h);
            tabla.salir_ambito();
            break;
        case N_LISTA:
            for (auto h : n->hijos) analizar(h);
            break;

        case N_DECL_VAR: {
            /* hijos[0] = dimensiones (N_LISTA, vacia si es escalar), hijos[1] = init opc. */
            std::vector<int> dims = dims_literales(n->hijos.empty() ? nullptr : n->hijos[0],
                                                   n->linea, n->sval);
            Clase cl = dims.empty() ? C_VARIABLE : (dims.size() == 1 ? C_ARREGLO : C_MATRIZ);
            if (n->tipo == TIPO_TDA && !buscar_tda(n->tipo_nombre))
                err(n->linea, "tipo '" + n->tipo_nombre + "' no declarado");
            declarar_sim(n, cl);
            if (!dims.empty()) {
                Simbolo* s = tabla.buscar(n->sval);
                if (s) {
                    if (dims.size() == 1) s->longitud = dims[0];
                    else { s->filas = dims[0]; s->columnas = dims[1]; }
                }
            }
            if (n->hijos.size() > 1) {  /* tiene inicializador */
                TipoDato te = tipo_expr(n->hijos[1]);
                verificar_compat(n->tipo, n->tipo_nombre, n->hijos[1], te, n->linea,
                                 "asignar decimal a entero '" + n->sval + "'",
                                 "'" + n->sval + "'");
            }
            break;
        }
        case N_DECL_CONST:
            declarar_sim(n, C_CONSTANTE);
            tipo_expr(n->hijos[0]);
            break;
        case N_DECL_ARR: {
            tipo_expr(n->hijos[0]);           /* tamano */
            if (n->tipo == TIPO_TDA && !buscar_tda(n->tipo_nombre))
                err(n->linea, "tipo '" + n->tipo_nombre + "' no declarado");
            Simbolo s; s.nombre = n->sval; s.tipo = n->tipo; s.clase = C_ARREGLO;
            s.tipo_nombre = n->tipo_nombre; s.linea_declaracion = n->linea;
            s.longitud = (n->hijos[0]->clase==N_LIT_ENT)? (int)n->hijos[0]->ival : 0;
            if (tabla.existe_local(n->sval)) err(n->linea,"redeclaracion de '"+n->sval+"'");
            else tabla.declarar(s);
            break;
        }
        case N_DECL_MAT: {
            tipo_expr(n->hijos[0]); tipo_expr(n->hijos[1]);
            if (n->tipo == TIPO_TDA && !buscar_tda(n->tipo_nombre))
                err(n->linea, "tipo '" + n->tipo_nombre + "' no declarado");
            Simbolo s; s.nombre=n->sval; s.tipo=n->tipo; s.clase=C_MATRIZ;
            s.tipo_nombre = n->tipo_nombre; s.linea_declaracion = n->linea;
            s.filas    = (n->hijos[0]->clase==N_LIT_ENT)? (int)n->hijos[0]->ival:0;
            s.columnas = (n->hijos[1]->clase==N_LIT_ENT)? (int)n->hijos[1]->ival:0;
            if (tabla.existe_local(n->sval)) err(n->linea,"redeclaracion de '"+n->sval+"'");
            else tabla.declarar(s);
            break;
        }
        case N_DECL_TDA:
            if (!registrados.count(n)) { registrar_tda(n); validar_tda(n); }
            break;
        case N_DECL_FUNC:
        case N_DECL_PROC: {
            if (!registrados.count(n)) registrar_func(n);
            bool prev_en = en_funcion; TipoDato prev_ret = ret_actual;
            en_funcion = true; ret_actual = n->tipo;
            tabla.entrar_ambito();
            Nodo* params = n->hijos[0];
            for (auto p : params->hijos) {
                if (tabla.existe_local(p->sval)) {
                    err(n->linea, "parametro duplicado '" + p->sval + "' en '" + n->sval + "'");
                    continue;
                }
                Simbolo ps; ps.nombre=p->sval; ps.tipo=p->tipo; ps.clase=C_PARAMETRO;
                ps.tipo_nombre = p->tipo_nombre; ps.linea_declaracion = n->linea;
                tabla.declarar(ps);
            }
            analizar(n->hijos[1]);            /* cuerpo */
            tabla.salir_ambito();
            en_funcion = prev_en; ret_actual = prev_ret;
            break;
        }

        case N_ASIGN: {
            TipoDato td = tipo_expr(n->hijos[0]);
            TipoDato te = tipo_expr(n->hijos[1]);
            comprobar_modificable(n->hijos[0], n->linea);
            if (td == TIPO_TDA && n->sval != "=")
                err(n->linea, "el operador '" + n->sval + "' no se puede aplicar a un TDA");
            verificar_compat(td, n->hijos[0]->tipo_nombre, n->hijos[1], te, n->linea,
                             "asignacion de decimal a destino entero", "el destino");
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
            Simbolo* v = tabla.buscar(n->sval);
            if (!v) {
                Simbolo s; s.nombre=n->sval; s.tipo=TIPO_ENTERO; s.clase=C_VARIABLE;
                s.linea_declaracion = n->linea;
                tabla.declarar(s);
            } else if (!es_numerico(v->tipo) || v->tipo == TIPO_DECIMAL ||
                       v->clase == C_ARREGLO || v->clase == C_MATRIZ) {
                /* el ciclo compara y suma con aritmetica entera */
                err(n->linea, "la variable de control '" + n->sval + "' de 'desde' debe ser entera");
            }
            TipoDato t0 = tipo_expr(n->hijos[0]);
            TipoDato t1 = tipo_expr(n->hijos[1]);
            TipoDato t2 = tipo_expr(n->hijos[2]);
            if (t0 == TIPO_DECIMAL || t1 == TIPO_DECIMAL || t2 == TIPO_DECIMAL)
                err(n->linea, "el inicio, el limite y el paso de 'desde' deben ser enteros");
            analizar(n->hijos[3]);
            break;
        }
        case N_SEGUN:
            tipo_expr(n->hijos[0]);
            for (size_t i=1;i<n->hijos.size();i++) analizar(n->hijos[i]);
            break;
        case N_RETORNAR:
            if (!n->hijos.empty()) {
                TipoDato te = tipo_expr(n->hijos[0]);
                if (en_funcion && ret_actual == TIPO_ENTERO && te == TIPO_DECIMAL)
                    err(n->linea, "se retorna un decimal en una funcion de tipo entero");
            }
            break;
        case N_LEER:
            for (auto h : n->hijos) { tipo_expr(h); comprobar_modificable(h, n->linea); }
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
    registrados.clear();
    en_funcion = false; ret_actual = TIPO_VOID;
    g_errores_sem = 0;
    analizar(raiz);
    if (g_errores_sem == 0)
        std::fprintf(stderr, "[SEMANTICO] OK: sin errores de tipos/declaracion.\n");
    else
        std::fprintf(stderr, "[SEMANTICO] %d error(es) semantico(s).\n", g_errores_sem);
    g_errores += g_errores_sem;
}
