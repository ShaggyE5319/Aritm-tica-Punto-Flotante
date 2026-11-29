/* Tabla de simbolos con ambitos anidados, compartida por el
 * analizador semantico y el generador de codigo.
 *
 * Los atributos 'linea_declaracion', 'nivel_ambito', 'parametros' y
 * 'campos' siguen el diseno de la tabla de simbolos del equipo
 * (documento "Las tablas de simbolos y semantica"). */
#ifndef SPRY_SIMBOLOS_H
#define SPRY_SIMBOLOS_H

#include <string>
#include <vector>
#include <map>
#include "ast.h"

enum Clase {
    C_VARIABLE, C_CONSTANTE, C_ARREGLO, C_MATRIZ,
    C_FUNCION, C_PROCEDIMIENTO, C_PARAMETRO, C_TDA
};

/* Parametro formal de una funcion o procedimiento. */
struct ParamInfo {
    std::string nombre;
    TipoDato    tipo = TIPO_ERROR;
    std::string tipo_nombre;           /* nombre del TDA, si aplica */
};

/* Campo declarado dentro de un TDA. */
struct CampoInfo {
    std::string      nombre;
    TipoDato         tipo = TIPO_ERROR;
    std::string      tipo_nombre;      /* nombre del TDA, si el campo es de tipo TDA */
    std::vector<int> dims;             /* vacio = escalar; 1 o 2 dimensiones */
};

struct Simbolo {
    std::string nombre;
    TipoDato    tipo = TIPO_ERROR;
    Clase       clase = C_VARIABLE;
    std::string tipo_nombre;
    int         longitud = 0;    /* arreglos */
    int         filas = 0, columnas = 0;  /* matrices */
    std::string etiqueta;        /* etiqueta de datos en el .asm (codegen) */

    int         linea_declaracion = 0;    /* linea fuente donde se declaro */
    int         nivel_ambito = 0;         /* profundidad de la pila de ambitos */
    std::vector<ParamInfo> parametros;    /* funciones y procedimientos */
    std::map<std::string, CampoInfo> campos;  /* TDA: campos por nombre */
    std::vector<std::string> orden_campos;    /* TDA: orden de declaracion */
};

struct TablaSimbolos {
    std::vector<std::map<std::string, Simbolo>> ambitos;

    void reiniciar() { ambitos.clear(); ambitos.push_back({}); }
    void entrar_ambito() { ambitos.push_back({}); }
    void salir_ambito()  { if (ambitos.size() > 1) ambitos.pop_back(); }

    bool existe_local(const std::string& n) {
        return ambitos.back().count(n) > 0;
    }
    void declarar(const Simbolo& s) {
        Simbolo c = s;
        c.nivel_ambito = (int)ambitos.size() - 1;
        ambitos.back()[c.nombre] = c;
    }

    Simbolo* buscar(const std::string& n) {
        for (int i = (int)ambitos.size()-1; i >= 0; i--) {
            auto it = ambitos[i].find(n);
            if (it != ambitos[i].end()) return &it->second;
        }
        return nullptr;
    }
};

#endif
