%{
/* ============================================================
 * COMPILADOR SpryC - Analizador lexico para el PARSER
 * Metalenguaje: FLEX + C.
 *
 * Reutiliza el mismo vocabulario que el modulo lexico de la
 * fase D, pero en lugar de solo IMPRIMIR los tokens, los
 * DEVUELVE (con su valor) al analizador sintactico descendente.
 *
 * Responsabilidad UNICA: tokenizar para el parser. No analiza
 * sintaxis ni genera codigo (eso lo hacen comp_parser/codegen).
 * ============================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "comp_tokens.h"

int   comp_linea = 1;
char  comp_lexval[256];   /* lexema del ultimo token */
long  comp_ival;          /* valor entero */
double comp_fval;         /* valor real  */

static int tok(int t) { snprintf(comp_lexval,sizeof(comp_lexval),"%s",yytext); return t; }
%}

%option noyywrap nounput noinput
%option prefix="cl"

DIGITO   [0-9]
LETRA    [A-Za-z_]
ALFANUM  [A-Za-z0-9_]
HEX      0[xX][0-9A-Fa-f]+
ENTERO   {DIGITO}+
EXP      [eE][+-]?{DIGITO}+
REAL     ({DIGITO}+\.{DIGITO}+{EXP}?)|({DIGITO}+{EXP})|(\.{DIGITO}+{EXP}?)
ID       {LETRA}{ALFANUM}*
BLANCO   [ \t\r]+

%x COMENTARIO

%%

{BLANCO}         { }
\n               { comp_linea++; }
"//"[^\n]*       { }
"/*"             { BEGIN(COMENTARIO); }
<COMENTARIO>"*/" { BEGIN(INITIAL); }
<COMENTARIO>\n   { comp_linea++; }
<COMENTARIO>.    { }

    /* Palabras reservadas */
"programa"   { return tok(T_PROGRAMA); }
"var"        { return tok(T_VAR); }
"ent"        { return tok(T_ENT); }
"real"       { return tok(T_REAL); }
"bool"       { return tok(T_BOOL); }
"arreglo"    { return tok(T_ARREGLO); }
"matriz"     { return tok(T_MATRIZ); }
"de"         { return tok(T_DE); }
"tda"        { return tok(T_TDA); }
"fin"        { return tok(T_FIN); }
"si"         { return tok(T_SI); }
"sino"       { return tok(T_SINO); }
"mientras"   { return tok(T_MIENTRAS); }
"para"       { return tok(T_PARA); }
"hasta"      { return tok(T_HASTA); }
"paso"       { return tok(T_PASO); }
"funcion"    { return tok(T_FUNCION); }
"retornar"   { return tok(T_RETORNAR); }
"romper"     { return tok(T_ROMPER); }
"continuar"  { return tok(T_CONTINUAR); }
"leer"       { return tok(T_LEER); }
"escribir"   { return tok(T_ESCRIBIR); }
"verdadero"  { comp_ival = 1; return tok(T_LIT_BOOL); }
"falso"      { comp_ival = 0; return tok(T_LIT_BOOL); }

    /* Literales numericos: REAL antes que ENTERO */
{REAL}       { comp_fval = atof(yytext); return tok(T_LIT_REAL); }
{HEX}        { comp_ival = strtol(yytext,NULL,16); return tok(T_LIT_ENT); }
{ENTERO}     { comp_ival = strtol(yytext,NULL,10); return tok(T_LIT_ENT); }

\"([^\"\\\n]|\\.)*\"  { return tok(T_LIT_CADENA); }

    /* Operadores (de dos caracteres primero) */
"=="  { return tok(T_EQ); }
"!="  { return tok(T_NE); }
"<="  { return tok(T_LE); }
">="  { return tok(T_GE); }
"&&"  { return tok(T_AND); }
"||"  { return tok(T_OR); }
"+="  { return tok(T_PLUSEQ); }
"-="  { return tok(T_MINUSEQ); }
"*="  { return tok(T_MULEQ); }
"/="  { return tok(T_DIVEQ); }
"++"  { return tok(T_INC); }
"--"  { return tok(T_DEC); }
"<"   { return tok(T_LT); }
">"   { return tok(T_GT); }
"!"   { return tok(T_NOT); }
"="   { return tok(T_ASIGN); }
"+"   { return tok(T_MAS); }
"-"   { return tok(T_MENOS); }
"*"   { return tok(T_POR); }
"/"   { return tok(T_DIV); }
"%"   { return tok(T_MOD); }

    /* Delimitadores */
"("   { return tok(T_PARIZQ); }
")"   { return tok(T_PARDER); }
"["   { return tok(T_CORIZQ); }
"]"   { return tok(T_CORDER); }
"{"   { return tok(T_LLAIZQ); }
"}"   { return tok(T_LLADER); }
","   { return tok(T_COMA); }
";"   { return tok(T_PYCOMA); }
":"   { return tok(T_DOSP); }
"."   { return tok(T_PUNTO); }

{ID}  { return tok(T_ID); }

.     { fprintf(stderr,"[COMP] error lexico: '%s' en linea %d\n", yytext, comp_linea);
        return T_ERROR; }

<<EOF>>  { return T_EOF; }

%%
