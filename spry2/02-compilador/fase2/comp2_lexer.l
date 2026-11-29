%{
/* ============================================================
 * FASE 2 - ANALIZADOR LEXICO del compilador SpryC
 * Metalenguaje: FLEX. Alimenta al parser YACC/Bison.
 *
 * Implementa LEXICO_SPRY.ebnf: vocabulario oficial en espanol,
 * tipos primitivos, literales (entero/hex/real IEEE-754,
 * cadena, caracter, booleano), direccion inmediata {..},
 * operadores y delimitadores.
 *
 * Responsabilidad UNICA: tokenizar. Devuelve tokens y su valor
 * (yylval) al parser; no analiza sintaxis.
 * ============================================================ */
#include <stdlib.h>
#include <string.h>
#include "ast.h"
#include "comp2_parser.tab.h"

int yycolumna = 1;
extern int yylineno;

/* copia el lexema actual a yylval.sval (string del parser) */
static void set_sval(void);
%}

%option noyywrap nounput noinput yylineno

DIGITO   [0-9]
LETRA    [A-Za-z_]
ALNUM    [A-Za-z0-9_]
HEX      0[xX][0-9A-Fa-f]+
ENTERO   {DIGITO}+
EXP      [eE][+-]?{DIGITO}+
REAL     ({DIGITO}+"."{DIGITO}*{EXP}?)|("."{DIGITO}+{EXP}?)|({DIGITO}+{EXP})
ID       {LETRA}{ALNUM}*

%x COMENTARIO

%%

[ \t\r]+          { }
\n                { }
"//"[^\n]*        { }
"/*"              { BEGIN(COMENTARIO); }
<COMENTARIO>"*/"  { BEGIN(INITIAL); }
<COMENTARIO>\n    { }
<COMENTARIO>.     { }

    /* --- Palabras reservadas --- */
"programa"       { return PROGRAMA; }
"inicio"         { return INICIO; }
"fin"            { return FIN; }
"tipo"           { return TIPO; }
"tda"            { return TDA; }
"arreglo"        { return ARREGLO; }
"matriz"         { return MATRIZ; }
"constante"      { return CONSTANTE; }
"repetir"        { return REPETIR; }
"desde"          { return DESDE; }
"hasta"          { return HASTA; }
"paso"           { return PASO; }
"mientras"       { return MIENTRAS; }
"si"             { return SI; }
"sino"           { return SINO; }
"segun"          { return SEGUN; }
"caso"           { return CASO; }
"predeterminado" { return PREDETERMINADO; }
"funcion"        { return FUNCION; }
"procedimiento"  { return PROCEDIMIENTO; }
"retornar"       { return RETORNAR; }
"void"           { return VOID; }
"leer"           { return LEER; }
"mostrar"        { return MOSTRAR; }
"escribir"       { return ESCRIBIR; }
"hacia"          { return HACIA; }
"nuevo"          { return NUEVO; }
"publico"        { return PUBLICO; }
"privado"        { return PRIVADO; }
"romper"         { return ROMPER; }
"de"             { return DE; }

    /* --- Tipos primitivos --- */
"entero"         { return T_ENTERO; }
"decimal"        { return T_DECIMAL; }
"logico"         { return T_LOGICO; }
"caracter"       { return T_CARACTER; }
"cadena"         { return T_CADENA; }
"memoria"        { return T_MEMORIA; }

    /* --- Literales booleanos --- */
"verdadero"      { yylval.ival = 1; return LIT_BOOL; }
"falso"          { yylval.ival = 0; return LIT_BOOL; }

    /* --- Literales numericos: REAL antes que ENTERO --- */
{REAL}           { yylval.dval = atof(yytext); return LIT_REAL; }
{HEX}            { yylval.ival = strtol(yytext, NULL, 16); return LIT_ENT; }
{ENTERO}         { yylval.ival = strtol(yytext, NULL, 10); return LIT_ENT; }

    /* --- Literales de cadena y caracter --- */
\"([^\"\\\n]|\\.)*\"  { set_sval(); return LIT_CAD; }
\'([^\'\\\n]|\\.)\'   { set_sval(); return LIT_CAR; }

    /* --- Operadores de dos caracteres (antes que los de uno) --- */
"++"  { return INC; }
"--"  { return DEC; }
"<<"  { return SHL; }
">>"  { return SHR; }
"=="  { return EQ; }
"!="  { return NE; }
"<="  { return LE; }
">="  { return GE; }
"&&"  { return AND; }
"||"  { return OR; }
"+="  { yylval.sval = strdup("+="); return OP_ASIGN; }
"-="  { yylval.sval = strdup("-="); return OP_ASIGN; }
"*="  { yylval.sval = strdup("*="); return OP_ASIGN; }
"/="  { yylval.sval = strdup("/="); return OP_ASIGN; }
"%="  { yylval.sval = strdup("%="); return OP_ASIGN; }

    /* --- Operadores y delimitadores de un caracter --- */
"+"  { return '+'; }
"-"  { return '-'; }
"*"  { return '*'; }
"/"  { return '/'; }
"%"  { return '%'; }
"="  { return '='; }
"<"  { return '<'; }
">"  { return '>'; }
"!"  { return '!'; }
"~"  { return '~'; }
"?"  { return '?'; }
":"  { return ':'; }
"("  { return '('; }
")"  { return ')'; }
"{"  { return '{'; }
"}"  { return '}'; }
"["  { return '['; }
"]"  { return ']'; }
","  { return ','; }
";"  { return ';'; }
"."  { return '.'; }
"#"  { return '#'; }

    /* --- Identificador --- */
{ID}  { set_sval(); return ID; }

.     { fprintf(stderr, "[LEXICO] caracter no reconocido '%s' en linea %d\n",
                 yytext, yylineno); }

%%

static void set_sval(void) {
    yylval.sval = strdup(yytext);
}
