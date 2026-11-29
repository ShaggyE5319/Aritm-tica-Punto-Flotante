%{
/* ============================================================
 * FASE 2 - ANALIZADOR SINTACTICO del compilador SpryC
 * Metalenguaje: YACC / GNU Bison.
 *
 * Implementa la gramatica SPRY.ebnf. Las acciones semanticas
 * construyen un Arbol de Sintaxis Abstracta (AST, ver ast.h)
 * que luego recorren el analizador semantico y el generador de
 * codigo. Esto cumple el requisito de implementar ACCIONES
 * SEMANTICAS, no solo validar que el programa este bien escrito.
 *
 * Responsabilidad UNICA: analisis sintactico + construccion del
 * AST. No tokeniza (eso es el lexer FLEX) ni genera codigo.
 * ============================================================ */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "ast.h"

extern int yylex();
extern int yylineno;
extern char* yytext;
void yyerror(const char* s);

Nodo* g_raiz = nullptr;
int   g_errores = 0;

/* acumuladores para listas de 'leer' y 'mostrar' */
static Nodo* g_tmp_leer = nullptr;
static Nodo* g_tmp_most = nullptr;

/* helper: agrega un hijo y devuelve el padre */
static Nodo* add(Nodo* p, Nodo* h) { if (h) p->hijos.push_back(h); return p; }
%}

%error-verbose

%union {
    long    ival;
    double  dval;
    char*   sval;
    int     tipo;     /* TipoDato */
    Nodo*   nodo;
    TipoInfo ti;      /* tipo + nombre (para tipos TDA definidos por el usuario) */
}

/* --- Tokens --- */
%token PROGRAMA INICIO FIN TIPO TDA ARREGLO MATRIZ CONSTANTE
%token REPETIR DESDE HASTA PASO MIENTRAS SI SINO SEGUN CASO PREDETERMINADO
%token FUNCION PROCEDIMIENTO RETORNAR VOID LEER MOSTRAR ESCRIBIR HACIA NUEVO
%token PUBLICO PRIVADO ROMPER DE
%token T_ENTERO T_DECIMAL T_LOGICO T_CARACTER T_CADENA T_MEMORIA

%token <ival> LIT_ENT LIT_BOOL
%token <dval> LIT_REAL
%token <sval> LIT_CAD LIT_CAR ID OP_ASIGN

%token INC DEC SHL SHR EQ NE LE GE AND OR

/* --- Tipos de no terminales (todos producen Nodo*) --- */
%type <nodo> unidad globales bloque_programa
%type <nodo> sent_list decl_stmt_list declaracion
%type <nodo> decl_var decl_const decl_arr decl_mat decl_tda decl_func decl_proc
%type <nodo> campo_tda_list campo_tda param_list_opt param_list param
%type <nodo> bloque_sentencias bloque sentencia
%type <nodo> s_asign s_si s_mientras s_repetir s_desde s_segun
%type <nodo> s_llamada s_retorno s_entrada s_salida s_memoria s_romper
%type <nodo> destino acceso_campo_opt lista_arg_opt lista_arg
%type <nodo> caso_list caso_item pred_opt
%type <nodo> expr ternaria e_or e_and e_igual e_rel e_shift e_add e_mul e_unaria e_post
%type <nodo> factor literal constructor
%type <nodo> dim_tipo_opt init_opt
%type <ti> tipo
%type <sval> op_asign

%%

/* ------------------------------------------------------------
 * Unidad / Programa
 * ------------------------------------------------------------ */
unidad
    : globales PROGRAMA ID ';' bloque_programa
        { Nodo* u = nodo(N_PROGRAMA);
          /* las declaraciones globales se anteponen al cuerpo del programa */
          Nodo* body = $5; body->sval = $3; body->linea = yylineno;
          for (auto it = $1->hijos.rbegin(); it != $1->hijos.rend(); ++it)
              body->hijos.insert(body->hijos.begin(), *it);
          u->hijos.push_back(body); g_raiz = u; $$ = u; }
    ;

/* declaraciones globales antes de 'programa' (DeclaracionGlobal* del EBNF) */
globales
    : /* vacio */          { $$ = nodo(N_LISTA); }
    | globales declaracion { $$ = add($1, $2); }
    ;

bloque_programa
    : INICIO decl_stmt_list FIN ID_opt ';'
        { $2->clase = N_BLOQUE; $$ = $2; }
    ;

ID_opt : /* vacio */ | ID ;

/* Secuencia mezclada de declaraciones y sentencias.
 * Las declaraciones fluyen por 'sentencia' (sentencia -> declaracion),
 * evitando duplicar el no terminal 'declaracion' aqui. */
decl_stmt_list
    : /* vacio */                { $$ = nodo(N_LISTA); }
    | decl_stmt_list sentencia   { $$ = add($1, $2); }
    ;

/* ------------------------------------------------------------
 * Declaraciones
 * ------------------------------------------------------------ */
declaracion
    : decl_var   { $$ = $1; }
    | decl_const { $$ = $1; }
    | decl_arr   { $$ = $1; }
    | decl_mat   { $$ = $1; }
    | decl_tda   { $$ = $1; }
    | decl_func  { $$ = $1; }
    | decl_proc  { $$ = $1; }
    ;

tipo
    : T_ENTERO   { $$.t = TIPO_ENTERO;   $$.n = nullptr; }
    | T_DECIMAL  { $$.t = TIPO_DECIMAL;  $$.n = nullptr; }
    | T_LOGICO   { $$.t = TIPO_LOGICO;   $$.n = nullptr; }
    | T_CARACTER { $$.t = TIPO_CARACTER; $$.n = nullptr; }
    | T_CADENA   { $$.t = TIPO_CADENA;   $$.n = nullptr; }
    | T_MEMORIA  { $$.t = TIPO_MEMORIA;  $$.n = nullptr; }
    | ID         { /* tipo definido por usuario: se conserva el nombre del TDA */
                   $$.t = TIPO_TDA; $$.n = $1; }
    ;

dim_tipo_opt
    : /* vacio */                    { $$ = nullptr; }
    | '[' expr ']'                   { Nodo* d = nodo(N_LISTA); add(d,$2); $$ = d; }
    | '[' expr ']' '[' expr ']'      { Nodo* d = nodo(N_LISTA); add(d,$2); add(d,$5); $$ = d; }
    ;

init_opt
    : /* vacio */   { $$ = nullptr; }
    | '=' expr      { $$ = $2; }
    ;

decl_var
    : tipo ID dim_tipo_opt init_opt ';'
        { Nodo* d = nodo(N_DECL_VAR); d->tipo = (TipoDato)$1.t; d->sval = $2;
          if ($1.n) d->tipo_nombre = $1.n;
          d->linea = yylineno;
          if ($3) d->hijos.push_back($3); else d->hijos.push_back(nodo(N_LISTA));
          if ($4) d->hijos.push_back($4);
          $$ = d; }
    ;

decl_const
    : CONSTANTE tipo ID '=' expr ';'
        { Nodo* d = nodo(N_DECL_CONST); d->tipo = (TipoDato)$2.t; d->sval = $3;
          if ($2.n) d->tipo_nombre = $2.n;
          d->linea = yylineno; add(d, $5); $$ = d; }
    ;

decl_arr
    : ARREGLO ID '[' expr ']' DE tipo init_opt ';'
        { Nodo* d = nodo(N_DECL_ARR); d->sval = $2; d->tipo = (TipoDato)$7.t;
          if ($7.n) d->tipo_nombre = $7.n;
          d->linea = yylineno; add(d, $4);               /* [0] tamano */
          if ($8) add(d, $8);                             /* [1] init opc */
          $$ = d; }
    ;

decl_mat
    : MATRIZ ID '[' expr ',' expr ']' DE tipo init_opt ';'
        { Nodo* d = nodo(N_DECL_MAT); d->sval = $2; d->tipo = (TipoDato)$9.t;
          if ($9.n) d->tipo_nombre = $9.n;
          d->linea = yylineno; add(d, $4); add(d, $6);    /* filas, columnas */
          if ($10) add(d, $10);
          $$ = d; }
    ;

decl_tda
    : TDA ID '{' campo_tda_list '}' ';'
        { Nodo* d = nodo(N_DECL_TDA); d->sval = $2; d->linea = yylineno;
          for (auto h : $4->hijos) d->hijos.push_back(h); $$ = d; }
    ;

campo_tda_list
    : campo_tda                 { Nodo* l = nodo(N_LISTA); add(l,$1); $$ = l; }
    | campo_tda_list campo_tda  { $$ = add($1, $2); }
    ;

campo_tda
    : tipo ID dim_tipo_opt init_opt ';'
        { Nodo* c = nodo(N_CAMPO_TDA); c->tipo = (TipoDato)$1.t; c->sval = $2;
          if ($1.n) c->tipo_nombre = $1.n;
          c->linea = yylineno;
          /* hijos: [0] = dimensiones (N_LISTA, vacia si es escalar), [1] = valor inicial opc. */
          if ($3) c->hijos.push_back($3); else c->hijos.push_back(nodo(N_LISTA));
          if ($4) c->hijos.push_back($4);
          $$ = c; }
    ;

decl_func
    : FUNCION ID '(' param_list_opt ')' ':' tipo bloque_sentencias
        { Nodo* f = nodo(N_DECL_FUNC); f->sval = $2; f->tipo = (TipoDato)$7.t;
          if ($7.n) f->tipo_nombre = $7.n;
          f->linea = yylineno; add(f, $4); add(f, $8); $$ = f; }
    | FUNCION ID '(' param_list_opt ')' bloque_sentencias
        { Nodo* f = nodo(N_DECL_FUNC); f->sval = $2; f->tipo = TIPO_VOID;
          f->linea = yylineno; add(f, $4); add(f, $6); $$ = f; }
    ;

decl_proc
    : PROCEDIMIENTO ID '(' param_list_opt ')' bloque_sentencias
        { Nodo* p = nodo(N_DECL_PROC); p->sval = $2; p->tipo = TIPO_VOID;
          p->linea = yylineno; add(p, $4); add(p, $6); $$ = p; }
    ;

param_list_opt
    : /* vacio */   { $$ = nodo(N_LISTA); }
    | param_list    { $$ = $1; }
    ;

param_list
    : param                 { Nodo* l = nodo(N_LISTA); add(l,$1); $$ = l; }
    | param_list ',' param  { $$ = add($1, $3); }
    ;

param
    : tipo ID dim_tipo_opt
        { Nodo* p = nodo(N_PARAM); p->tipo = (TipoDato)$1.t; p->sval = $2;
          if ($1.n) p->tipo_nombre = $1.n;
          p->linea = yylineno;
          if ($3) p->hijos.push_back($3); $$ = p; }
    | CONSTANTE tipo ID dim_tipo_opt
        { Nodo* p = nodo(N_PARAM); p->tipo = (TipoDato)$2.t; p->sval = $3;
          if ($2.n) p->tipo_nombre = $2.n;
          p->linea = yylineno;
          if ($4) p->hijos.push_back($4); $$ = p; }
    ;

/* ------------------------------------------------------------
 * Bloques
 * ------------------------------------------------------------ */
bloque_sentencias
    : '{' decl_stmt_list '}'   { $$ = $2; $$->clase = N_BLOQUE; }
    ;

bloque
    : '{' sent_list '}'        { $$ = $2; $$->clase = N_BLOQUE; }
    ;

sent_list
    : /* vacio */          { $$ = nodo(N_LISTA); }
    | sent_list sentencia  { $$ = add($1, $2); }
    ;

/* ------------------------------------------------------------
 * Sentencias
 * ------------------------------------------------------------ */
sentencia
    : bloque      { $$ = $1; }
    | s_asign     { $$ = $1; }
    | s_si        { $$ = $1; }
    | s_mientras  { $$ = $1; }
    | s_repetir   { $$ = $1; }
    | s_desde     { $$ = $1; }
    | s_segun     { $$ = $1; }
    | s_llamada   { $$ = $1; }
    | s_retorno   { $$ = $1; }
    | s_entrada   { $$ = $1; }
    | s_salida    { $$ = $1; }
    | s_memoria   { $$ = $1; }
    | s_romper    { $$ = $1; }
    | declaracion { $$ = $1; }
    | ';'         { $$ = nodo(N_LISTA); }
    ;

op_asign
    : '='      { $$ = strdup("="); }
    | OP_ASIGN { $$ = $1; }
    ;

s_asign
    : expr op_asign expr ';'
        { Nodo* a = nodo(N_ASIGN); a->sval = $2; a->linea = yylineno;
          add(a, $1); add(a, $3); $$ = a; }
    ;

s_si
    : SI '(' expr ')' bloque_sentencias
        { Nodo* s = nodo(N_SI); s->linea = yylineno; add(s,$3); add(s,$5); $$ = s; }
    | SI '(' expr ')' bloque_sentencias SINO bloque_sentencias
        { Nodo* s = nodo(N_SI); s->linea = yylineno;
          add(s,$3); add(s,$5); add(s,$7); $$ = s; }
    | SI '(' expr ')' bloque_sentencias SINO s_si
        { Nodo* s = nodo(N_SI); s->linea = yylineno;
          add(s,$3); add(s,$5); add(s,$7); $$ = s; }
    ;

s_mientras
    : MIENTRAS '(' expr ')' bloque_sentencias
        { Nodo* s = nodo(N_MIENTRAS); s->linea = yylineno;
          add(s,$3); add(s,$5); $$ = s; }
    ;

s_repetir
    : REPETIR bloque_sentencias MIENTRAS '(' expr ')' ';'
        { Nodo* s = nodo(N_REPETIR); s->linea = yylineno;
          add(s,$2); add(s,$5); $$ = s; }
    ;

s_desde
    : DESDE ID '=' expr HASTA expr bloque_sentencias
        { Nodo* s = nodo(N_DESDE); s->sval = $2; s->linea = yylineno;
          /* hijos: [0]=inicio [1]=hasta [2]=paso (por defecto 1) [3]=cuerpo */
          add(s,$4); add(s,$6); add(s, nodo_lit_ent(1)); add(s,$7); $$ = s; }
    | DESDE ID '=' expr HASTA expr PASO expr bloque_sentencias
        { Nodo* s = nodo(N_DESDE); s->sval = $2; s->linea = yylineno;
          add(s,$4); add(s,$6); add(s,$8); add(s,$9); $$ = s; }
    ;

s_segun
    : SEGUN '(' expr ')' '{' caso_list pred_opt '}'
        { Nodo* s = nodo(N_SEGUN); s->linea = yylineno; add(s,$3);
          for (auto h : $6->hijos) s->hijos.push_back(h);
          if ($7) s->hijos.push_back($7); $$ = s; }
    ;

caso_list
    : /* vacio */          { $$ = nodo(N_LISTA); }
    | caso_list caso_item  { $$ = add($1,$2); }
    ;

caso_item
    : CASO expr ':' sent_list
        { Nodo* c = nodo(N_LISTA); c->sval = "caso"; add(c,$2);
          for (auto h : $4->hijos) c->hijos.push_back(h); $$ = c; }
    ;

pred_opt
    : /* vacio */                   { $$ = nullptr; }
    | PREDETERMINADO ':' sent_list
        { Nodo* c = nodo(N_LISTA); c->sval = "pred";
          for (auto h : $3->hijos) c->hijos.push_back(h); $$ = c; }
    ;

s_llamada
    : expr ';'
        { Nodo* e = nodo(N_EXPR_SENT); e->linea = yylineno; add(e,$1); $$ = e; }
    ;

s_retorno
    : RETORNAR ';'         { $$ = nodo(N_RETORNAR); $$->linea = yylineno; }
    | RETORNAR expr ';'    { Nodo* r = nodo(N_RETORNAR); r->linea = yylineno;
                             add(r,$2); $$ = r; }
    ;

s_entrada
    : LEER destino_list ';'  { $$ = g_tmp_leer; g_tmp_leer = nullptr; }
    ;

/* lista de destinos para 'leer' se acumula en una variable global */
destino_list
    : destino
        { g_tmp_leer = nodo(N_LEER); g_tmp_leer->linea = yylineno; add(g_tmp_leer,$1); }
    | destino_list ',' destino
        { add(g_tmp_leer, $3); }
    ;

s_salida
    : MOSTRAR expr_list ';'  { $$ = g_tmp_most; g_tmp_most = nullptr; }
    ;

expr_list
    : expr
        { g_tmp_most = nodo(N_MOSTRAR); g_tmp_most->linea = yylineno; add(g_tmp_most,$1); }
    | expr_list ',' expr
        { add(g_tmp_most, $3); }
    ;

s_memoria
    : LEER ID DESDE '{' expr '}' ';'
        { Nodo* m = nodo(N_LEER_MEM); m->sval = $2; m->linea = yylineno;
          add(m,$5); $$ = m; }
    | ESCRIBIR expr HACIA '{' expr '}' ';'
        { Nodo* m = nodo(N_ESCRIBIR_MEM); m->linea = yylineno;
          add(m,$2); add(m,$5); $$ = m; }
    ;

s_romper
    : ROMPER ';'   { $$ = nodo(N_ROMPER); $$->linea = yylineno; }
    ;

/* ------------------------------------------------------------
 * Destino (lado izquierdo de asignacion)
 * ------------------------------------------------------------ */
destino
    : ID acceso_campo_opt
        { Nodo* d = nodo(N_ID); d->sval = $1; d->linea = yylineno;
          if ($2) { d = add($2, d); d->clase = N_CAMPO; } $$ = d; }
    | ID '[' expr ']'
        { Nodo* d = nodo(N_INDICE); d->sval = $1; d->linea = yylineno;
          add(d,$3); $$ = d; }
    | ID '[' expr ']' '[' expr ']'
        { Nodo* d = nodo(N_INDICE2); d->sval = $1; d->linea = yylineno;
          add(d,$3); add(d,$6); $$ = d; }
    ;

acceso_campo_opt
    : /* vacio */        { $$ = nullptr; }
    | '.' ID             { Nodo* c = nodo(N_CAMPO); c->sval = $2; $$ = c; }
    ;

/* ------------------------------------------------------------
 * Expresiones (jerarquia de precedencia de SPRY.ebnf)
 * ------------------------------------------------------------ */
expr : ternaria { $$ = $1; } ;

ternaria
    : e_or
        { $$ = $1; }
    | e_or '?' expr ':' ternaria
        { Nodo* t = nodo(N_TERNARIO); add(t,$1); add(t,$3); add(t,$5); $$ = t; }
    ;

e_or
    : e_and                { $$ = $1; }
    | e_or OR e_and        { $$ = nodo_binop("||", $1, $3); }
    ;
e_and
    : e_igual              { $$ = $1; }
    | e_and AND e_igual    { $$ = nodo_binop("&&", $1, $3); }
    ;
e_igual
    : e_rel                { $$ = $1; }
    | e_igual EQ e_rel     { $$ = nodo_binop("==", $1, $3); }
    | e_igual NE e_rel     { $$ = nodo_binop("!=", $1, $3); }
    ;
e_rel
    : e_shift              { $$ = $1; }
    | e_rel '<' e_shift    { $$ = nodo_binop("<", $1, $3); }
    | e_rel LE  e_shift    { $$ = nodo_binop("<=", $1, $3); }
    | e_rel '>' e_shift    { $$ = nodo_binop(">", $1, $3); }
    | e_rel GE  e_shift    { $$ = nodo_binop(">=", $1, $3); }
    ;
e_shift
    : e_add                { $$ = $1; }
    | e_shift SHL e_add    { $$ = nodo_binop("<<", $1, $3); }
    | e_shift SHR e_add    { $$ = nodo_binop(">>", $1, $3); }
    ;
e_add
    : e_mul                { $$ = $1; }
    | e_add '+' e_mul      { $$ = nodo_binop("+", $1, $3); }
    | e_add '-' e_mul      { $$ = nodo_binop("-", $1, $3); }
    ;
e_mul
    : e_unaria             { $$ = $1; }
    | e_mul '*' e_unaria   { $$ = nodo_binop("*", $1, $3); }
    | e_mul '/' e_unaria   { $$ = nodo_binop("/", $1, $3); }
    | e_mul '%' e_unaria   { $$ = nodo_binop("%", $1, $3); }
    ;
e_unaria
    : '+' e_unaria         { $$ = nodo_unop("+", $2); }
    | '-' e_unaria         { $$ = nodo_unop("-", $2); }
    | '!' e_unaria         { $$ = nodo_unop("!", $2); }
    | '~' e_unaria         { $$ = nodo_unop("~", $2); }
    | e_post               { $$ = $1; }
    ;

e_post
    : factor                       { $$ = $1; }
    | e_post '[' expr ']'
        { Nodo* n = nodo(N_INDICE); n->linea = yylineno; add(n,$1); add(n,$3); $$ = n; }
    | e_post '.' ID
        { Nodo* n = nodo(N_CAMPO); n->sval = $3; n->linea = yylineno; add(n,$1); $$ = n; }
    | e_post INC
        { Nodo* n = nodo(N_POSTINC); add(n,$1); $$ = n; }
    | e_post DEC
        { Nodo* n = nodo(N_POSTDEC); add(n,$1); $$ = n; }
    | e_post '(' lista_arg_opt ')'
        { /* llamada a funcion sobre un identificador */
          Nodo* n = nodo(N_LLAMADA); n->linea = yylineno;
          if ($1->clase == N_ID) n->sval = $1->sval; else n->sval = "?";
          for (auto h : $3->hijos) n->hijos.push_back(h); $$ = n; }
    ;

lista_arg_opt
    : /* vacio */   { $$ = nodo(N_LISTA); }
    | lista_arg     { $$ = $1; }
    ;
lista_arg
    : expr                { Nodo* l = nodo(N_LISTA); add(l,$1); $$ = l; }
    | lista_arg ',' expr  { $$ = add($1,$3); }
    ;

factor
    : literal              { $$ = $1; }
    | ID                   { $$ = nodo_id($1); $$->linea = yylineno; }
    | '{' expr '}'         { Nodo* d = nodo(N_DIR_MEM); add(d,$2); $$ = d; }
    | constructor          { $$ = $1; }
    | '(' expr ')'         { $$ = $2; }
    ;

constructor
    : NUEVO ID                        { Nodo* n = nodo(N_NUEVO); n->sval = $2;
                                        n->linea = yylineno; $$ = n; }
    | NUEVO ID '(' lista_arg_opt ')'  { Nodo* n = nodo(N_NUEVO); n->sval = $2;
                                        n->linea = yylineno;
                                        for (auto h : $4->hijos) n->hijos.push_back(h); $$ = n; }
    ;

literal
    : LIT_ENT   { $$ = nodo_lit_ent($1); }
    | LIT_REAL  { $$ = nodo_lit_real($1); }
    | LIT_BOOL  { $$ = nodo_lit_bool($1); }
    | LIT_CAR   { Nodo* n = nodo(N_LIT_CAR); n->sval = $1; n->linea = yylineno; $$ = n; }
    | LIT_CAD   { Nodo* n = nodo(N_LIT_CAD); n->sval = $1; n->linea = yylineno; $$ = n; }
    ;

%%

void yyerror(const char* s) {
    g_errores++;
    fprintf(stderr, "[SINTACTICO] error: %s (linea %d, cerca de '%s')\n",
            s, yylineno, yytext ? yytext : "");
}
