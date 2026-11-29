/* ============================================================
 * FASE 2 - GENERACION DE CODIGO del compilador SpryC
 * Lenguaje: C++. Recorre el AST (ya verificado por semantica.cpp)
 * y emite ensamblador Spry 1.0, que luego pasa por el
 * preprocesador, ensamblador, enlazador y emulador.
 *
 * Convencion (igual que la fase 1, ya validada):
 *  - El resultado de toda expresion queda en R15 (ACC).
 *  - Temporales: R11 y R12 (NO se usa R13=SP ni R14=LR).
 *  - Variables/arreglos/matrices viven en RAM como palabras de
 *    64 bits, accedidas por ETIQUETA (LOAD/STORE/LEA) para que el
 *    enlazador las relocalice.
 *  - Decimales: aritmetica IEEE-754 con instrucciones FPU; los
 *    enteros se promueven con ITOF cuando el otro operando es real.
 *
 * Estas son las ACCIONES SEMANTICAS que materializan el programa.
 * ============================================================ */
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include "ast.h"
#include "simbolos.h"

static std::string codigo;              /* cuerpo del programa */
static std::vector<std::string> datos;  /* zona .word / .space */
static std::vector<std::string> funciones; /* codigo de funciones/procs */
static TablaSimbolos tabla;
static int etq = 0;
static std::string etiqueta_romper;     /* destino del 'romper' actual */
static bool en_funcion = false;
static std::string* destino_actual = &codigo;

static std::string nueva_etq(const char* p) { return std::string("L_")+p+"_"+std::to_string(etq++); }
static void emit(const std::string& s)       { *destino_actual += "        " + s + "\n"; }
static void emit_raw(const std::string& s)    { *destino_actual += s + "\n"; }
static void emit_lbl(const std::string& l)    { *destino_actual += l + ":\n"; }

static bool es_real(TipoDato t) { return t == TIPO_DECIMAL; }

/* reserva una variable escalar en la zona de datos */
static void reservar_var(const std::string& etiqueta) {
    datos.push_back(etiqueta + ":  .word 0");
}
static void reservar_espacio(const std::string& etiqueta, int palabras) {
    if (palabras < 1) palabras = 1;
    datos.push_back(etiqueta + ":  .space " + std::to_string(palabras));
}

/* --- declaracion de simbolos con etiquetas de datos --- */
static Simbolo* declarar(const std::string& nombre, TipoDato tipo, Clase clase,
                         int longitud=0, int filas=0, int cols=0) {
    Simbolo s; s.nombre=nombre; s.tipo=tipo; s.clase=clase;
    s.longitud=longitud; s.filas=filas; s.columnas=cols;
    s.etiqueta = "var_" + nombre + "_" + std::to_string(etq++);
    tabla.declarar(s);
    return tabla.buscar(nombre);
}

/* forward */
static void gen_expr(Nodo* n);      /* deja resultado en R15 */
static void gen_sent(Nodo* n);
static void gen_lvalue_dir(Nodo* n, TipoDato& tipo_elem); /* deja DIRECCION en R15 */

/* ------------------------------------------------------------
 * Expresiones
 * ------------------------------------------------------------ */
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
     * CMP (enteros) y FCMP (reales) fijan Z y N (en FCMP, V=0). Con V=0:
     *   JZ -> igual ; JNZ -> distinto ; JL -> N!=V => N=1 (menor) ;
     *   JG -> Z=0 y N=V => Z=0 y N=0 (mayor).
     * Esto vale igual para enteros y reales. */
    if (op=="=="||op=="!="||op=="<"||op=="<="||op==">"||op==">=") {
        if (real) emit("FCMP $r11, $r12"); else emit("CMP $r11, $r12");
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
    if (op=="+") emit(real? "FADD $r15,$r11,$r12" : "ADD $r15,$r11,$r12");
    else if (op=="-") emit(real? "FSUB $r15,$r11,$r12" : "SUB $r15,$r11,$r12");
    else if (op=="*") emit(real? "FMUL $r15,$r11,$r12" : "MUL $r15,$r11,$r12");
    else if (op=="/") emit(real? "FDIV $r15,$r11,$r12" : "DIV $r15,$r11,$r12");
    else if (op=="%") emit("MOD $r15,$r11,$r12");
    else if (op=="<<") emit("SHL $r15,$r11,$r12");
    else if (op==">>") emit("SHR $r15,$r11,$r12");
}

static void gen_expr(Nodo* n) {
    if (!n) return;
    switch (n->clase) {
        case N_LIT_ENT:
            emit("LDI $r15, #" + std::to_string(n->ival));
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
        case N_INDICE: {
            TipoDato te;
            gen_lvalue_dir(n, te);           /* direccion -> R15 */
            emit("MOV   $r11, $r15");
            emit("LOADA $r15, $r11           ; cargar elemento");
            break;
        }
        case N_INDICE2: {
            TipoDato te;
            gen_lvalue_dir(n, te);
            emit("MOV   $r11, $r15");
            emit("LOADA $r15, $r11           ; cargar elemento matriz");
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
            std::string lelse=nueva_etq("ter_e"), lfin=nueva_etq("ter_x");
            gen_expr(n->hijos[0]);
            emit("LDI $r11,#0"); emit("CMP $r15,$r11"); emit("JZ "+lelse);
            gen_expr(n->hijos[1]); emit("JMP "+lfin);
            emit_lbl(lelse); gen_expr(n->hijos[2]);
            emit_lbl(lfin);
            break;
        }
        case N_POSTINC: case N_POSTDEC: {
            Nodo* v = n->hijos[0];
            Simbolo* s = (v->clase==N_ID)? tabla.buscar(v->sval) : nullptr;
            if (s) {
                emit("LOAD $r15, " + s->etiqueta);
                emit(n->clase==N_POSTINC? "INC $r15":"DEC $r15");
                emit("STORE $r15, " + s->etiqueta);
            }
            break;
        }
        case N_LLAMADA: {
            /* Convenio de llamada:
             *  - el llamador apila los argumentos de izquierda a derecha,
             *  - CALL guarda la direccion de retorno en R14 (LR),
             *  - la funcion (en su prologo) saca los argumentos de la pila,
             *  - el resultado se devuelve en R15 (ACC).
             * La funcion limpia sus propios argumentos; el llamador no. */
            for (auto a : n->hijos) { gen_expr(a); emit("PUSH $r15"); }
            emit("CALL func_" + n->sval + "   ; llamar " + n->sval);
            /* el valor de retorno queda en R15 */
            break;
        }
        case N_DIR_MEM: {
            /* {expr}: la direccion inmediata actua como valor */
            gen_expr(n->hijos[0]);
            break;
        }
        default:
            emit("LDI $r15, #0");
            break;
    }
}

/* deja en R15 la DIRECCION de un lvalue (indice de arreglo/matriz). */
static void gen_lvalue_dir(Nodo* n, TipoDato& tipo_elem) {
    /* acceso a matriz escrito como m[i][j] en expresion:
     *   N_INDICE( N_INDICE(N_ID m, i), j )  -> tratar como matriz 2D */
    if (n->clase == N_INDICE && n->sval.empty() &&
        !n->hijos.empty() && n->hijos[0]->clase == N_INDICE &&
        n->hijos[0]->sval.empty() && n->hijos[0]->hijos.size() == 2 &&
        n->hijos[0]->hijos[0]->clase == N_ID) {
        Nodo* base = n->hijos[0];
        std::string nombre = base->hijos[0]->sval;
        Simbolo* s = tabla.buscar(nombre);
        if (s && s->clase == C_MATRIZ) {
            tipo_elem = s->tipo;
            int cols = s->columnas;
            gen_expr(base->hijos[1]);            /* fila -> R15 */
            emit("MULI $r15, $r15, #" + std::to_string(cols) + "   ; fila*cols");
            emit("PUSH $r15");
            gen_expr(n->hijos[1]);               /* col -> R15 */
            emit("POP  $r11");
            emit("ADD  $r15, $r11, $r15      ; fila*cols+col");
            emit("MULI $r15, $r15, #8        ; *8 bytes");
            emit("LEA  $r11, " + s->etiqueta);
            emit("ADD  $r15, $r11, $r15      ; dir elemento matriz " + nombre);
            return;
        }
    }
    if (n->clase == N_INDICE) {
        /* nombre e indice: la forma de 'destino' trae sval + hijos[0]=indice;
         * la forma de expresion (e_post) trae hijos[0]=base(N_ID), hijos[1]=indice. */
        std::string nombre; Nodo* idx;
        if (!n->sval.empty()) { nombre = n->sval; idx = n->hijos[0]; }
        else { nombre = n->hijos[0]->sval; idx = n->hijos[1]; }
        Simbolo* s = tabla.buscar(nombre);
        tipo_elem = s? s->tipo : TIPO_ENTERO;
        gen_expr(idx);                         /* indice -> R15 */
        emit("MULI $r15, $r15, #8        ; indice*8");
        emit("LEA  $r11, " + (s? s->etiqueta : nombre) + "   ; base " + nombre);
        emit("ADD  $r15, $r11, $r15      ; direccion del elemento");
    } else if (n->clase == N_INDICE2) {
        Simbolo* s = tabla.buscar(n->sval);
        tipo_elem = s? s->tipo : TIPO_ENTERO;
        int cols = s? s->columnas : 1;
        /* offset = (fila*cols + col) * 8 */
        gen_expr(n->hijos[0]);                 /* fila -> R15 */
        emit("MULI $r15, $r15, #" + std::to_string(cols) + "   ; fila*cols");
        emit("PUSH $r15");
        gen_expr(n->hijos[1]);                 /* col -> R15 */
        emit("POP  $r11");
        emit("ADD  $r15, $r11, $r15      ; fila*cols+col");
        emit("MULI $r15, $r15, #8        ; *8 bytes");
        emit("LEA  $r11, " + (s? s->etiqueta : n->sval));
        emit("ADD  $r15, $r11, $r15      ; direccion elemento matriz");
    } else {
        tipo_elem = TIPO_ENTERO;
        emit("LDI $r15, #0");
    }
}

/* ------------------------------------------------------------
 * Sentencias
 * ------------------------------------------------------------ */
static void gen_asign(Nodo* n) {
    Nodo* dest = n->hijos[0];
    Nodo* val  = n->hijos[1];
    const std::string& op = n->sval;

    /* destino escalar */
    if (dest->clase == N_ID) {
        Simbolo* s = tabla.buscar(dest->sval);
        if (!s) { emit("; destino no declarado"); return; }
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
            char o = op[0];
            if (o=='+') emit(real?"FADD $r15,$r11,$r12":"ADD $r15,$r11,$r12");
            else if (o=='-') emit(real?"FSUB $r15,$r11,$r12":"SUB $r15,$r11,$r12");
            else if (o=='*') emit(real?"FMUL $r15,$r11,$r12":"MUL $r15,$r11,$r12");
            else if (o=='/') emit(real?"FDIV $r15,$r11,$r12":"DIV $r15,$r11,$r12");
            else if (o=='%') emit("MOD $r15,$r11,$r12");
            emit("STORE $r15, " + s->etiqueta);
        }
        return;
    }
    /* destino indexado (arreglo/matriz) */
    if (dest->clase == N_INDICE || dest->clase == N_INDICE2) {
        TipoDato te;
        gen_lvalue_dir(dest, te);            /* direccion -> R15 */
        emit("PUSH $r15                  ; direccion destino");
        gen_expr(val);
        if (te==TIPO_DECIMAL && !es_real(val->tipo)) emit("ITOF $r15,$r15,$r15");
        emit("POP  $r11                  ; direccion");
        emit("STORER $r15, $r11          ; destino[idx] = valor");
        return;
    }
    emit("; asignacion a destino no soportado");
}

static void gen_decl(Nodo* n) {
    switch (n->clase) {
        case N_DECL_VAR: {
            Simbolo* s = declarar(n->sval, n->tipo, C_VARIABLE);
            reservar_var(s->etiqueta);
            if (n->hijos.size() > 1) {         /* init */
                gen_expr(n->hijos[1]);
                if (n->tipo==TIPO_DECIMAL && !es_real(n->hijos[1]->tipo))
                    emit("ITOF $r15,$r15,$r15");
                emit("STORE $r15, " + s->etiqueta + "   ; init " + n->sval);
            }
            break;
        }
        case N_DECL_CONST: {
            Simbolo* s = declarar(n->sval, n->tipo, C_CONSTANTE);
            reservar_var(s->etiqueta);
            gen_expr(n->hijos[0]);
            if (n->tipo==TIPO_DECIMAL && !es_real(n->hijos[0]->tipo))
                emit("ITOF $r15,$r15,$r15");
            emit("STORE $r15, " + s->etiqueta + "   ; const " + n->sval);
            break;
        }
        case N_DECL_ARR: {
            int len = (n->hijos[0]->clase==N_LIT_ENT)? (int)n->hijos[0]->ival : 1;
            Simbolo* s = declarar(n->sval, n->tipo, C_ARREGLO, len);
            reservar_espacio(s->etiqueta, len);
            break;
        }
        case N_DECL_MAT: {
            int f = (n->hijos[0]->clase==N_LIT_ENT)? (int)n->hijos[0]->ival:1;
            int c = (n->hijos[1]->clase==N_LIT_ENT)? (int)n->hijos[1]->ival:1;
            Simbolo* s = declarar(n->sval, n->tipo, C_MATRIZ, f*c, f, c);
            reservar_espacio(s->etiqueta, f*c);
            break;
        }
        case N_DECL_TDA:
            /* registrado por semantica; sin almacenamiento propio */
            declarar(n->sval, TIPO_TDA, C_TDA);
            break;
        case N_DECL_FUNC:
        case N_DECL_PROC: {
            /* genera el cuerpo en la zona de funciones */
            declarar(n->sval, n->tipo,
                     n->clase==N_DECL_FUNC? C_FUNCION : C_PROCEDIMIENTO);
            std::string* prev = destino_actual;
            std::string cuerpo;
            destino_actual = &cuerpo;
            tabla.entrar_ambito();
            emit_lbl("func_" + n->sval);
            /* parametros: estan en la pila; los copiamos a variables locales.
               Para simplicidad usamos paso por valor en registros no: los
               argumentos se apilan antes del CALL; aqui los leemos relativos
               a SP. Modelo simple: parametros se tratan como variables en RAM
               inicializadas desde la pila. */
            Nodo* params = n->hijos[0];
            int np = (int)params->hijos.size();
            /* preservar LR (R14) por si el cuerpo hace llamadas; lo guardamos
               en una variable de datos propia de esta funcion. */
            std::string lr_save = "lr_" + n->sval;
            datos.push_back(lr_save + ":  .word 0");
            /* declarar primero las variables de los parametros (en orden) */
            std::vector<Simbolo*> ps(np);
            for (int i = 0; i < np; i++) {
                Nodo* p = params->hijos[i];
                ps[i] = declarar(p->sval, p->tipo, C_PARAMETRO);
                reservar_var(ps[i]->etiqueta);
            }
            /* los args se apilaron izq->der; la cima es el ultimo.
               Se extraen en orden inverso. */
            for (int i = np - 1; i >= 0; i--) {
                emit("POP $r15                 ; param " + params->hijos[i]->sval);
                emit("STORE $r15, " + ps[i]->etiqueta);
            }
            emit("STORE $r14, " + lr_save + "   ; preservar LR");
            gen_sent(n->hijos[1]);             /* cuerpo */
            emit("LOAD $r14, " + lr_save + "   ; restaurar LR");
            emit("RET");
            tabla.salir_ambito();
            funciones.push_back(cuerpo);
            destino_actual = prev;
            break;
        }
        default: break;
    }
}

static void gen_sent(Nodo* n) {
    if (!n) return;
    switch (n->clase) {
        case N_BLOQUE:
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
            /* desde i = e0 hasta e1 paso e2 { ... } */
            Simbolo* s = tabla.buscar(n->sval);
            if (!s) { s = declarar(n->sval, TIPO_ENTERO, C_VARIABLE);
                      reservar_var(s->etiqueta); }
            gen_expr(n->hijos[0]);
            emit("STORE $r15, " + s->etiqueta + "   ; desde " + n->sval);
            std::string lini=nueva_etq("ds"), lfin=nueva_etq("ds_x");
            std::string salva = etiqueta_romper; etiqueta_romper = lfin;
            emit_lbl(lini);
            /* condicion: i <= hasta */
            emit("LOAD $r11, " + s->etiqueta);
            emit("PUSH $r11");
            gen_expr(n->hijos[1]);           /* limite -> R15 */
            emit("MOV $r12, $r15");
            emit("POP $r11");
            emit("CMP $r11, $r12");
            emit("JG " + lfin);              /* i > limite -> salir */
            gen_sent(n->hijos[3]);           /* cuerpo */
            /* incremento: i = i + paso */
            emit("LOAD $r11, " + s->etiqueta);
            emit("PUSH $r11");
            gen_expr(n->hijos[2]);           /* paso -> R15 */
            emit("MOV $r12, $r15");
            emit("POP $r11");
            emit("ADD $r15, $r11, $r12");
            emit("STORE $r15, " + s->etiqueta);
            emit("JMP " + lini);
            emit_lbl(lfin);
            etiqueta_romper = salva;
            break;
        }
        case N_SEGUN: {
            /* segun(e){ caso v: ... ; predeterminado: ... } */
            std::string lfin=nueva_etq("sg_x");
            std::string salva = etiqueta_romper; etiqueta_romper = lfin;
            gen_expr(n->hijos[0]);           /* valor -> R15 */
            emit("STORE $r15, seg_tmp");
            Nodo* pred = nullptr;
            for (size_t i=1;i<n->hijos.size();i++) {
                Nodo* c = n->hijos[i];
                if (c->sval=="pred") { pred = c; continue; }
                std::string lno=nueva_etq("ca_n");
                emit("LOAD $r11, seg_tmp");
                gen_expr(c->hijos[0]);       /* valor del caso -> R15 */
                emit("CMP $r11, $r15");
                emit("JNZ " + lno);
                for (size_t k=1;k<c->hijos.size();k++) gen_sent(c->hijos[k]);
                emit("JMP " + lfin);
                emit_lbl(lno);
            }
            if (pred) for (auto h : pred->hijos) gen_sent(h);
            emit_lbl(lfin);
            etiqueta_romper = salva;
            if (!tabla.buscar("seg_tmp")) {
                Simbolo st; st.nombre="seg_tmp"; st.etiqueta="seg_tmp";
                st.clase=C_VARIABLE; st.tipo=TIPO_ENTERO; tabla.declarar(st);
                datos.push_back("seg_tmp:  .word 0");
            }
            break;
        }
        case N_RETORNAR:
            if (!n->hijos.empty()) gen_expr(n->hijos[0]);   /* valor en R15 */
            emit("RET");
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
                emit("IN $r15, #0              ; leer");
                if (h->clase==N_ID) {
                    Simbolo* s = tabla.buscar(h->sval);
                    if (s) emit("STORE $r15, " + s->etiqueta);
                } else if (h->clase==N_INDICE || h->clase==N_INDICE2) {
                    emit("PUSH $r15");
                    TipoDato te; gen_lvalue_dir(h, te);
                    emit("MOV $r11, $r15"); emit("POP $r15");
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

void generar_codigo(Nodo* raiz, FILE* out, const char* fuente) {
    tabla.reiniciar();
    codigo.clear(); datos.clear(); funciones.clear();

    /* saltar sobre el codigo de funciones al inicio */
    std::string lmain = "main_inicio";
    emit("JMP " + lmain);

    /* el cuerpo principal del programa */
    Nodo* prog = raiz->hijos[0];
    /* primero generamos las funciones (van a la zona 'funciones'),
       recorriendo las declaraciones func/proc de primer nivel */
    for (auto h : prog->hijos)
        if (h->clase==N_DECL_FUNC || h->clase==N_DECL_PROC) gen_decl(h);

    emit_lbl(lmain);
    for (auto h : prog->hijos)
        if (!(h->clase==N_DECL_FUNC || h->clase==N_DECL_PROC)) gen_sent(h);
    emit("HLT                     ; fin del programa");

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
}
