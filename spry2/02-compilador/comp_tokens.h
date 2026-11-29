/* Tokens compartidos entre el lexer FLEX y el parser del compilador SpryC. */
#ifndef COMP_TOKENS_H
#define COMP_TOKENS_H

enum {
    T_EOF = 0, T_ERROR = 256,
    /* palabras reservadas */
    T_PROGRAMA, T_VAR, T_ENT, T_REAL, T_BOOL, T_ARREGLO, T_MATRIZ, T_DE,
    T_TDA, T_FIN, T_SI, T_SINO, T_MIENTRAS, T_PARA, T_HASTA, T_PASO,
    T_FUNCION, T_RETORNAR, T_ROMPER, T_CONTINUAR, T_LEER, T_ESCRIBIR,
    /* literales e identificador */
    T_LIT_ENT, T_LIT_REAL, T_LIT_BOOL, T_LIT_CADENA, T_ID,
    /* operadores */
    T_ASIGN, T_MAS, T_MENOS, T_POR, T_DIV, T_MOD,
    T_EQ, T_NE, T_LT, T_LE, T_GT, T_GE,
    T_AND, T_OR, T_NOT,
    T_PLUSEQ, T_MINUSEQ, T_MULEQ, T_DIVEQ, T_INC, T_DEC,
    /* delimitadores */
    T_PARIZQ, T_PARDER, T_CORIZQ, T_CORDER, T_LLAIZQ, T_LLADER,
    T_COMA, T_PYCOMA, T_DOSP, T_PUNTO
};

/* Interfaz del lexer hacia el parser */
int   cllex(void);              /* siguiente token (prefijo FLEX "cl") */
extern int    comp_linea;
extern char   comp_lexval[256];
extern long   comp_ival;
extern double comp_fval;

#endif
