// ============================================================
// COMPILADOR SpryC -> Ensamblador Spry 1.0
// Lenguaje: C++ (usa el lexer FLEX comp_lexer.l).
//
// Fases internas del compilador:
//   1. Analisis lexico   -> provisto por comp_lexer.l (FLEX)
//   2. Analisis sintactico (parser de descenso recursivo)
//   3. Analisis semantico (tabla de simbolos, tipos ent/real)
//   4. Generacion de codigo (emite .asm Spry 1.0)
//
// Subconjunto imperativo soportado:
//   - programa Nombre; ... fin   (cabecera opcional)
//   - var: declaraciones de ent/real escalares y arreglos 1D
//   - asignacion, aritmetica entera y de punto flotante
//   - si / sino, mientras, para
//   - escribir(expr)  -> OUT ;  leer(var) -> IN
//
// Estrategia de generacion: cada expresion deja su resultado en
// R15 (ACC). Para operaciones binarias se apila el operando
// izquierdo en la pila (PUSH/POP). Los tipos se promueven a real
// si algun operando es real; los enteros se convierten con ITOF.
// Las variables viven en RAM como palabras de 64 bits, accedidas
// por etiqueta (LOAD/STORE) para que el enlazador las relocalice.
// ============================================================
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include "comp_tokens.h"

extern FILE* clin;

// --- Tipos del lenguaje ---
enum Tipo { T_TIPO_ENT, T_TIPO_REAL, T_TIPO_BOOL };

struct Simbolo {
    std::string nombre;
    Tipo        tipo;
    bool        es_arreglo;
    int         longitud;     // elementos si es arreglo
    std::string etiqueta;     // etiqueta de datos en el .asm
};

static std::map<std::string, Simbolo> tabla;
static std::vector<std::string> datos_decl;   // lineas .word/.space a emitir
static std::string codigo;                    // cuerpo del programa (texto .asm)
static int  etiqueta_id = 0;
static int  tok;                              // token actual (lookahead)
static FILE* out;

static std::string nueva_etiqueta(const char* pfx) {
    return std::string("L_") + pfx + "_" + std::to_string(etiqueta_id++);
}

// --- Manejo del flujo de tokens ---
static void avanzar() { tok = cllex(); }

[[noreturn]] static void error(const std::string& msg) {
    std::fprintf(stderr, "[COMP] error sintactico: %s (cerca de '%s', linea %d)\n",
                 msg.c_str(), comp_lexval, comp_linea);
    std::exit(1);
}

static void esperar(int t, const char* desc) {
    if (tok != t) error(std::string("se esperaba ") + desc);
    avanzar();
}

static void emit(const std::string& s) { codigo += "        " + s + "\n"; }
static void emit_label(const std::string& l) { codigo += l + ":\n"; }

// ------------------------------------------------------------
// Analisis semantico: tabla de simbolos
// ------------------------------------------------------------
static Simbolo& declarar(const std::string& nombre, Tipo tipo,
                         bool arr, int len) {
    if (tabla.count(nombre)) error("variable redeclarada: " + nombre);
    Simbolo s;
    s.nombre = nombre; s.tipo = tipo; s.es_arreglo = arr; s.longitud = len;
    s.etiqueta = "var_" + nombre;
    tabla[nombre] = s;
    // reservar espacio de datos
    if (arr) datos_decl.push_back(s.etiqueta + ":  .space " + std::to_string(len));
    else     datos_decl.push_back(s.etiqueta + ":  .word 0");
    return tabla[nombre];
}

static Simbolo& usar(const std::string& nombre) {
    auto it = tabla.find(nombre);
    if (it == tabla.end()) error("variable no declarada: " + nombre);
    return it->second;
}

// ------------------------------------------------------------
// Expresiones (devuelven el TIPO del resultado; valor en R15=ACC)
// Precedencia:  || , && , comparacion , +- , */% , unario , primario
// ------------------------------------------------------------
static Tipo expr();

// primario: literal | id | id[idx] | ( expr ) | leer()
static Tipo primario() {
    if (tok == T_LIT_ENT) {
        emit("LDI $r15, #" + std::to_string(comp_ival));
        avanzar();
        return T_TIPO_ENT;
    }
    if (tok == T_LIT_BOOL) {
        emit("LDI $r15, #" + std::to_string(comp_ival));
        avanzar();
        return T_TIPO_BOOL;
    }
    if (tok == T_LIT_REAL) {
        long milesimos = (long)(comp_fval * 1000.0 + (comp_fval>=0?0.5:-0.5));
        emit("FLDI $r15, #" + std::to_string(milesimos) +
             "   ; real " + std::to_string(comp_fval));
        avanzar();
        return T_TIPO_REAL;
    }
    if (tok == T_PARIZQ) {
        avanzar();
        Tipo t = expr();
        esperar(T_PARDER, "')'");
        return t;
    }
    if (tok == T_LEER) {
        avanzar();
        esperar(T_PARIZQ, "'('");
        esperar(T_PARDER, "')'");
        emit("IN $r15, #0            ; leer entrada");
        return T_TIPO_ENT;
    }
    if (tok == T_ID) {
        std::string nombre = comp_lexval;
        Simbolo& s = usar(nombre);
        avanzar();
        if (tok == T_CORIZQ) {               // acceso a arreglo: id[expr]
            if (!s.es_arreglo) error(nombre + " no es arreglo");
            avanzar();
            Tipo ti = expr();                 // indice en R15
            if (ti != T_TIPO_ENT) error("indice de arreglo debe ser entero");
            esperar(T_CORDER, "']'");
            // direccion del elemento = base(etiqueta) + indice*8
            emit("MULI $r11, $r15, #8        ; indice * 8 (tam. palabra)");
            emit("LEA  $r12, " + s.etiqueta + "   ; direccion base del arreglo");
            emit("ADD  $r12, $r12, $r11      ; direccion del elemento");
            emit("LOADA $r15, $r12           ; R15 = arreglo[indice]");
            return s.tipo;
        }
        if (s.es_arreglo) error("uso de arreglo '" + nombre + "' sin indice");
        emit("LOAD $r15, " + s.etiqueta + "   ; cargar " + nombre);
        return s.tipo;
    }
    error("expresion invalida");
}

// unario: (- | !) unario | primario
static Tipo unario() {
    if (tok == T_MENOS) {
        avanzar();
        Tipo t = unario();
        if (t == T_TIPO_REAL) {
            emit("FLDI $r11, #0");
            emit("FSUB $r15, $r11, $r15    ; negacion real");
        } else {
            emit("LDI $r11, #0");
            emit("SUB $r15, $r11, $r15     ; negacion");
        }
        return t;
    }
    if (tok == T_NOT) {
        avanzar();
        Tipo t = unario(); (void)t;
        emit("LDI $r11, #0");
        emit("CMP $r15, $r11");
        std::string lf = nueva_etiqueta("not_f"), lx = nueva_etiqueta("not_x");
        emit("JZ " + lf);
        emit("LDI $r15, #0");
        emit("JMP " + lx);
        emit_label(lf);
        emit("LDI $r15, #1");
        emit_label(lx);
        return T_TIPO_BOOL;
    }
    return primario();
}

// Operacion binaria generica con manejo de tipos.
// op izquierdo ya esta en R15: lo apilamos, evaluamos derecho (R15),
// recuperamos izquierdo en R14 y operamos.
static Tipo bin_op(Tipo ti, int op, Tipo (*siguiente)()) {
    emit("PUSH $r15                ; apila operando izquierdo");
    Tipo td = siguiente();
    emit("MOV $r12, $r15           ; derecho -> r13");
    emit("POP $r11                 ; recupera izquierdo -> r14");

    bool real = (ti == T_TIPO_REAL || td == T_TIPO_REAL);
    if (real) {
        if (ti == T_TIPO_ENT) emit("ITOF $r11, $r11, $r11");
        if (td == T_TIPO_ENT) emit("ITOF $r12, $r12, $r12");
    }

    switch (op) {
        case T_MAS:   emit(real? "FADD $r15, $r11, $r12" : "ADD $r15, $r11, $r12"); break;
        case T_MENOS: emit(real? "FSUB $r15, $r11, $r12" : "SUB $r15, $r11, $r12"); break;
        case T_POR:   emit(real? "FMUL $r15, $r11, $r12" : "MUL $r15, $r11, $r12"); break;
        case T_DIV:   emit(real? "FDIV $r15, $r11, $r12" : "DIV $r15, $r11, $r12"); break;
        case T_MOD:   emit("MOD $r15, $r11, $r12"); break;
        default: error("operador binario no soportado");
    }
    return real ? T_TIPO_REAL : (op==T_MOD ? T_TIPO_ENT : ti==td?ti:T_TIPO_ENT);
}

// termino: unario ( (*|/|%) unario )*
static Tipo termino() {
    Tipo t = unario();
    while (tok == T_POR || tok == T_DIV || tok == T_MOD) {
        int op = tok; avanzar();
        t = bin_op(t, op, unario);
    }
    return t;
}

// suma: termino ( (+|-) termino )*
static Tipo suma() {
    Tipo t = termino();
    while (tok == T_MAS || tok == T_MENOS) {
        int op = tok; avanzar();
        t = bin_op(t, op, termino);
    }
    return t;
}

// comparacion: suma ( (== != < <= > >=) suma )?   -> resultado booleano (0/1)
static Tipo comparacion() {
    Tipo t = suma();
    if (tok==T_EQ||tok==T_NE||tok==T_LT||tok==T_LE||tok==T_GT||tok==T_GE) {
        int op = tok; avanzar();
        emit("PUSH $r15");
        Tipo td = suma();
        emit("MOV $r12, $r15");
        emit("POP $r11");
        bool real = (t==T_TIPO_REAL || td==T_TIPO_REAL);
        if (real) {
            if (t==T_TIPO_ENT)  emit("ITOF $r11, $r11, $r11");
            if (td==T_TIPO_ENT) emit("ITOF $r12, $r12, $r12");
            emit("FCMP $r11, $r12");
        } else {
            emit("CMP $r11, $r12");
        }
        // convertir banderas en 0/1 segun el operador
        std::string lv = nueva_etiqueta("cmp_v"), lx = nueva_etiqueta("cmp_x");
        const char* salto = "JMP";
        switch (op) {
            case T_EQ: salto="JZ";  break;
            case T_NE: salto="JNZ"; break;
            case T_LT: salto="JL";  break;
            case T_GT: salto="JG";  break;
            case T_LE: salto="JG";  break;   // <=  => NO (>) ; manejado abajo
            case T_GE: salto="JL";  break;   // >=  => NO (<)
        }
        if (op==T_LE || op==T_GE) {
            // verdadero si NO se cumple el salto estricto
            emit(std::string(salto) + " " + lv);   // si estricto, salta a falso
            emit("LDI $r15, #1"); emit("JMP " + lx);
            emit_label(lv); emit("LDI $r15, #0"); emit_label(lx);
            // invertir: arriba pusimos 1 cuando NO salta; corregimos semantica:
        } else {
            emit(std::string(salto) + " " + lv);
            emit("LDI $r15, #0"); emit("JMP " + lx);
            emit_label(lv); emit("LDI $r15, #1"); emit_label(lx);
        }
        return T_TIPO_BOOL;
    }
    return t;
}

static Tipo expr() { return comparacion(); }

// ------------------------------------------------------------
// Sentencias
// ------------------------------------------------------------
static void sentencia();

static void bloque() {
    esperar(T_LLAIZQ, "'{'");
    while (tok != T_LLADER && tok != T_EOF) sentencia();
    esperar(T_LLADER, "'}'");
}

static void sent_si() {
    avanzar();                       // 'si'
    esperar(T_PARIZQ, "'('");
    expr();                          // condicion -> R15 (0/1)
    esperar(T_PARDER, "')'");
    std::string lsino = nueva_etiqueta("sino"), lfin = nueva_etiqueta("finsi");
    emit("LDI $r11, #0");
    emit("CMP $r15, $r11");
    emit("JZ " + lsino);             // si condicion == 0, salta al sino
    bloque();                        // cuerpo verdadero
    emit("JMP " + lfin);
    emit_label(lsino);
    if (tok == T_SINO) { avanzar(); bloque(); }
    emit_label(lfin);
}

static void sent_mientras() {
    avanzar();                       // 'mientras'
    std::string lini = nueva_etiqueta("while"), lfin = nueva_etiqueta("finwhile");
    emit_label(lini);
    esperar(T_PARIZQ, "'('");
    expr();
    esperar(T_PARDER, "')'");
    emit("LDI $r11, #0");
    emit("CMP $r15, $r11");
    emit("JZ " + lfin);
    bloque();
    emit("JMP " + lini);
    emit_label(lfin);
}

// para (ent i = 0; i hasta N; paso P) { ... }
static void sent_para() {
    avanzar();                       // 'para'
    esperar(T_PARIZQ, "'('");
    // inicializacion: puede declarar 'ent i = expr'
    std::string ivar;
    if (tok == T_ENT) {
        avanzar();
        if (tok != T_ID) error("se esperaba identificador en 'para'");
        ivar = comp_lexval;
        declarar(ivar, T_TIPO_ENT, false, 0);
        avanzar();
        esperar(T_ASIGN, "'='");
        expr();
        emit("STORE $r15, var_" + ivar);
    } else if (tok == T_ID) {
        ivar = comp_lexval; usar(ivar); avanzar();
        esperar(T_ASIGN, "'='");
        expr();
        emit("STORE $r15, var_" + ivar);
    } else error("inicializacion de 'para' invalida");
    esperar(T_PYCOMA, "';'");

    std::string lini = nueva_etiqueta("for"), lfin = nueva_etiqueta("finfor");
    emit_label(lini);
    // condicion: 'i hasta LIMITE'  (i < limite)
    if (tok != T_ID) error("se esperaba variable de control en condicion 'para'");
    std::string cvar = comp_lexval; usar(cvar); avanzar();
    esperar(T_HASTA, "'hasta'");
    expr();                          // limite -> R15
    emit("MOV $r12, $r15");
    emit("LOAD $r11, var_" + cvar);
    emit("CMP $r11, $r12");
    emit("JG " + lfin);              // si i > limite, fin (hasta inclusivo? usamos i<=lim)
    emit("JZ " + lfin);              // si i == limite, fin (i < limite)
    esperar(T_PYCOMA, "';'");
    // paso: 'paso P'
    esperar(T_PASO, "'paso'");
    long paso = 1;
    if (tok == T_LIT_ENT) { paso = comp_ival; avanzar(); }
    else error("se esperaba literal entero tras 'paso'");
    esperar(T_PARDER, "')'");
    bloque();
    // incremento
    emit("LOAD  $r11, var_" + ivar);
    emit("ADDI  $r11, $r11, #" + std::to_string(paso));
    emit("STORE $r11, var_" + ivar);
    emit("JMP " + lini);
    emit_label(lfin);
}

static void sent_escribir() {
    avanzar();                       // 'escribir'
    esperar(T_PARIZQ, "'('");
    if (tok == T_LIT_CADENA) {       // escribir("texto") -> comentario/OUT ascii
        emit(std::string("; escribir cadena ") + comp_lexval);
        avanzar();
    } else {
        Tipo t = expr();
        if (t == T_TIPO_REAL) emit("OUT $r15, #1          ; escribir real");
        else                  emit("OUT $r15, #0          ; escribir entero");
    }
    esperar(T_PARDER, "')'");
    esperar(T_PYCOMA, "';'");
}

// asignacion o llamada:  id = expr ;  |  id[idx] = expr ;  |  id ++/-- ;
static void sent_asignacion() {
    std::string nombre = comp_lexval;
    Simbolo& s = usar(nombre);
    avanzar();

    if (tok == T_CORIZQ) {           // id[idx] = expr  (escritura indexada)
        if (!s.es_arreglo) error(nombre + " no es arreglo");
        avanzar();
        expr();                       // indice -> R15
        esperar(T_CORDER, "']'");
        esperar(T_ASIGN, "'='");
        // calcular direccion del elemento y apilarla
        emit("MULI $r11, $r15, #8        ; indice * 8");
        emit("LEA  $r12, " + s.etiqueta + "   ; base del arreglo");
        emit("ADD  $r12, $r12, $r11      ; direccion del elemento");
        emit("PUSH $r12                  ; guarda direccion destino");
        Tipo tv = expr();             // valor -> R15
        if (s.tipo==T_TIPO_REAL && tv==T_TIPO_ENT) emit("ITOF $r15,$r15,$r15");
        emit("POP  $r12                  ; recupera direccion destino");
        emit("STORER $r15, $r12          ; arreglo[indice] = valor");
        esperar(T_PYCOMA, "';'");
        return;
    }
    if (tok == T_INC || tok == T_DEC) {
        const char* ins = (tok==T_INC) ? "INC" : "DEC";
        avanzar();
        emit("LOAD  $r15, " + s.etiqueta);
        emit(std::string(ins) + " $r15");
        emit("STORE $r15, " + s.etiqueta);
        esperar(T_PYCOMA, "';'");
        return;
    }
    // asignacion compuesta o simple
    int compuesto = 0;
    if (tok==T_PLUSEQ||tok==T_MINUSEQ||tok==T_MULEQ||tok==T_DIVEQ) { compuesto = tok; avanzar(); }
    else esperar(T_ASIGN, "'='");

    if (compuesto) emit("LOAD $r15, " + s.etiqueta + "   ; valor previo");
    if (compuesto) emit("PUSH $r15");
    Tipo te = expr();                 // rhs -> R15
    if (compuesto) {
        emit("MOV $r12, $r15");
        emit("POP $r11");
        bool real = (s.tipo==T_TIPO_REAL || te==T_TIPO_REAL);
        if (real && s.tipo==T_TIPO_ENT) emit("ITOF $r11,$r11,$r11");
        if (real && te==T_TIPO_ENT)     emit("ITOF $r12,$r12,$r12");
        int op = (compuesto==T_PLUSEQ)?T_MAS:(compuesto==T_MINUSEQ)?T_MENOS:
                 (compuesto==T_MULEQ)?T_POR:T_DIV;
        switch(op){
            case T_MAS:  emit(real?"FADD $r15,$r11,$r12":"ADD $r15,$r11,$r12"); break;
            case T_MENOS:emit(real?"FSUB $r15,$r11,$r12":"SUB $r15,$r11,$r12"); break;
            case T_POR:  emit(real?"FMUL $r15,$r11,$r12":"MUL $r15,$r11,$r12"); break;
            case T_DIV:  emit(real?"FDIV $r15,$r11,$r12":"DIV $r15,$r11,$r12"); break;
        }
    } else {
        // promover si la variable es real y la expresion entera
        if (s.tipo==T_TIPO_REAL && te==T_TIPO_ENT) emit("ITOF $r15, $r15, $r15");
    }
    emit("STORE $r15, " + s.etiqueta + "   ; guardar " + nombre);
    esperar(T_PYCOMA, "';'");
}

static void sentencia() {
    switch (tok) {
        case T_SI:       sent_si(); break;
        case T_MIENTRAS: sent_mientras(); break;
        case T_PARA:     sent_para(); break;
        case T_ESCRIBIR: sent_escribir(); break;
        case T_ID:       sent_asignacion(); break;
        case T_PYCOMA:   avanzar(); break;   // sentencia vacia
        default: error("sentencia no reconocida");
    }
}

// ------------------------------------------------------------
// Declaraciones
// ------------------------------------------------------------
static Tipo leer_tipo() {
    if (tok==T_ENT)  { avanzar(); return T_TIPO_ENT; }
    if (tok==T_REAL) { avanzar(); return T_TIPO_REAL; }
    if (tok==T_BOOL) { avanzar(); return T_TIPO_BOOL; }
    error("se esperaba un tipo (ent/real/bool)");
}

// var: ( tipo id [= expr] ; | arreglo de tipo id[N] ; )*
static void seccion_var() {
    avanzar();                       // 'var'
    while (tok==T_ENT||tok==T_REAL||tok==T_BOOL||tok==T_ARREGLO) {
        if (tok == T_ARREGLO) {
            avanzar();
            esperar(T_DE, "'de'");
            Tipo t = leer_tipo();
            if (tok != T_ID) error("se esperaba nombre de arreglo");
            std::string nombre = comp_lexval; avanzar();
            esperar(T_CORIZQ, "'['");
            if (tok != T_LIT_ENT) error("tamano de arreglo debe ser literal entero");
            int len = (int)comp_ival; avanzar();
            esperar(T_CORDER, "']'");
            declarar(nombre, t, true, len);
            esperar(T_PYCOMA, "';'");
        } else {
            Tipo t = leer_tipo();
            if (tok != T_ID) error("se esperaba nombre de variable");
            std::string nombre = comp_lexval; avanzar();
            declarar(nombre, t, false, 0);
            if (tok == T_ASIGN) {     // inicializacion
                avanzar();
                Tipo te = expr();
                if (t==T_TIPO_REAL && te==T_TIPO_ENT) emit("ITOF $r15,$r15,$r15");
                emit("STORE $r15, var_" + nombre + "   ; init " + nombre);
            }
            esperar(T_PYCOMA, "';'");
        }
    }
}

// programa: [programa ID ;] [var ...] sentencia* [fin]
static void programa() {
    if (tok == T_PROGRAMA) {
        avanzar();
        if (tok == T_ID) avanzar();
        esperar(T_PYCOMA, "';'");
    }
    // saltar una posible declaracion TDA (no se genera codigo por ahora)
    while (tok == T_TDA) {
        avanzar();
        while (tok != T_FIN && tok != T_EOF) avanzar();
        if (tok == T_FIN) avanzar();
    }
    if (tok == T_VAR) seccion_var();
    while (tok != T_EOF && tok != T_FIN) {
        if (tok == T_VAR) { seccion_var(); continue; }
        sentencia();
    }
    if (tok == T_FIN) avanzar();
    emit("HLT                     ; fin del programa");
}

int main(int argc, char** argv) {
    const char* in_path = nullptr; const char* out_path = nullptr;
    for (int i=1;i<argc;i++){
        if (!strcmp(argv[i],"-o") && i+1<argc) out_path = argv[++i];
        else if (!in_path) in_path = argv[i];
    }
    if (in_path) {
        clin = fopen(in_path, "r");
        if (!clin) { std::fprintf(stderr,"[COMP] no se pudo abrir '%s'\n",in_path); return 1; }
    }
    std::fprintf(stderr, "[COMP] compilando %s ...\n", in_path?in_path:"<stdin>");
    std::fprintf(stderr, "[COMP] fase: analisis lexico + sintactico + semantico...\n");

    avanzar();                       // primer token
    programa();

    std::fprintf(stderr, "[COMP] fase: generacion de codigo ensamblador...\n");
    out = out_path ? fopen(out_path, "w") : stdout;
    if (!out) { std::fprintf(stderr,"[COMP] no se pudo abrir salida\n"); return 1; }

    std::fprintf(out, "; ==== Codigo generado por el compilador SpryC ====\n");
    std::fprintf(out, "; Fuente: %s\n", in_path?in_path:"<stdin>");
    std::fprintf(out, "; Variables: %zu\n\n", tabla.size());
    std::fprintf(out, "%s", codigo.c_str());
    std::fprintf(out, "\n; ---- zona de datos ----\n");
    for (auto& d : datos_decl) std::fprintf(out, "%s\n", d.c_str());

    if (out != stdout) fclose(out);
    std::fprintf(stderr, "[COMP] OK: %zu variable(s), codigo generado.\n", tabla.size());
    return 0;
}
