/* ============================================================
 * FASE 2 - GENERACION DE CODIGO del compilador SpryC
 * Lenguaje: C++. Recorre el AST (ya verificado por semantica.cpp)
 * y emite ensamblador Spry 1.0, que luego pasa por el
 * preprocesador, ensamblador, enlazador y emulador.
 *
 * Convencion (igual que la fase 1, ya validada):
 *  - El resultado de toda expresion queda en R15 (ACC).
 *  - Temporales: R11 y R12 (R10 como auxiliar de ++/--). R13=SP y
 *    R14=LR no se tocan salvo por PUSH/POP/CALL/RET.
 *  - Variables/arreglos/matrices viven en RAM como palabras de
 *    64 bits, accedidas por ETIQUETA (LOAD/STORE/LEA) para que el
 *    enlazador las relocalice.
 *  - Decimales: aritmetica IEEE-754 con instrucciones FPU; los
 *    enteros se promueven con ITOF cuando el otro operando es real.
 *  - Constantes enteras que no caben en el inmediato de 16 bits sin
 *    signo de LDI se guardan en la zona de datos y se cargan con LOAD.
 *
 * Direcciones: gen_addr() deja en R15 la DIRECCION de cualquier valor
 * asignable (variable, a[i], m[i][j], ...). Lectura, asignacion,
 * asignacion compuesta, ++/-- y 'leer' comparten ese mismo camino.
 *
 * Funciones y recursion: el ISA no tiene direccionamiento base+desplazamiento,
 * asi que los parametros y las variables locales escalares siguen siendo
 * posiciones fijas de RAM. Para que la recursion funcione, cada activacion
 * GUARDA EN LA PILA los valores que tenian esas posiciones al entrar y los
 * RESTAURA al salir (ver gen_decl, N_DECL_FUNC).
 *
 * Estas son las ACCIONES SEMANTICAS que materializan el programa.
 * ============================================================ */
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <map>
#include <set>
#include "ast.h"
#include "simbolos.h"

static std::string codigo;              /* cuerpo del programa */
static std::vector<std::string> datos;  /* zona .word / .space */
static std::vector<std::string> funciones; /* codigo de funciones/procs */
static TablaSimbolos tabla;
static int etq = 0;
static std::string etiqueta_romper;     /* destino del 'romper' actual */
static std::string* destino_actual = &codigo;
static int g_errores_cg = 0;

/* funcion que se esta generando (nullptr = programa principal) */
struct Funcion {
    std::string nombre;
    std::string lbl_lr;                 /* posicion donde se guarda LR */
    std::string lbl_fin;                /* epilogo: restaura y hace RET */
    TipoDato    tipo_ret = TIPO_VOID;
    std::vector<std::string> estaticos; /* posiciones a salvar en la pila */
};
static Funcion* g_func = nullptr;

static std::string nueva_etq(const char* p) { return std::string("L_")+p+"_"+std::to_string(etq++); }
static void emit(const std::string& s)       { *destino_actual += "        " + s + "\n"; }
static void emit_lbl(const std::string& l)    { *destino_actual += l + ":\n"; }

/* error del generador: se cuenta y el compilador aborta sin dejar .asm */
static void cg_err(int linea, const std::string& m) {
    g_errores_cg++;
    std::fprintf(stderr, "[CODEGEN] error (linea %d): %s\n", linea, m.c_str());
}

static bool es_real(TipoDato t) { return t == TIPO_DECIMAL; }

/* reserva una variable escalar en la zona de datos */
static void reservar_var(const std::string& etiqueta) {
    datos.push_back(etiqueta + ":  .word 0");
}
static void reservar_espacio(const std::string& etiqueta, int palabras) {
    if (palabras < 1) palabras = 1;
    datos.push_back(etiqueta + ":  .space " + std::to_string(palabras));
}

/* ------------------------------------------------------------
 * TDA: disposicion en memoria
 *
 * Un TDA ocupa palabras consecutivas de 64 bits, un campo tras otro en el
 * orden de declaracion (un campo arreglo/matriz ocupa todas sus palabras;
 * un campo de otro TDA ocupa el tamano de ese TDA). La direccion de un
 * campo es la del TDA mas offset*8, todo calculado en compilacion.
 * ------------------------------------------------------------ */
struct CampoLay {
    std::string      nombre;
    TipoDato         tipo = TIPO_ERROR;
    std::string      tn;            /* nombre del TDA, si el campo es de tipo TDA */
    std::vector<int> dims;          /* vacio = escalar */
    int              offset = 0;    /* en palabras desde el inicio del TDA */
    int              palabras = 1;
    Nodo*            init = nullptr;/* valor por defecto declarado en el campo */
};
struct TdaLay {
    std::string nombre;
    std::vector<CampoLay> campos;
    int  palabras = 1;
    bool listo = false, en_curso = false;
    bool invalido = false;          /* se contiene a si mismo (directa o indirectamente) */
    Nodo* nodo = nullptr;           /* N_DECL_TDA */
};
static std::map<std::string, TdaLay> layouts;

static TdaLay* layout(const std::string& nombre, int linea);

/* palabras de 64 bits que ocupa un valor del tipo dado */
static int palabras_de(TipoDato t, const std::string& tn, int linea) {
    if (t != TIPO_TDA) return 1;
    TdaLay* l = layout(tn, linea);
    return l ? l->palabras : 1;
}

/* calcula (una vez) el layout del TDA 'nombre' */
static TdaLay* layout(const std::string& nombre, int linea) {
    auto it = layouts.find(nombre);
    if (it == layouts.end()) { cg_err(linea, "tipo TDA no declarado: '" + nombre + "'"); return nullptr; }
    TdaLay* t = &it->second;
    if (t->listo) return t->invalido ? nullptr : t;
    if (t->en_curso) {
        cg_err(linea, "el TDA '" + nombre + "' se contiene a si mismo");
        t->invalido = true;
        return nullptr;
    }
    t->en_curso = true;
    int off = 0;
    for (auto c : t->nodo->hijos) {                 /* N_CAMPO_TDA */
        CampoLay cl;
        cl.nombre = c->sval; cl.tipo = c->tipo; cl.tn = c->tipo_nombre;
        if (!c->hijos.empty())
            for (auto d : c->hijos[0]->hijos) cl.dims.push_back((int)d->ival);
        if (c->hijos.size() > 1) cl.init = c->hijos[1];
        int p = palabras_de(cl.tipo, cl.tn, c->linea);
        for (int d : cl.dims) p *= d;
        cl.palabras = p; cl.offset = off; off += p;
        t->campos.push_back(cl);
    }
    t->palabras = off > 0 ? off : 1;
    t->en_curso = false; t->listo = true;
    return t->invalido ? nullptr : t;
}

/* junta todos los N_DECL_TDA del AST (estan antes o dentro del programa) */
static void recolectar_tda(Nodo* n) {
    if (!n) return;
    if (n->clase == N_DECL_TDA) {
        TdaLay t; t.nombre = n->sval; t.nodo = n;
        layouts[n->sval] = t;
    }
    for (auto h : n->hijos) recolectar_tda(h);
}

/* --- declaracion de simbolos con etiquetas de datos --- */
static Simbolo* declarar(const std::string& nombre, TipoDato tipo, Clase clase,
                         int longitud=0, int filas=0, int cols=0,
                         const std::string& tnombre="") {
    Simbolo s; s.nombre=nombre; s.tipo=tipo; s.clase=clase;
    s.longitud=longitud; s.filas=filas; s.columnas=cols; s.tipo_nombre=tnombre;
    s.etiqueta = "var_" + nombre + "_" + std::to_string(etq++);
    tabla.declarar(s);
    /* dentro de una funcion, las posiciones escalares se salvan/restauran
     * en cada activacion para que la recursion no pise a la llamadora */
    if (g_func && tipo != TIPO_TDA &&
        (clase == C_VARIABLE || clase == C_PARAMETRO || clase == C_CONSTANTE))
        g_func->estaticos.push_back(s.etiqueta);
    return tabla.buscar(nombre);
}

/* Descripcion de lo que "es" un valor asignable: su tipo y las dimensiones
 * que aun le quedan por indexar (m[i] de una matriz 3x3 tiene dims={3}). */
struct LV {
    TipoDato         tipo = TIPO_ERROR;
    std::string      tn;       /* nombre del TDA, si aplica */
    std::vector<int> dims;
};

/* forward */
static void gen_expr(Nodo* n);      /* deja resultado en R15 */
static void gen_sent(Nodo* n);
static LV   gen_addr(Nodo* n);      /* deja DIRECCION en R15 */

/* ------------------------------------------------------------
 * Expresiones
 * ------------------------------------------------------------ */

/* entero a R15; si no cabe en el inmediato de 16 bits sin signo, va por memoria */
static void gen_lit_ent(long v) {
    if (v >= 0 && v <= 0xFFFF) {
        emit("LDI $r15, #" + std::to_string(v));
        return;
    }
    char buf[64];
    std::string c = "iconst_" + std::to_string(etq++);
    std::snprintf(buf, sizeof(buf), "%s:  .word 0x%016llX", c.c_str(), (unsigned long long)v);
    datos.push_back(std::string(buf) + "   ; " + std::to_string(v));
    emit("LOAD $r15, " + c + "   ; entero " + std::to_string(v));
}

/* R15 = R11 <op> R12 (la promocion a real ya se hizo) */
static void emit_op_arit(char o, bool real) {
    if      (o=='+') emit(real? "FADD $r15,$r11,$r12" : "ADD $r15,$r11,$r12");
    else if (o=='-') emit(real? "FSUB $r15,$r11,$r12" : "SUB $r15,$r11,$r12");
    else if (o=='*') emit(real? "FMUL $r15,$r11,$r12" : "MUL $r15,$r11,$r12");
    else if (o=='/') emit(real? "FDIV $r15,$r11,$r12" : "DIV $r15,$r11,$r12");
    else if (o=='%') emit("MOD $r15,$r11,$r12");
}

static void gen_binop(Nodo* n) {
    const std::string& op = n->sval;

    /* cortocircuito logico */
    if (op=="&&" || op=="||") {
        std::string lfin = nueva_etq("lgc");
        gen_expr(n->hijos[0]);
        emit("LDI $r11, #0");
        emit("CMP $r15, $r11");
        if (op=="&&") {
            std::string lf = nueva_etq("and_f");
            emit("JZ " + lf);               /* izq falso -> resultado 0 */
            gen_expr(n->hijos[1]);
            emit("LDI $r11, #0");
            emit("CMP $r15, $r11");
            emit("JZ " + lf);
            emit("LDI $r15, #1"); emit("JMP " + lfin);
            emit_lbl(lf); emit("LDI $r15, #0");
            emit_lbl(lfin);
        } else { /* || */
            std::string lt = nueva_etq("or_t");
            emit("JNZ " + lt);
            gen_expr(n->hijos[1]);
            emit("LDI $r11, #0");
            emit("CMP $r15, $r11");
            emit("JNZ " + lt);
            emit("LDI $r15, #0"); emit("JMP " + lfin);
            emit_lbl(lt); emit("LDI $r15, #1");
            emit_lbl(lfin);
        }
        return;
    }

    TipoDato ta = n->hijos[0]->tipo, tb = n->hijos[1]->tipo;
    bool real = es_real(ta) || es_real(tb);

    gen_expr(n->hijos[0]);           /* izq -> R15 */
    emit("PUSH $r15");
    gen_expr(n->hijos[1]);           /* der -> R15 */
    emit("MOV $r12, $r15             ; derecho");
    emit("POP $r11                   ; izquierdo");
    if (real) {
        if (!es_real(ta)) emit("ITOF $r11, $r11, $r11");
        if (!es_real(tb)) emit("ITOF $r12, $r12, $r12");
    }

    /* comparaciones -> 0/1.
     * CMP (enteros) y FCMP (reales) fijan Z y N (V siempre es 0). Con V=0:
     *   JZ -> igual ; JNZ -> distinto ; JL -> N!=V => N=1 (menor) ;
     *   JG -> Z=0 y N=V => Z=0 y N=0 (mayor).
     * Esto vale igual para enteros y reales.
     *
     * FCMP se escribe con TRES operandos ($r0 es el 'rd', que FCMP no usa):
     * el ensamblador solo trata CMP y TEST como instrucciones de dos fuentes,
     * asi que 'FCMP $r11, $r12' se codificaba como rd=r11, rf1=r12, rf2=r0 y
     * comparaba R12 contra R0 en lugar de R11 contra R12. */
    if (op=="=="||op=="!="||op=="<"||op=="<="||op==">"||op==">=") {
        if (real) emit("FCMP $r0, $r11, $r12"); else emit("CMP $r11, $r12");
        std::string lt = nueva_etq("cmp_t"), lx = nueva_etq("cmp_x");
        /* salto que indica VERDADERO (directo) o que hay que invertir */
        const char* j = "JMP"; bool invertir = false;
        if (op=="==")       j = "JZ";
        else if (op=="!=")  j = "JNZ";
        else if (op=="<")   j = "JL";
        else if (op==">")   j = "JG";
        else if (op=="<=") { j = "JG"; invertir = true; }  /* <= es NO (>) */
        else if (op==">=") { j = "JL"; invertir = true; }  /* >= es NO (<) */

        emit(std::string(j) + " " + lt);
        emit(invertir? "LDI $r15, #1" : "LDI $r15, #0");
        emit("JMP " + lx);
        emit_lbl(lt);
        emit(invertir? "LDI $r15, #0" : "LDI $r15, #1");
        emit_lbl(lx);
        return;
    }

    /* aritmetica / bits */
    if (op=="+" || op=="-" || op=="*" || op=="/" || op=="%") emit_op_arit(op[0], real);
    else if (op=="<<") emit("SHL $r15,$r11,$r12");
    else if (op==">>") emit("SHR $r15,$r11,$r12");
}

static void gen_expr(Nodo* n) {
    if (!n) return;
    switch (n->clase) {
        case N_LIT_ENT:
            gen_lit_ent(n->ival);
            break;
        case N_LIT_BOOL:
            emit("LDI $r15, #" + std::to_string(n->ival));
            break;
        case N_LIT_REAL: {
            /* constante decimal exacta: se guarda el patron IEEE-754 de 64 bits
             * en la zona de datos y se carga con LOAD (precision completa). */
            unsigned long long bits;
            double d = n->dval;
            __builtin_memcpy(&bits, &d, 8);
            char buf[64];
            std::string etq_c = "fconst_" + std::to_string(etq++);
            snprintf(buf, sizeof(buf), "%s:  .word 0x%016llX", etq_c.c_str(), bits);
            datos.push_back(std::string(buf) + "   ; " + std::to_string(d));
            emit("LOAD $r15, " + etq_c + "   ; decimal " + std::to_string(d));
            break;
        }
        case N_LIT_CAD:
            /* el emulador solo tiene salida numerica (OUT puertos 0 y 1): una
             * cadena no se puede mostrar. Se avisa en vez de imprimir un 0 en silencio. */
            std::fprintf(stderr, "[CODEGEN] aviso (linea %d): la cadena %s no se puede mostrar ni usar "
                                 "(Spry 1.0 no tiene salida de texto); se evalua como 0\n",
                         n->linea, n->sval.c_str());
            emit("LDI $r15, #0               ; cadena no soportada");
            break;
        case N_LIT_CAR:
            emit("LDI $r15, #" + std::to_string((long)(unsigned char)
                 (n->sval.size()>=2? n->sval[1] : '?')));
            break;
        case N_ID: {
            Simbolo* s = tabla.buscar(n->sval);
            if (s) emit("LOAD $r15, " + s->etiqueta + "   ; " + n->sval);
            else   emit("LDI  $r15, #0            ; ??? " + n->sval);
            break;
        }
        case N_INDICE:
        case N_INDICE2:
        case N_CAMPO: {
            gen_addr(n);                     /* direccion -> R15 */
            emit("MOV   $r11, $r15");
            emit("LOADA $r15, $r11           ; cargar elemento");
            break;
        }
        case N_BINOP: gen_binop(n); break;
        case N_UNOP: {
            const std::string& op = n->sval;
            if (op=="-") {
                gen_expr(n->hijos[0]);
                if (es_real(n->hijos[0]->tipo)) {
                    emit("FLDI $r11, #0"); emit("FSUB $r15,$r11,$r15");
                } else { emit("LDI $r11,#0"); emit("SUB $r15,$r11,$r15"); }
            } else if (op=="!") {
                gen_expr(n->hijos[0]);
                std::string lf=nueva_etq("not_f"), lx=nueva_etq("not_x");
                emit("LDI $r11,#0"); emit("CMP $r15,$r11");
                emit("JZ "+lf); emit("LDI $r15,#0"); emit("JMP "+lx);
                emit_lbl(lf); emit("LDI $r15,#1"); emit_lbl(lx);
            } else if (op=="~") {
                gen_expr(n->hijos[0]); emit("NOT $r15");
            } else { /* + */ gen_expr(n->hijos[0]); }
            break;
        }
        case N_TERNARIO: {
            /* si las ramas difieren (entero/decimal) la entera se promueve */
            bool real = es_real(n->tipo);
            std::string lelse=nueva_etq("ter_e"), lfin=nueva_etq("ter_x");
            gen_expr(n->hijos[0]);
            emit("LDI $r11,#0"); emit("CMP $r15,$r11"); emit("JZ "+lelse);
            gen_expr(n->hijos[1]);
            if (real && !es_real(n->hijos[1]->tipo)) emit("ITOF $r15,$r15,$r15");
            emit("JMP "+lfin);
            emit_lbl(lelse);
            gen_expr(n->hijos[2]);
            if (real && !es_real(n->hijos[2]->tipo)) emit("ITOF $r15,$r15,$r15");
            emit_lbl(lfin);
            break;
        }
        case N_POSTINC: case N_POSTDEC: {
            /* postfijo: el valor de la expresion es el ANTERIOR al cambio */
            Nodo* v = n->hijos[0];
            bool inc = (n->clase == N_POSTINC);
            bool real = es_real(n->tipo);
            Simbolo* s = (v->clase == N_ID) ? tabla.buscar(v->sval) : nullptr;
            if (s && (s->clase == C_VARIABLE || s->clase == C_PARAMETRO)) {
                emit("LOAD $r15, " + s->etiqueta + "   ; valor anterior");
                emit("MOV  $r11, $r15");
                if (real) {
                    emit("FLDI $r10, #1000          ; 1.0");
                    emit(inc ? "FADD $r11,$r11,$r10" : "FSUB $r11,$r11,$r10");
                } else emit(inc ? "INC $r11" : "DEC $r11");
                emit("STORE $r11, " + s->etiqueta);
            } else {
                gen_addr(v);                       /* direccion -> R15 */
                emit("MOV   $r12, $r15           ; direccion");
                emit("LOADA $r15, $r12           ; valor anterior");
                emit("MOV   $r11, $r15");
                if (real) {
                    emit("FLDI $r10, #1000          ; 1.0");
                    emit(inc ? "FADD $r11,$r11,$r10" : "FSUB $r11,$r11,$r10");
                } else emit(inc ? "INC $r11" : "DEC $r11");
                emit("STORER $r11, $r12");
            }
            break;
        }
        case N_LLAMADA: {
            /* Convenio de llamada:
             *  - el llamador apila los argumentos de izquierda a derecha
             *    (promoviendo entero -> decimal si el parametro es decimal),
             *  - CALL guarda la direccion de retorno en R14 (LR),
             *  - la funcion (en su prologo) saca los argumentos de la pila,
             *  - el resultado se devuelve en R15 (ACC).
             * La funcion limpia sus propios argumentos; el llamador no. */
            Simbolo* s = tabla.buscar(n->sval);
            size_t i = 0;
            for (auto a : n->hijos) {
                gen_expr(a);
                if (s && i < s->parametros.size() &&
                    s->parametros[i].tipo == TIPO_DECIMAL && !es_real(a->tipo))
                    emit("ITOF $r15,$r15,$r15   ; argumento entero -> decimal");
                emit("PUSH $r15");
                i++;
            }
            emit("CALL func_" + n->sval + "   ; llamar " + n->sval);
            /* el valor de retorno queda en R15 */
            break;
        }
        case N_DIR_MEM: {
            /* {expr}: la direccion inmediata actua como valor */
            gen_expr(n->hijos[0]);
            break;
        }
        case N_NUEVO:
            cg_err(n->linea, "'nuevo' solo se admite como inicializador o asignacion de una variable TDA");
            emit("LDI $r15, #0");
            break;
        default:
            emit("LDI $r15, #0");
            break;
    }
}

/* ------------------------------------------------------------
 * Direcciones de valores asignables
 * ------------------------------------------------------------ */

/* palabras que ocupa cada elemento al indexar la primera dimension de 'l' */
static int paso_indexacion(const LV& l, int linea) {
    int p = palabras_de(l.tipo, l.tn, linea);
    for (size_t i = 1; i < l.dims.size(); i++) p *= l.dims[i];
    return p;
}

/* R15 = direccion base de 'l'; deja en R15 la direccion de l[idx] */
static void indexar(LV& l, Nodo* idx, int linea) {
    if (l.dims.empty()) {
        cg_err(linea, "se indexa algo que no es un arreglo ni una matriz");
        return;
    }
    int paso = paso_indexacion(l, linea);
    emit("PUSH $r15                  ; direccion base");
    gen_expr(idx);                              /* indice -> R15 */
    emit("MULI $r15, $r15, #" + std::to_string(paso * 8) + "   ; indice*tamano");
    emit("POP  $r11");
    emit("ADD  $r15, $r11, $r15      ; base + desplazamiento");
    l.dims.erase(l.dims.begin());
}

static LV gen_addr(Nodo* n) {
    LV l;
    switch (n->clase) {
        case N_ID: {
            Simbolo* s = tabla.buscar(n->sval);
            if (!s) {
                cg_err(n->linea, "identificador no declarado: " + n->sval);
                emit("LDI $r15, #0");
                return l;
            }
            emit("LEA  $r15, " + s->etiqueta + "   ; &" + n->sval);
            l.tipo = s->tipo; l.tn = s->tipo_nombre;
            if (s->clase == C_ARREGLO)      l.dims = { s->longitud };
            else if (s->clase == C_MATRIZ)  l.dims = { s->filas, s->columnas };
            return l;
        }
        case N_INDICE: {
            if (!n->sval.empty()) {            /* forma de destino: ID[expr] */
                Nodo base(N_ID); base.sval = n->sval; base.linea = n->linea;
                l = gen_addr(&base);
                indexar(l, n->hijos[0], n->linea);
            } else {                           /* forma postfija: expr[expr] */
                l = gen_addr(n->hijos[0]);
                indexar(l, n->hijos[1], n->linea);
            }
            return l;
        }
        case N_INDICE2: {                      /* ID[expr][expr] */
            Nodo base(N_ID); base.sval = n->sval; base.linea = n->linea;
            l = gen_addr(&base);
            indexar(l, n->hijos[0], n->linea);
            indexar(l, n->hijos[1], n->linea);
            return l;
        }
        case N_CAMPO: {                        /* base.campo */
            l = gen_addr(n->hijos[0]);         /* direccion del TDA -> R15 */
            if (l.tipo != TIPO_TDA || !l.dims.empty()) {
                cg_err(n->linea, "se accede al campo '" + n->sval + "' de algo que no es un TDA");
                return LV();
            }
            TdaLay* t = layout(l.tn, n->linea);
            if (!t) return LV();
            const CampoLay* campo = nullptr;
            for (auto& c : t->campos) if (c.nombre == n->sval) { campo = &c; break; }
            if (!campo) {
                cg_err(n->linea, "el TDA '" + t->nombre + "' no tiene el campo '" + n->sval + "'");
                return LV();
            }
            if (campo->offset)
                emit("ADDI $r15, #" + std::to_string(campo->offset * 8) + "   ; campo " + n->sval);
            LV r; r.tipo = campo->tipo; r.tn = campo->tn; r.dims = campo->dims;
            return r;
        }
        default:
            cg_err(n->linea, "la expresion no es un valor asignable (no tiene direccion)");
            emit("LDI $r15, #0");
            return l;
    }
}

/* ------------------------------------------------------------
 * Sentencias
 * ------------------------------------------------------------ */
static bool es_escalar_simple(Simbolo* s) {
    return s && s->tipo != TIPO_TDA &&
           (s->clase == C_VARIABLE || s->clase == C_PARAMETRO || s->clase == C_CONSTANTE);
}

/* --- construccion y copia de TDA ---
 * En todas, la DIRECCION del TDA destino esta en el tope de la pila y se
 * conserva (quien llama la desapila). Asi se pueden evaluar expresiones
 * (que usan R11/R12/R15 y la pila de forma balanceada) entre campo y campo. */

/* R15 = valor ya calculado; lo guarda en el campo de offset 'offset' (palabras) */
static void gen_guardar_campo(int offset) {
    emit("POP  $r11");                  /* direccion del TDA ... */
    emit("PUSH $r11");                  /* ... que se conserva en la pila */
    if (offset) emit("ADDI $r11, #" + std::to_string(offset * 8));
    emit("STORER $r15, $r11");
}

/* valores por defecto declarados en los campos (CampoTDA ::= ... "=" Expresion).
 * Recursivo: un campo de tipo TDA aplica los valores por defecto de SU tipo,
 * con el desplazamiento acumulado 'base' (en palabras). */
static void gen_tda_defaults(TdaLay* t, int base) {
    for (auto& c : t->campos) {
        if (c.tipo == TIPO_TDA && c.dims.empty()) {
            if (c.init) {
                cg_err(c.init->linea, "valor inicial no soportado en el campo '" + c.nombre + "' (TDA)");
                continue;
            }
            TdaLay* sub = layout(c.tn, 0);
            if (sub) gen_tda_defaults(sub, base + c.offset);
            continue;
        }
        if (!c.init) continue;
        if (!c.dims.empty() || c.tipo == TIPO_TDA) {
            cg_err(c.init->linea, "valor inicial no soportado en el campo '" + c.nombre +
                                  "' (arreglo o matriz)");
            continue;
        }
        gen_expr(c.init);
        if (c.tipo == TIPO_DECIMAL && !es_real(c.init->tipo)) emit("ITOF $r15,$r15,$r15");
        gen_guardar_campo(base + c.offset);
    }
}

/* deja el TDA destino con el valor de 'val':
 *   nullptr           -> solo los valores por defecto
 *   nuevo T(a, b, ...) -> defaults y luego los argumentos, por orden de campo
 *   otro TDA de tipo T -> copia palabra a palabra                            */
static void gen_tda_construir(TdaLay* t, Nodo* val, int linea) {
    if (!val) { gen_tda_defaults(t, 0); return; }
    if (val->clase == N_NUEVO) {
        gen_tda_defaults(t, 0);
        for (size_t i = 0; i < val->hijos.size(); i++) {
            if (i >= t->campos.size()) {
                cg_err(val->linea, "demasiados argumentos en 'nuevo " + t->nombre + "'");
                break;
            }
            CampoLay& c = t->campos[i];
            if (c.tipo == TIPO_TDA || !c.dims.empty()) {
                cg_err(val->linea, "el campo '" + c.nombre + "' no puede inicializarse con un argumento");
                continue;
            }
            Nodo* a = val->hijos[i];
            gen_expr(a);
            if (c.tipo == TIPO_DECIMAL && !es_real(a->tipo)) emit("ITOF $r15,$r15,$r15");
            gen_guardar_campo(c.offset);
        }
        return;
    }
    LV src = gen_addr(val);                       /* direccion origen -> R15 */
    if (src.tipo != TIPO_TDA || src.tn != t->nombre || !src.dims.empty()) {
        cg_err(linea, "se esperaba un valor del TDA '" + t->nombre + "'");
        return;
    }
    if (t->palabras > 64) {
        cg_err(linea, "el TDA '" + t->nombre + "' es demasiado grande para copiarlo (" +
                      std::to_string(t->palabras) + " palabras)");
        return;
    }
    emit("MOV  $r12, $r15            ; direccion origen");
    emit("POP  $r11");
    emit("PUSH $r11                  ; direccion destino (se conserva)");
    for (int k = 0; k < t->palabras; k++) {
        emit("LOADA  $r15, $r12");
        emit("STORER $r15, $r11");
        if (k + 1 < t->palabras) { emit("ADDI $r12, #8"); emit("ADDI $r11, #8"); }
    }
}

static void gen_asign(Nodo* n) {
    Nodo* dest = n->hijos[0];
    Nodo* val  = n->hijos[1];
    const std::string& op = n->sval;

    /* destino escalar simple (camino rapido: LOAD/STORE por etiqueta) */
    if (dest->clase == N_ID) {
        Simbolo* s = tabla.buscar(dest->sval);
        if (!s) { cg_err(n->linea, "destino no declarado: " + dest->sval); return; }
        if (es_escalar_simple(s)) {
            if (op == "=") {
                gen_expr(val);
                if (s->tipo==TIPO_DECIMAL && !es_real(val->tipo)) emit("ITOF $r15,$r15,$r15");
                emit("STORE $r15, " + s->etiqueta + "   ; " + dest->sval);
            } else {
                /* compuesto: dest op= val  ->  dest = dest <op> val */
                emit("LOAD $r15, " + s->etiqueta);
                emit("PUSH $r15");
                gen_expr(val);
                emit("MOV $r12, $r15");
                emit("POP $r11");
                bool real = (s->tipo==TIPO_DECIMAL) || es_real(val->tipo);
                if (real) { if (s->tipo!=TIPO_DECIMAL) emit("ITOF $r11,$r11,$r11");
                            if (!es_real(val->tipo)) emit("ITOF $r12,$r12,$r12"); }
                emit_op_arit(op[0], real);
                emit("STORE $r15, " + s->etiqueta);
            }
            return;
        }
    }

    /* cualquier otro destino (a[i], m[i][j], ...): se calcula su direccion */
    LV l = gen_addr(dest);                   /* direccion -> R15 */
    if (l.tipo == TIPO_TDA && l.dims.empty()) {
        /* asignacion de un TDA completo: copia o 'nuevo' */
        if (op != "=") { cg_err(n->linea, "el operador '" + op + "' no se puede aplicar a un TDA"); return; }
        TdaLay* t = layout(l.tn, n->linea);
        if (!t) return;
        emit("PUSH $r15                  ; direccion destino");
        gen_tda_construir(t, val, n->linea);
        emit("POP  $r11");
        return;
    }
    emit("PUSH $r15                  ; direccion destino");
    if (op == "=") {
        gen_expr(val);
        if (es_real(l.tipo) && !es_real(val->tipo)) emit("ITOF $r15,$r15,$r15");
        emit("POP  $r11                  ; direccion");
        emit("STORER $r15, $r11          ; destino = valor");
    } else {
        /* compuesto sobre un elemento: se lee, se opera y se vuelve a escribir.
         * Antes el operador se perdia y se compilaba como '='. */
        emit("MOV  $r11, $r15");
        emit("LOADA $r15, $r11           ; valor actual");
        emit("PUSH $r15");
        gen_expr(val);
        emit("MOV  $r12, $r15            ; operando derecho");
        emit("POP  $r11                  ; valor actual");
        bool real = es_real(l.tipo) || es_real(val->tipo);
        if (real) { if (!es_real(l.tipo)) emit("ITOF $r11,$r11,$r11");
                    if (!es_real(val->tipo)) emit("ITOF $r12,$r12,$r12"); }
        emit_op_arit(op[0], real);
        emit("POP  $r11                  ; direccion");
        emit("STORER $r15, $r11          ; destino = destino <op> valor");
    }
}

/* dimensiones literales de 'entero v[5]' / 'entero m[2][3]' */
static std::vector<int> dims_de_decl(Nodo* lista, int linea) {
    std::vector<int> d;
    if (!lista) return d;
    for (auto e : lista->hijos) {
        if (e->clase != N_LIT_ENT || e->ival < 1) {
            cg_err(linea, "la dimension debe ser un literal entero positivo");
            d.push_back(1);
        } else d.push_back((int)e->ival);
    }
    return d;
}

/* Datos globales ya declarados por adelantado (ver generar_codigo): las
 * funciones se generan ANTES que el cuerpo del programa, y para que puedan
 * usar las variables globales estas deben existir ya en la tabla de simbolos. */
static std::set<Nodo*> predeclarados;

/* Declara una variable, constante, arreglo o matriz y reserva su almacenamiento.
 * No emite codigo (la inicializacion la emite gen_decl donde esta la declaracion).
 * Devuelve el simbolo, o nullptr si hubo un error. */
static Simbolo* declarar_dato(Nodo* n) {
    switch (n->clase) {
        case N_DECL_VAR: {
            std::vector<int> dims = dims_de_decl(n->hijos.empty() ? nullptr : n->hijos[0], n->linea);
            if (!dims.empty()) {
                /* arreglo o matriz declarado como 'tipo id[n]' / 'tipo id[f][c]' */
                int total = 1;
                for (int d : dims) total *= d;
                total *= palabras_de(n->tipo, n->tipo_nombre, n->linea);
                Simbolo* s;
                if (dims.size() == 1)
                    s = declarar(n->sval, n->tipo, C_ARREGLO, dims[0], 0, 0, n->tipo_nombre);
                else
                    s = declarar(n->sval, n->tipo, C_MATRIZ, dims[0]*dims[1], dims[0], dims[1], n->tipo_nombre);
                reservar_espacio(s->etiqueta, total);
                return s;
            }
            if (n->tipo == TIPO_TDA) {
                /* variable TDA: bloque de palabras consecutivas */
                TdaLay* t = layout(n->tipo_nombre, n->linea);
                if (!t) return nullptr;
                Simbolo* s = declarar(n->sval, TIPO_TDA, C_VARIABLE, 0, 0, 0, n->tipo_nombre);
                reservar_espacio(s->etiqueta, t->palabras);
                return s;
            }
            Simbolo* s = declarar(n->sval, n->tipo, C_VARIABLE, 0, 0, 0, n->tipo_nombre);
            reservar_var(s->etiqueta);
            return s;
        }
        case N_DECL_CONST: {
            Simbolo* s = declarar(n->sval, n->tipo, C_CONSTANTE);
            reservar_var(s->etiqueta);
            return s;
        }
        case N_DECL_ARR: {
            int len = (n->hijos[0]->clase==N_LIT_ENT)? (int)n->hijos[0]->ival : 1;
            Simbolo* s = declarar(n->sval, n->tipo, C_ARREGLO, len, 0, 0, n->tipo_nombre);
            reservar_espacio(s->etiqueta, len * palabras_de(n->tipo, n->tipo_nombre, n->linea));
            return s;
        }
        case N_DECL_MAT: {
            int f = (n->hijos[0]->clase==N_LIT_ENT)? (int)n->hijos[0]->ival:1;
            int c = (n->hijos[1]->clase==N_LIT_ENT)? (int)n->hijos[1]->ival:1;
            Simbolo* s = declarar(n->sval, n->tipo, C_MATRIZ, f*c, f, c, n->tipo_nombre);
            reservar_espacio(s->etiqueta, f*c * palabras_de(n->tipo, n->tipo_nombre, n->linea));
            return s;
        }
        default: return nullptr;
    }
}

static void gen_decl(Nodo* n) {
    switch (n->clase) {
        case N_DECL_VAR: {
            Simbolo* s = predeclarados.count(n) ? tabla.buscar(n->sval) : declarar_dato(n);
            if (!s) break;
            if (s->clase == C_ARREGLO || s->clase == C_MATRIZ) {
                if (n->hijos.size() > 1)
                    cg_err(n->linea, "los inicializadores de arreglo no estan soportados");
                break;
            }
            if (s->tipo == TIPO_TDA) {
                /* variable TDA: se construye (defaults, 'nuevo T(...)' o copia)
                 * cada vez que se ejecuta la declaracion */
                TdaLay* t = layout(n->tipo_nombre, n->linea);
                if (!t) break;
                emit("LEA  $r15, " + s->etiqueta + "   ; &" + n->sval);
                emit("PUSH $r15                  ; direccion del TDA");
                gen_tda_construir(t, n->hijos.size() > 1 ? n->hijos[1] : nullptr, n->linea);
                emit("POP  $r11");
                break;
            }
            if (n->hijos.size() > 1) {         /* init */
                gen_expr(n->hijos[1]);
                if (n->tipo==TIPO_DECIMAL && !es_real(n->hijos[1]->tipo))
                    emit("ITOF $r15,$r15,$r15");
                emit("STORE $r15, " + s->etiqueta + "   ; init " + n->sval);
            }
            break;
        }
        case N_DECL_CONST: {
            Simbolo* s = predeclarados.count(n) ? tabla.buscar(n->sval) : declarar_dato(n);
            if (!s) break;
            gen_expr(n->hijos[0]);
            if (n->tipo==TIPO_DECIMAL && !es_real(n->hijos[0]->tipo))
                emit("ITOF $r15,$r15,$r15");
            emit("STORE $r15, " + s->etiqueta + "   ; const " + n->sval);
            break;
        }
        case N_DECL_ARR:
        case N_DECL_MAT:
            if (!predeclarados.count(n)) declarar_dato(n);
            break;
        case N_DECL_TDA:
            /* registrado por semantica; sin almacenamiento propio */
            declarar(n->sval, TIPO_TDA, C_TDA);
            break;
        case N_DECL_FUNC:
        case N_DECL_PROC: {
            /* La funcion se genera completa en la zona 'funciones'.
             *
             *   func_X:        ; prologo
             *     POP  R(n)..R1        saca los argumentos de la pila a R1..Rn
             *     LOAD/PUSH ...        apila el valor actual de cada posicion
             *                          estatica (parametros, locales, LR guardado):
             *                          asi la activacion anterior no se pierde
             *     STORE R1..Rn         los argumentos pasan a ser los parametros
             *     STORE R14, lr_X      guarda la direccion de retorno
             *     ...cuerpo...
             *   fin_X:         ; epilogo (tambien destino de 'retornar')
             *     LOAD R14, lr_X       recupera LR de ESTA activacion
             *     POP/STORE ...        restaura las posiciones (orden inverso)
             *     RET                  el valor de retorno sigue en R15
             */
            Simbolo* fs = tabla.buscar(n->sval);
            if (!fs || (fs->clase != C_FUNCION && fs->clase != C_PROCEDIMIENTO)) {
                Simbolo sim; sim.nombre = n->sval; sim.tipo = n->tipo;
                sim.clase = (n->clase==N_DECL_FUNC)? C_FUNCION : C_PROCEDIMIENTO;
                for (auto p : n->hijos[0]->hijos) {
                    ParamInfo pi; pi.nombre = p->sval; pi.tipo = p->tipo; pi.tipo_nombre = p->tipo_nombre;
                    sim.parametros.push_back(pi);
                }
                tabla.declarar(sim);
            }
            Nodo* params = n->hijos[0];
            int np = (int)params->hijos.size();
            if (np > 8) cg_err(n->linea, "mas de 8 parametros en '" + n->sval + "'");

            Funcion f;
            f.nombre = n->sval; f.lbl_lr = "lr_" + n->sval; f.lbl_fin = "fin_" + n->sval;
            f.tipo_ret = n->tipo;
            Funcion* prev_f = g_func;
            std::string* prev_dest = destino_actual;
            std::string salva_romper = etiqueta_romper;
            etiqueta_romper.clear();

            /* 1) el cuerpo primero, para conocer todas las posiciones locales */
            g_func = &f;
            std::string cuerpo;
            destino_actual = &cuerpo;
            tabla.entrar_ambito();
            std::vector<std::string> et_param(np);
            for (int i = 0; i < np; i++) {
                Nodo* p = params->hijos[i];
                Simbolo* ps = declarar(p->sval, p->tipo, C_PARAMETRO, 0, 0, 0, p->tipo_nombre);
                et_param[i] = ps->etiqueta;
                reservar_var(ps->etiqueta);
            }
            gen_sent(n->hijos[1]);
            tabla.salir_ambito();

            /* 2) prologo + cuerpo + epilogo */
            std::string completo;
            destino_actual = &completo;
            datos.push_back(f.lbl_lr + ":  .word 0");
            std::vector<std::string> salvar = f.estaticos;
            salvar.push_back(f.lbl_lr);
            emit_lbl("func_" + n->sval);
            for (int i = np - 1; i >= 0; i--)
                emit("POP $r" + std::to_string(i + 1) + "                 ; argumento " + params->hijos[i]->sval);
            for (auto& l : salvar) { emit("LOAD $r11, " + l); emit("PUSH $r11"); }
            for (int i = 0; i < np; i++)
                emit("STORE $r" + std::to_string(i + 1) + ", " + et_param[i] + "   ; parametro " + params->hijos[i]->sval);
            emit("STORE $r14, " + f.lbl_lr + "   ; guardar LR");
            completo += cuerpo;
            emit_lbl(f.lbl_fin);
            emit("LOAD $r14, " + f.lbl_lr + "   ; recuperar LR");
            for (int i = (int)salvar.size() - 1; i >= 0; i--) {
                emit("POP $r11");
                emit("STORE $r11, " + salvar[i]);
            }
            emit("RET");

            funciones.push_back(completo);
            destino_actual = prev_dest;
            g_func = prev_f;
            etiqueta_romper = salva_romper;
            break;
        }
        default: break;
    }
}

/* paso de un 'desde': +1 / -1 si se conoce en compilacion, 0 si es dinamico */
static int signo_paso(Nodo* p) {
    if (p->clase == N_LIT_ENT) return (p->ival >= 0) ? 1 : -1;
    if (p->clase == N_UNOP && p->sval == "-" && p->hijos[0]->clase == N_LIT_ENT) return -1;
    if (p->clase == N_UNOP && p->sval == "+" && p->hijos[0]->clase == N_LIT_ENT) return 1;
    return 0;
}

static void gen_sent(Nodo* n) {
    if (!n) return;
    switch (n->clase) {
        case N_BLOQUE:
            /* cada bloque abre un ambito (igual que semantica.cpp) */
            tabla.entrar_ambito();
            for (auto h : n->hijos) gen_sent(h);
            tabla.salir_ambito();
            break;
        case N_LISTA:
            for (auto h : n->hijos) gen_sent(h);
            break;

        case N_DECL_VAR: case N_DECL_CONST: case N_DECL_ARR:
        case N_DECL_MAT: case N_DECL_TDA: case N_DECL_FUNC: case N_DECL_PROC:
            gen_decl(n);
            break;

        case N_ASIGN: gen_asign(n); break;

        case N_SI: {
            std::string lelse=nueva_etq("si_e"), lfin=nueva_etq("si_x");
            gen_expr(n->hijos[0]);
            emit("LDI $r11,#0"); emit("CMP $r15,$r11");
            bool tiene_sino = n->hijos.size() > 2;
            emit("JZ " + (tiene_sino? lelse : lfin));
            gen_sent(n->hijos[1]);
            if (tiene_sino) {
                emit("JMP " + lfin);
                emit_lbl(lelse);
                gen_sent(n->hijos[2]);
            }
            emit_lbl(lfin);
            break;
        }
        case N_MIENTRAS: {
            std::string lini=nueva_etq("wh"), lfin=nueva_etq("wh_x");
            std::string salva = etiqueta_romper; etiqueta_romper = lfin;
            emit_lbl(lini);
            gen_expr(n->hijos[0]);
            emit("LDI $r11,#0"); emit("CMP $r15,$r11"); emit("JZ "+lfin);
            gen_sent(n->hijos[1]);
            emit("JMP "+lini);
            emit_lbl(lfin);
            etiqueta_romper = salva;
            break;
        }
        case N_REPETIR: {
            std::string lini=nueva_etq("rp"), lfin=nueva_etq("rp_x");
            std::string salva = etiqueta_romper; etiqueta_romper = lfin;
            emit_lbl(lini);
            gen_sent(n->hijos[0]);
            gen_expr(n->hijos[1]);            /* condicion */
            emit("LDI $r11,#0"); emit("CMP $r15,$r11"); emit("JNZ "+lini);
            emit_lbl(lfin);
            etiqueta_romper = salva;
            break;
        }
        case N_DESDE: {
            /* desde i = e0 hasta e1 paso e2 { ... }
             * El sentido de la comparacion depende del signo del paso:
             *   paso >= 0 : se sale cuando i > limite   (JG)
             *   paso <  0 : se sale cuando i < limite   (JL)
             * Si el paso no se conoce en compilacion, se decide en ejecucion. */
            Simbolo* s = tabla.buscar(n->sval);
            if (!s) { s = declarar(n->sval, TIPO_ENTERO, C_VARIABLE);
                      reservar_var(s->etiqueta); }
            std::string etiq_i = s->etiqueta;
            gen_expr(n->hijos[0]);
            emit("STORE $r15, " + etiq_i + "   ; desde " + n->sval);
            std::string lini=nueva_etq("ds"), lfin=nueva_etq("ds_x");
            std::string salva = etiqueta_romper; etiqueta_romper = lfin;
            int sg = signo_paso(n->hijos[2]);

            auto comparar_con_limite = [&]() {          /* deja flags de CMP i,limite */
                emit("LOAD $r11, " + etiq_i);
                emit("PUSH $r11");
                gen_expr(n->hijos[1]);                  /* limite -> R15 */
                emit("MOV $r12, $r15");
                emit("POP $r11");
                emit("CMP $r11, $r12");
            };

            emit_lbl(lini);
            if (sg > 0) {
                comparar_con_limite();
                emit("JG " + lfin);                     /* i > limite -> salir */
            } else if (sg < 0) {
                comparar_con_limite();
                emit("JL " + lfin);                     /* i < limite -> salir */
            } else {
                std::string lneg = nueva_etq("ds_neg"), lcuerpo = nueva_etq("ds_cuerpo");
                gen_expr(n->hijos[2]);                  /* paso -> R15 */
                emit("LDI $r11,#0"); emit("CMP $r15,$r11");
                emit("JL " + lneg);                     /* paso < 0 */
                comparar_con_limite();
                emit("JG " + lfin);
                emit("JMP " + lcuerpo);
                emit_lbl(lneg);
                comparar_con_limite();
                emit("JL " + lfin);
                emit_lbl(lcuerpo);
            }
            gen_sent(n->hijos[3]);           /* cuerpo */
            /* incremento: i = i + paso */
            emit("LOAD $r11, " + etiq_i);
            emit("PUSH $r11");
            gen_expr(n->hijos[2]);           /* paso -> R15 */
            emit("MOV $r12, $r15");
            emit("POP $r11");
            emit("ADD $r15, $r11, $r12");
            emit("STORE $r15, " + etiq_i);
            emit("JMP " + lini);
            emit_lbl(lfin);
            etiqueta_romper = salva;
            break;
        }
        case N_SEGUN: {
            /* segun(e){ caso v: ... ; predeterminado: ... }
             * Cada 'segun' tiene su propia posicion temporal: antes era una
             * unica etiqueta 'seg_tmp' y dos 'segun' en ambitos distintos
             * producian una etiqueta duplicada en el ensamblador. */
            std::string lfin=nueva_etq("sg_x");
            std::string tmp = "seg_tmp_" + std::to_string(etq++);
            datos.push_back(tmp + ":  .word 0");
            std::string salva = etiqueta_romper; etiqueta_romper = lfin;
            gen_expr(n->hijos[0]);           /* valor -> R15 */
            emit("STORE $r15, " + tmp);
            Nodo* pred = nullptr;
            for (size_t i=1;i<n->hijos.size();i++) {
                Nodo* c = n->hijos[i];
                if (c->sval=="pred") { pred = c; continue; }
                std::string lno=nueva_etq("ca_n");
                /* el valor del caso se evalua primero (puede usar R11/R12) y
                 * recien despues se carga el valor del segun para comparar */
                gen_expr(c->hijos[0]);       /* valor del caso -> R15 */
                emit("MOV $r12, $r15");
                emit("LOAD $r11, " + tmp);
                emit("CMP $r11, $r12");
                emit("JNZ " + lno);
                for (size_t k=1;k<c->hijos.size();k++) gen_sent(c->hijos[k]);
                emit("JMP " + lfin);
                emit_lbl(lno);
            }
            if (pred) for (auto h : pred->hijos) gen_sent(h);
            emit_lbl(lfin);
            etiqueta_romper = salva;
            break;
        }
        case N_RETORNAR:
            if (!g_func) {
                /* 'retornar' en el programa principal: termina la ejecucion */
                emit("HLT                     ; retornar en el programa principal");
                break;
            }
            if (!n->hijos.empty()) {
                gen_expr(n->hijos[0]);                      /* valor en R15 */
                if (g_func->tipo_ret == TIPO_DECIMAL && !es_real(n->hijos[0]->tipo))
                    emit("ITOF $r15,$r15,$r15   ; retorno entero -> decimal");
            }
            /* nunca 'RET' directo: el epilogo restaura LR y las posiciones */
            emit("JMP " + g_func->lbl_fin);
            break;
        case N_MOSTRAR:
            for (auto h : n->hijos) {
                gen_expr(h);
                if (es_real(h->tipo)) emit("OUT $r15, #1          ; mostrar decimal");
                else                  emit("OUT $r15, #0          ; mostrar entero");
            }
            break;
        case N_LEER:
            for (auto h : n->hijos) {
                emit("IN $r15, #0              ; leer (el emulador lee un entero)");
                if (h->clase==N_ID) {
                    Simbolo* s = tabla.buscar(h->sval);
                    if (!s) { cg_err(n->linea, "destino de 'leer' no declarado: " + h->sval); continue; }
                    if (s->tipo == TIPO_DECIMAL) emit("ITOF $r15,$r15,$r15   ; entero leido -> decimal");
                    emit("STORE $r15, " + s->etiqueta);
                } else {
                    emit("PUSH $r15");
                    LV l = gen_addr(h);
                    emit("MOV $r11, $r15"); emit("POP $r15");
                    if (l.tipo == TIPO_DECIMAL) emit("ITOF $r15,$r15,$r15   ; entero leido -> decimal");
                    emit("STORER $r15, $r11");
                }
            }
            break;
        case N_LEER_MEM: {
            Simbolo* s = tabla.buscar(n->sval);
            gen_expr(n->hijos[0]);           /* direccion -> R15 */
            emit("MOV   $r11, $r15");
            emit("LOADA $r15, $r11           ; leer desde memoria");
            if (s) emit("STORE $r15, " + s->etiqueta);
            break;
        }
        case N_ESCRIBIR_MEM:
            gen_expr(n->hijos[0]);           /* valor -> R15 */
            emit("PUSH $r15");
            gen_expr(n->hijos[1]);           /* direccion -> R15 */
            emit("MOV  $r11, $r15");
            emit("POP  $r15");
            emit("STORER $r15, $r11          ; escribir hacia memoria");
            break;
        case N_ROMPER:
            if (!etiqueta_romper.empty()) emit("JMP " + etiqueta_romper);
            break;
        case N_EXPR_SENT:
            gen_expr(n->hijos[0]);
            break;
        default:
            gen_decl(n);
            break;
    }
}

/* registra la firma de una funcion antes de generar cuerpos, para que las
 * llamadas (tambien las recursivas o hacia adelante) conozcan los parametros */
static void predeclarar_func(Nodo* n) {
    Simbolo sim; sim.nombre = n->sval; sim.tipo = n->tipo; sim.tipo_nombre = n->tipo_nombre;
    sim.clase = (n->clase==N_DECL_FUNC)? C_FUNCION : C_PROCEDIMIENTO;
    sim.etiqueta = "func_" + n->sval;
    for (auto p : n->hijos[0]->hijos) {
        ParamInfo pi; pi.nombre = p->sval; pi.tipo = p->tipo; pi.tipo_nombre = p->tipo_nombre;
        sim.parametros.push_back(pi);
    }
    tabla.declarar(sim);
}

/* devuelve el numero de errores del generador (0 = salida valida) */
int generar_codigo(Nodo* raiz, FILE* out, const char* fuente) {
    tabla.reiniciar();
    codigo.clear(); datos.clear(); funciones.clear();
    etiqueta_romper.clear(); g_func = nullptr; g_errores_cg = 0;
    destino_actual = &codigo;
    layouts.clear();
    recolectar_tda(raiz);

    /* saltar sobre el codigo de funciones al inicio */
    std::string lmain = "main_inicio";
    emit("JMP " + lmain);

    /* el cuerpo principal del programa */
    Nodo* prog = raiz->hijos[0];
    /* firmas de todas las funciones (globales) antes de generar ningun cuerpo */
    for (auto h : prog->hijos)
        if (h->clase==N_DECL_FUNC || h->clase==N_DECL_PROC) predeclarar_func(h);
    /* datos globales (variables, constantes, arreglos, matrices): se declaran y
     * reservan ahora para que las funciones, que se generan primero, los vean.
     * Su inicializacion se emite luego, en su sitio, dentro del programa principal. */
    predeclarados.clear();
    for (auto h : prog->hijos)
        if (h->clase==N_DECL_VAR || h->clase==N_DECL_CONST ||
            h->clase==N_DECL_ARR || h->clase==N_DECL_MAT) {
            predeclarados.insert(h);
            declarar_dato(h);
        }
    /* primero generamos las funciones (van a la zona 'funciones'),
       recorriendo las declaraciones func/proc de primer nivel */
    for (auto h : prog->hijos)
        if (h->clase==N_DECL_FUNC || h->clase==N_DECL_PROC) gen_decl(h);

    emit_lbl(lmain);
    for (auto h : prog->hijos)
        if (!(h->clase==N_DECL_FUNC || h->clase==N_DECL_PROC)) gen_sent(h);
    emit("HLT                     ; fin del programa");

    if (g_errores_cg > 0) return g_errores_cg;

    /* --- escribir .asm --- */
    std::fprintf(out, "; ==== Codigo generado por el compilador SpryC (Fase 2) ====\n");
    std::fprintf(out, "; Fuente: %s\n\n", fuente);
    std::fprintf(out, "%s", codigo.c_str());
    if (!funciones.empty()) {
        std::fprintf(out, "\n; ---- funciones y procedimientos ----\n");
        for (auto& f : funciones) std::fprintf(out, "%s", f.c_str());
    }
    std::fprintf(out, "\n; ---- zona de datos ----\n");
    for (auto& d : datos) std::fprintf(out, "%s\n", d.c_str());
    return 0;
}
