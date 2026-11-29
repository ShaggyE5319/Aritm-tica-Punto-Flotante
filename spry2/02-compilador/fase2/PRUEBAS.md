# Fase 2 — Pruebas de escritorio del compilador SpryC

Compilador construido con **FLEX** (léxico) + **GNU Bison / YACC** (sintaxis con
acciones semánticas que construyen un AST) + análisis semántico de tipos +
generación de código a ensamblador Spry 1.0.

Pipeline de cada prueba:

```
programa.spry ─[spryc: léxico→sintáctico(YACC)→semántico→codegen]→ .asm
            ─[preprocesador]→ .spp ─[ensamblador]→ .obj
            ─[enlazador]→ .img ─[emulador]→ resultado en pantalla
```

Ejecutar todas: `make test2`  ·  Una sola: `./spry.sh ejemplos/<prog>.spry -b 0x200 -q`

Las cinco pruebas usan construcciones representativas: secuencia, selección
(`si/sino`, `segun/caso`), iteración (`mientras`, `repetir`, `desde`), TDA,
variables, arreglos, matrices, funciones con parámetros y aritmética de punto
flotante IEEE-754.

---

## Derivación gramatical (prueba de escritorio)

Toda prueba deriva del símbolo inicial `Unidad` de `SPRY.ebnf`:

```
Unidad      ::= DeclaracionGlobal* Programa
Programa    ::= "programa" Identificador ";" BloquePrograma
BloquePrograma ::= "inicio" Declaracion* Sentencia* "fin" Identificador? ";"
```

A continuación, para cada programa, se indica la regla de la gramática que
justifica cada construcción, y se compara el resultado esperado (cálculo a mano)
con el obtenido al ejecutarlo.

---

### Prueba 1 — Algoritmo de Euclides (MCD) [OBLIGATORIO]

`ejemplos/euclides.spry`. Calcula MCD(48, 36) por restas sucesivas.

Derivación de las partes clave:

```
Programa          -> "programa" "Euclides" ";" BloquePrograma
BloquePrograma    -> "inicio" Declaracion Declaracion Sentencia "fin" ...
Declaracion       -> DeclaracionVariable -> Tipo Id "=" Expresion ";"
                     ("entero" "a" "=" 48 ";")
SentenciaMientras -> "mientras" "(" Expresion ")" BloqueSentencias
  Expresion       -> ... -> ExpresionIgualdad ("a" "!=" "b")
  BloqueSentencias-> "{" SentenciaSi "}"
  SentenciaSi     -> "si" "(" a ">" b ")" { a = a - b; }
                     "sino" { b = b - a; }
SentenciaSalida   -> "mostrar" Expresion ";"   ("mostrar" "a")
```

Prueba de escritorio (traza del bucle):

| paso | a  | b  | a>b | acción      |
|-----:|---:|---:|:---:|:------------|
| 0    | 48 | 36 | sí  | a = 48-36=12|
| 1    | 12 | 36 | no  | b = 36-12=24|
| 2    | 12 | 24 | no  | b = 24-12=12|
| 3    | 12 | 12 | —   | a==b → fin  |

**Esperado:** 12. **Obtenido:** `[OUT] (entero) 12`. ✅

---

### Prueba 2 — Estadística con arreglo y punto flotante

`ejemplos/estadistica.spry`. Llena `arreglo datos[5]`, suma y promedia en `decimal`.

```
DeclaracionArreglo -> "arreglo" "datos" "[" 5 "]" "de" "entero" ";"
SentenciaDesde     -> "desde" "i" "=" 0 "hasta" 4 BloqueSentencias
  Destino          -> Identificador DimensionDestino  ("datos" "[" i "]")
SentenciaSalida    -> "mostrar" suma ;  "mostrar" promedio ;
  promedio = suma / 4.0   -> ExpresionMultiplicativa con operando LiteralDecimal
```

Prueba de escritorio:
- `datos[i] = (i+1)*10` → 10, 20, 30, 40, 50
- `suma` = 10+20+30+40+50 = **150**
- `promedio = suma / 4.0` = 150/4.0 = **37.5** (división IEEE-754)

**Esperado:** 150 y 37.5. **Obtenido:** `150`, `(real) 37.5`. ✅

---

### Prueba 3 — Traza de matriz con `segun/caso`

`ejemplos/matriz.spry`. Matriz 3×3, suma de la diagonal y clasificación.

```
DeclaracionMatriz -> "matriz" "m" "[" 3 "," 3 "]" "de" "entero" ";"
desde i ... { desde j ... { m[i][j] = i*3+j; } }   (iteración anidada)
SentenciaSegun    -> "segun" "(" traza ")" "{"
                       "caso" 12 ":" ...
                       "caso" 0 ":" ...
                       "predeterminado" ":" ... "}"
```

Prueba de escritorio:
- `m[i][j] = i*3+j` llena 0..8
- traza = m[0][0]+m[1][1]+m[2][2] = 0+4+8 = **12**
- `segun(12)` entra en `caso 12:` → `clase = 100`

**Esperado:** 12 y 100. **Obtenido:** `12`, `100`. ✅

---

### Prueba 4 — Función `potencia` y `repetir…mientras`

`ejemplos/potencia.spry`. Declaración y llamada de función con parámetros.

```
DeclaracionFuncion -> "funcion" "potencia" "(" ListaParametros ")" ":" "entero"
                       BloqueSentencias
ListaParametros    -> Parametro "," Parametro  ("entero base", "entero exp")
SentenciaLlamada   -> Llamada ";"   ("potencia" "(" 2 "," 10 ")")
SentenciaRepetir   -> "repetir" BloqueSentencias "mientras" "(" Expresion ")" ";"
```

Prueba de escritorio:
- `potencia(2,10)`: resultado = 2¹⁰ = **1024**
- `repetir { acum*=3; n++ } mientras (n<=4)`: 3⁴ = **81**

**Esperado:** 1024 y 81. **Obtenido:** `1024`, `81`. ✅

---

### Prueba 5 — Círculo con TDA, constante decimal y ternario

`ejemplos/circulo.spry`. TDA `Punto`, aritmética flotante IEEE-754 y operador `?:`.

```
DeclaracionTDA     -> "tda" "Punto" "{" CampoTDA CampoTDA "}" ";"
DeclaracionConstante -> "constante" "decimal" "PI" "=" 3.1416 ";"
Asignacion         -> area = PI * radio * radio ;   (FMUL en cadena)
ExpresionTernaria  -> (area > 50.0) "?" 1 ":" 0
```

Prueba de escritorio:
- `area = PI*r*r` = 3.1416 × 5 × 5 = **78.54**
- `perimetro = 2.0*PI*r` = 2 × 3.1416 × 5 = **31.416**
- `grande = (area > 50.0) ? 1 : 0` = **1**

**Esperado:** 78.54, 31.416, 1. **Obtenido:** `(real) 78.54`, `(real) 31.416`, `1`. ✅

---

## Resumen

| Prueba        | Construcciones ejercitadas                              | Resultado |
|---------------|---------------------------------------------------------|-----------|
| euclides      | mientras, si/sino, resta, igualdad                      | 12 ✅ |
| estadistica   | arreglo, desde, decimal, división IEEE-754, promoción   | 150, 37.5 ✅ |
| matriz        | matriz 2D, desde anidado, segun/caso                    | 12, 100 ✅ |
| potencia      | función+parámetros+retorno, llamada, repetir            | 1024, 81 ✅ |
| circulo       | tda, constante, decimal, cadena de FMUL, ternario       | 78.54, 31.416, 1 ✅ |

El compilador además **rechaza** programas mal formados: errores sintácticos
(token inesperado), semánticos de declaración (identificador no declarado) y de
tipos (asignar `decimal` a `entero`). Ver ejemplos en el README.
