/* ============================================================
 * ANALIZADOR LEXICO DEL COMPILADOR (Spry 1.0) - demostracion
 * Metalenguaje: FLEX + C.
 * Responsabilidad UNICA: analisis lexico del lenguaje SpryC.
 * Reconoce el vocabulario de LEXICO_SPRY.ebnf, clasifica cada
 * lexema en su categoria gramatical y emite el flujo de tokens.
 *
 * NO ensambla, NO enlaza, NO preprocesa. Solo tokeniza. (La
 * version que alimenta al parser YACC esta en fase2/comp2_lexer.l.)
 *
 * --- VOCABULARIO (segun LEXICO_SPRY.ebnf) ---
 * (1) Palabras reservadas: programa, inicio, fin, tipo, tda,
 *     arreglo, matriz, constante, repetir, desde, hasta, paso,
 *     mientras, si, sino, segun, caso, predeterminado, funcion,
 *     procedimiento, retornar, void, leer, mostrar, hacia, nuevo,
 *     publico, privado, romper, escribir, de.
 * (2) Tipos primitivos: entero, decimal, logico, caracter,
 *     cadena, memoria.
 * (3) Literales: booleano (verdadero|falso), numero (real IEEE-754,
 *     hexadecimal, entero), cadena, caracter.
 * (4) Direccion inmediata: { 0x.. } o { entero }.
 * (5) Operadores: ++ -- << >> == != <= >= && || += -= *= /= %=
 *     + - * / % = < > ! ~ ? :
 * (6) Delimitadores: ( ) { } [ ] , ; .
 * (7) Identificador: (_|Letra)(_|Letra|Digito)*
 * (8) Comentarios de linea // y de bloque, se descartan.
 * ============================================================ */
%{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int n_linea = 1;
static int n_tokens = 0;

static void emit(const char *categoria, const char *subtipo) {
    n_tokens++;
    printf("  %-14s %-14s '%s'   (linea %d)\n",
           categoria, (subtipo && *subtipo) ? subtipo : "", yytext, n_linea);
}
%}

%option noyywrap nounput noinput
%option prefix="lx"

DIGITO      [0-9]
LETRA       [A-Za-z_]
ALFANUM     [A-Za-z0-9_]
HEX         0[xX][0-9A-Fa-f]+
ENTERO      [+-]?{DIGITO}+
EXP         [eE][+-]?{DIGITO}+
REAL        [+-]?({DIGITO}+"."{DIGITO}*{EXP}?|"."{DIGITO}+{EXP}?|{DIGITO}+{EXP})
ID          {LETRA}{ALFANUM}*
BLANCO      [ \t\r]+

%x COMENTARIO

%%

{BLANCO}        { }
\n              { n_linea++; }
"//"[^\n]*      { }
"/*"            { BEGIN(COMENTARIO); }
<COMENTARIO>"*/" { BEGIN(INITIAL); }
<COMENTARIO>\n   { n_linea++; }
<COMENTARIO>.    { }

    /* --- Palabras reservadas --- */
"programa"       { emit("PALABRA_CLAVE", "programa"); }
"inicio"         { emit("PALABRA_CLAVE", "inicio"); }
"fin"            { emit("PALABRA_CLAVE", "fin"); }
"tipo"           { emit("PALABRA_CLAVE", "tipo"); }
"tda"            { emit("PALABRA_CLAVE", "tda"); }
"arreglo"        { emit("PALABRA_CLAVE", "arreglo"); }
"matriz"         { emit("PALABRA_CLAVE", "matriz"); }
"constante"      { emit("PALABRA_CLAVE", "constante"); }
"repetir"        { emit("PALABRA_CLAVE", "iteracion"); }
"desde"          { emit("PALABRA_CLAVE", "iteracion"); }
"hasta"          { emit("PALABRA_CLAVE", "iteracion"); }
"paso"           { emit("PALABRA_CLAVE", "iteracion"); }
"mientras"       { emit("PALABRA_CLAVE", "iteracion"); }
"si"             { emit("PALABRA_CLAVE", "seleccion"); }
"sino"           { emit("PALABRA_CLAVE", "seleccion"); }
"segun"          { emit("PALABRA_CLAVE", "seleccion"); }
"caso"           { emit("PALABRA_CLAVE", "seleccion"); }
"predeterminado" { emit("PALABRA_CLAVE", "seleccion"); }
"funcion"        { emit("PALABRA_CLAVE", "funcion"); }
"procedimiento"  { emit("PALABRA_CLAVE", "procedimiento"); }
"retornar"       { emit("PALABRA_CLAVE", "retornar"); }
"void"           { emit("PALABRA_CLAVE", "void"); }
"leer"           { emit("PALABRA_CLAVE", "es"); }
"mostrar"        { emit("PALABRA_CLAVE", "es"); }
"escribir"       { emit("PALABRA_CLAVE", "es"); }
"hacia"          { emit("PALABRA_CLAVE", "memoria"); }
"nuevo"          { emit("PALABRA_CLAVE", "nuevo"); }
"publico"        { emit("PALABRA_CLAVE", "acceso"); }
"privado"        { emit("PALABRA_CLAVE", "acceso"); }
"romper"         { emit("PALABRA_CLAVE", "control"); }
"de"             { emit("PALABRA_CLAVE", "de"); }

    /* --- Tipos primitivos --- */
"entero"         { emit("TIPO", "entero"); }
"decimal"        { emit("TIPO", "decimal"); }
"logico"         { emit("TIPO", "logico"); }
"caracter"       { emit("TIPO", "caracter"); }
"cadena"         { emit("TIPO", "cadena"); }
"memoria"        { emit("TIPO", "memoria"); }

    /* --- Literales booleanos --- */
"verdadero"      { emit("LIT_BOOL", "bool"); }
"falso"          { emit("LIT_BOOL", "bool"); }

    /* --- Literales numericos (REAL antes que ENTERO) --- */
{REAL}           { emit("LIT_REAL", "real"); }
{HEX}            { emit("LIT_ENTERO", "hex"); }
{ENTERO}         { emit("LIT_ENTERO", "dec"); }

    /* --- Literales de cadena y caracter --- */
\"([^\"\\\n]|\\.)*\"   { emit("LIT_CADENA", "cadena"); }
\'([^\'\\\n]|\\.)\'    { emit("LIT_CARACTER", "car"); }

    /* --- Operadores --- */
"++"|"--"                    { emit("OPERADOR", "incr_decr"); }
"<<"|">>"                    { emit("OPERADOR", "desplaz"); }
"=="|"!="|"<="|">="|"<"|">"  { emit("OPERADOR", "relacional"); }
"&&"|"||"|"!"                { emit("OPERADOR", "logico"); }
"+="|"-="|"*="|"/="|"%="     { emit("OPERADOR", "asig_comp"); }
"="                          { emit("OPERADOR", "asignacion"); }
"+"|"-"|"*"|"/"|"%"          { emit("OPERADOR", "aritmetico"); }
"~"                          { emit("OPERADOR", "bit_not"); }
"?"|":"                      { emit("OPERADOR", "ternario"); }

    /* --- Delimitadores --- */
"("     { emit("DELIMITADOR", "par_izq"); }
")"     { emit("DELIMITADOR", "par_der"); }
"["     { emit("DELIMITADOR", "cor_izq"); }
"]"     { emit("DELIMITADOR", "cor_der"); }
"{"     { emit("DELIMITADOR", "lla_izq"); }
"}"     { emit("DELIMITADOR", "lla_der"); }
","     { emit("DELIMITADOR", "coma"); }
";"     { emit("DELIMITADOR", "punto_coma"); }
"."     { emit("DELIMITADOR", "punto"); }
"#"     { emit("DELIMITADOR", "numeral"); }

    /* --- Identificador --- */
{ID}    { emit("IDENTIFICADOR", "id"); }

    /* --- Error lexico --- */
.       { fprintf(stderr, "[LEXICO] error: caracter no reconocido '%s' en linea %d\n",
                  yytext, n_linea); }

%%

int main(int argc, char **argv) {
    const char *in_path = NULL;
    for (int i = 1; i < argc; i++) if (argv[i][0] != '-') in_path = argv[i];

    if (in_path) {
        lxin = fopen(in_path, "r");
        if (!lxin) { fprintf(stderr, "[LEXICO] no se pudo abrir '%s'\n", in_path); return 1; }
    } else {
        lxin = stdin;
    }

    fprintf(stderr, "[LEXICO] analizando %s ...\n", in_path ? in_path : "<stdin>");
    printf("TOKENS RECONOCIDOS (SpryC, segun LEXICO_SPRY.ebnf)\n");
    printf("  %-14s %-14s %s\n", "CATEGORIA", "SUBTIPO", "LEXEMA");
    printf("  --------------------------------------------------------\n");

    lxlex();

    printf("  --------------------------------------------------------\n");
    printf("  Total: %d tokens en %d linea(s).\n", n_tokens, n_linea);
    fprintf(stderr, "[LEXICO] OK: %d tokens.\n", n_tokens);
    if (in_path) fclose(lxin);
    return 0;
}
