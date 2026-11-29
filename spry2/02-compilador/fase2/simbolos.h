/* Tabla de simbolos con ambitos anidados, compartida por el
 * analizador semantico y el generador de codigo. */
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

struct Simbolo {
    std::string nombre;
    TipoDato    tipo = TIPO_ERROR;
    Clase       clase = C_VARIABLE;
    std::string tipo_nombre;
    int         longitud = 0;    /* arreglos */
    int         filas = 0, columnas = 0;  /* matrices */
    std::string etiqueta;        /* etiqueta de datos en el .asm (codegen) */
};

struct TablaSimbolos {
    std::vector<std::map<std::string, Simbolo>> ambitos;

    void reiniciar() { ambitos.clear(); ambitos.push_back({}); }
    void entrar_ambito() { ambitos.push_back({}); }
    void salir_ambito()  { if (ambitos.size() > 1) ambitos.pop_back(); }

    bool existe_local(const std::string& n) {
        return ambitos.back().count(n) > 0;
    }
    void declarar(const Simbolo& s) { ambitos.back()[s.nombre] = s; }

    Simbolo* buscar(const std::string& n) {
        for (int i = (int)ambitos.size()-1; i >= 0; i--) {
            auto it = ambitos[i].find(n);
            if (it != ambitos[i].end()) return &it->second;
        }
        return nullptr;
    }
};

#endif
