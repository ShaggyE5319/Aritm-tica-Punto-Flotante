# SPL — Sistema de Procesamiento del Lenguaje (Spry 1.0)

Sistema de Procesamiento del Lenguaje para el computador **Spry 1.0**
(Tareas #09 y #10). Construido con los metalenguajes **FLEX** (léxico) y
**GNU Bison / YACC** (sintaxis con acciones semánticas) junto con **C** y
**C++**. Incluye compilador de alto nivel, preprocesador, ensamblador,
enlazador-cargador y un emulador que ejecuta el código y muestra el resultado.

El sistema son programas independientes, cada uno en su propio directorio.
**Ninguna fase mezcla responsabilidades de otra**: se comunican solo a través de
los formatos de archivo descritos en [`include/formatos.md`](include/formatos.md).

> **Etapas del proyecto.** La **Etapa 1** construyó el preprocesador, el
> analizador léxico, el ensamblador y el enlazador-cargador (todo en FLEX+C/C++)
> más el emulador. La **Etapa 2** construyó el **compilador completo** con
> analizador sintáctico (YACC/Bison), analizador semántico y generación de
> código: `02-compilador/fase2/`. Ese compilador implementa la gramática de
> `SPRY.ebnf` con acciones semánticas y es el punto de entrada para los archivos
> `.spry`. Ver [`02-compilador/fase2/PRUEBAS.md`](02-compilador/fase2/PRUEBAS.md)
> para las cinco pruebas de escritorio (incluida la del algoritmo de Euclides).

### Punto de entrada principal (Etapa 2): lenguaje SpryC `.spry`

```
 programa.spry
      │
      ▼  (02/fase2) COMPILADOR = léxico(FLEX) + sintáctico(YACC) + semántico + codegen
 programa.asm  ─[01 Preproc]→ .spp ─[03 Asm]→ .obj ─[04 Enlazador]→ .img ─[05 Emulador]→ resultado
```

```bash
make
./spry.sh ejemplos/euclides.spry -b 0x200 -q     # MCD(48,36) = 12
make test2                                        # corre las 5 pruebas de la Etapa 2
```

### Interfaz gráfica (la forma más fácil de usarlo)

Una GUI sencilla (Tkinter, tonos verdes) para no tocar la terminal: lista los
programas de `ejemplos/`, los ejecuta con un clic, muestra el log de las **5
etapas** del pipeline y el **resultado en pantalla**.

```bash
make gui          # compila si hace falta y abre la ventana
# o bien:
./gui/spry-gui.sh
```

Uso: elige un programa en la lista de la izquierda y pulsa **▶ EJECUTAR**. Los
cinco indicadores de etapa pasan de ○ (pendiente) a ● (hecho) o ✖ (error); el
log central muestra lo que reporta cada fase y el recuadro inferior muestra lo
que el programa escribe con `mostrar`. Requiere `python3` con `tkinter` (incluido
en la mayoría de instalaciones de Python).

---

## El flujo de las herramientas (cómo encajan)

Hay **dos puntos de entrada** según en qué nivel escribas el programa:

### A) Partiendo del lenguaje de alto nivel SpryC (`.spryc`) — 5 fases

```
 programa.spryc
      │
      ▼  (02) COMPILADOR  = léxico(FLEX) + parser + semántico + generador
 programa.asm        ← ensamblador Spry 1.0
      │
      ▼  (01) PREPROCESADOR (FLEX)          #include / #define
 programa.spp
      │
      ▼  (03) ENSAMBLADOR (FLEX+C)          mnemónicos → código máquina
 programa.obj        ← objeto relocalizable (código + símbolos + reloc)
      │
      ▼  (04) ENLAZADOR-CARGADOR (FLEX+C)   relocaliza y ubica en RAM
 programa.img        ← imagen de memoria lista para cargar
      │
      ▼  (05) EMULADOR (C++)                RAM + ALU + ciclo Fetch-Decode-Execute
 RESULTADO EN PANTALLA
```

### B) Partiendo directamente del ensamblador (`.asm`) — 4 fases

Si ya escribes en ensamblador Spry 1.0, se omite el compilador:

```
 programa.asm ─[01 Preproc]→ .spp ─[03 Asm]→ .obj ─[04 Enlazador]→ .img ─[05 Emulador]→ resultado
```

El script `./spry.sh` detecta la extensión y elige el flujo automáticamente,
mostrando en qué etapa va (1/5 … 5/5 ó 1/4 … 4/4) hasta ver el resultado.

| # | Fase | Directorio | Metalenguaje/Lenguaje | Entrada → Salida |
|---|------|------------|-----------------------|------------------|
| 01 | **A** Preprocesador | `01-preprocesador/` | FLEX + C | `.asm/.spry` → `.spp` |
| 02 | **D** Léxico + **Compilador** | `02-compilador/` | FLEX + C/C++ | `.spryc` → tokens / `.asm` |
| 03 | **B** Ensamblador | `03-ensamblador/` | FLEX + C | `.spp/.asm` → `.obj` |
| 04 | **C** Enlazador-Cargador | `04-enlazador/` | FLEX + C | `.obj` → `.img` |
| 05 | **E** Emulador | `05-emulador/` | C++ | `.img` → ejecución |

> El directorio `02-compilador/` contiene **dos programas**: `lexico` (fase D
> pura, que solo imprime los tokens y sus categorías, tal como pide el enunciado)
> y `compilador` (el compilador completo que reutiliza el mismo léxico FLEX y
> añade parser, análisis semántico y generación de código).

---

## Construcción

```bash
make            # compila las 6 piezas (preproc, léxico, compilador, asm, enlazador, emulador)
make test       # compila y corre los ejemplos de demostración
make clean      # limpia binarios y artefactos
```

Requisitos: `flex`, `gcc`, `g++`, `make`.

---

## Cómo probar un ejemplo (lo más rápido)

```bash
make

# Programa de alto nivel completo (5 fases): factorial, arreglos, flotante
./spry.sh ejemplos/programa.spryc -b 0x200 -q
```

Salida esperada (las líneas `[OUT]` son lo que el programa escribe en pantalla):

```
        [OUT] (entero) 120      ← factorial(5)
        [OUT] (entero) 100      ← suma del arreglo
        [OUT] (entero) 1        ← la selección (total > 50)
        [OUT] (real)  10.28     ← (3.14 + 2.0) * 2.0
```

Quita el `-q` para ver la **traza ciclo a ciclo** del emulador con las etapas
`[FETCH]` y `[EXEC]` y el estado de los registros tras cada instrucción.

### Opciones del emulador (reenviadas por `spry.sh`)

- `-b 0xBASE` dirección base de carga (la usa el enlazador),
- `-q` modo silencioso (sin traza ciclo a ciclo),
- `-w 0xADDR,…` observar posiciones de RAM al final,
- `-d 0xADDR=VAL,…` precargar datos en RAM (palabras de 64 bits),
- `-f R,…` mostrar registros como real (IEEE-754),
- `-m N` límite de ciclos.

### Más ejemplos verificados

```bash
# --- Desde alto nivel (.spryc, 5 fases) ---
./spry.sh ejemplos/programa.spryc -b 0x200 -q

# --- Desde ensamblador (.asm, 4 fases) ---
./spry.sh ejemplos/factorial.asm -b 0x200 -q        # R1 = 120
./spry.sh ejemplos/fibonacci.asm -b 0x200 -q        # R2 = 13
./spry.sh ejemplos/flotante.asm  -b 0x200 -q -f 0,1,2,3,4   # R4 = 5.14
./spry.sh ejemplos/vector.asm    -b 0x000 -q \
    -d 0x100=10,0x108=20,0x110=30,0x118=40,0x120=50 -w 0x140   # 150
```

### Ejecutar cada fase por separado (manual)

```bash
./02-compilador/compilador  ejemplos/programa.spryc -o prog.asm
./01-preprocesador/preprocesador prog.asm -o prog.spp
./03-ensamblador/ensamblador prog.spp -o prog.obj -n prog
./04-enlazador/enlazador     prog.obj -o prog.img -b 0x200
./05-emulador/emulador       prog.img            # traza completa
./05-emulador/emulador       prog.img -q         # solo resultado

# Fase D aislada (solo tokens, como pide el enunciado):
./02-compilador/lexico ejemplos/ejemplo.spryc
```

---

## Fase A — Preprocesador

Equivalente en FLEX del `preprocesador.py` de referencia. Gestiona:

- `#include "archivo"` — inserta el contenido (resuelto relativo al archivo
  actual), con límite de profundidad de inclusión (10).
- `#define NOMBRE valor` — define una macro; los identificadores que coincidan
  se expanden recursivamente evitando ciclos.

```bash
./01-preprocesador/preprocesador entrada.spry -o salida.spp
```

---

## Fase D — Analizador Léxico + Compilador del lenguaje SpryC

El directorio `02-compilador/` contiene dos ejecutables.

**`lexico`** — el analizador léxico puro (lo que pide el enunciado): tokeniza el
lenguaje imperativo de alto nivel **SpryC** (con TDA, secuencia, selección,
iteración, variables, arreglos, matrices y punto flotante) e imprime cada lexema
con su categoría gramatical.

```bash
./02-compilador/lexico ejemplos/ejemplo.spryc
```

**`compilador`** — el compilador completo. Reutiliza el mismo analizador léxico
en FLEX (`comp_lexer.l`) y añade **parser de descenso recursivo**, **análisis
semántico** (tabla de símbolos con tipos `ent`/`real`) y **generación de código**
que produce ensamblador Spry 1.0.

```bash
./02-compilador/compilador ejemplos/programa.spryc -o programa.asm
```

### Lenguaje SpryC aceptado por el compilador

```
programa  = [ "programa" ID ";" ] { tda } [ seccion_var ] { sentencia } [ "fin" ]
tda       = "tda" ID { tipo ID ";" } "fin"            (reconocido; sin codegen aún)
seccion_var = "var" { decl }
decl      = tipo ID [ "=" expr ] ";"
          | "arreglo" "de" tipo ID "[" ENTERO "]" ";"
tipo      = "ent" | "real" | "bool"

sentencia = asignacion | si | mientras | para | escribir | ";"
asignacion = ID ( "=" | "+=" | "-=" | "*=" | "/=" ) expr ";"
          | ID ( "++" | "--" ) ";"
          | ID "[" expr "]" "=" expr ";"
si        = "si" "(" expr ")" bloque [ "sino" bloque ]
mientras  = "mientras" "(" expr ")" bloque
para      = "para" "(" [ "ent" ] ID "=" expr ";" ID "hasta" expr ";" "paso" ENTERO ")" bloque
escribir  = "escribir" "(" ( expr | CADENA ) ")" ";"
bloque    = "{" { sentencia } "}"

expr        = comparacion
comparacion = suma [ ("=="|"!="|"<"|"<="|">"|">=") suma ]
suma        = termino { ("+"|"-") termino }
termino     = unario  { ("*"|"/"|"%") unario }
unario      = ("-"|"!") unario | primario
primario    = ENTERO | REAL | BOOL | ID | ID "[" expr "]"
            | "(" expr ")" | "leer" "(" ")"
```

Reglas semánticas: si algún operando de una operación es `real`, se promueve el
otro con `ITOF` y se usan las instrucciones FPU; una variable `real` inicializada
con un entero también se promueve. El resultado de toda expresión queda en
**R15 (ACC)**; los temporales usan R11/R12 para no tocar SP (R13) ni LR (R14).

Lo que **no** genera código todavía (sí lo reconoce el léxico): `tda`, matrices,
`funcion`/`retornar`, cadenas en expresiones. Sería el siguiente incremento.

### i. Vocabulario completo

- **Palabras reservadas:** `programa`, `var`, `ent`, `real`, `bool`, `car`,
  `cadena`, `arreglo`, `matriz`, `de`, `tda`, `fin`, `si`, `sino`, `mientras`,
  `para`, `hasta`, `paso`, `funcion`, `retornar`, `romper`, `continuar`,
  `leer`, `escribir`, `verdadero`, `falso`.
- **Operadores:** `+ - * / %` (aritméticos), `== != < <= > >=` (relacionales),
  `&& || !` (lógicos), `=` (asignación), `+= -= *= /=` (asignación compuesta),
  `++ --` (incremento/decremento).
- **Delimitadores:** `( ) [ ] { } , ; : .`
- **Literales:** enteros (decimal/hex), reales (punto flotante con exponente),
  cadena `"…"`, carácter `'…'`, booleanos.

### ii. Categorías gramaticales (tipos de token)

| Categoría | Descripción |
|-----------|-------------|
| `PALABRA_CLAVE` | palabra reservada (subtipo: `tipo`, `seleccion`, `iteracion`, …) |
| `IDENTIFICADOR` | nombre de variable, función, tipo o campo |
| `LIT_ENTERO` | literal entero (`dec` o `hex`) |
| `LIT_REAL` | literal de punto flotante |
| `LIT_CADENA` / `LIT_CARACTER` / `LIT_BOOL` | literales de cadena, carácter y booleano |
| `OPERADOR` | subtipos: aritmético, relacional, lógico, asignación, … |
| `DELIMITADOR` | paréntesis, corchetes, llaves, separadores |

### iii. Patrones (expresiones y definiciones regulares)

```
DIGITO   [0-9]
LETRA    [A-Za-z_]
ALFANUM  [A-Za-z0-9_]
HEX      0[xX][0-9A-Fa-f]+
ENTERO   {DIGITO}+
EXP      [eE][+-]?{DIGITO}+
REAL     ({DIGITO}+\.{DIGITO}+{EXP}?) | ({DIGITO}+{EXP}) | (\.{DIGITO}+{EXP}?)
ID       {LETRA}{ALFANUM}*
CADENA   \"([^\"\\\n]|\\.)*\"
CARACTER \'([^\'\\\n]|\\.)\'
```

Los literales `REAL` se reconocen **antes** que `ENTERO`, y las palabras
reservadas antes que `ID`, respetando la regla de precedencia de FLEX.

---

## Fase B — Ensamblador

Traduce el lenguaje ensamblador de Spry 1.0 (42 instrucciones + `NOP`, en 6
formatos de longitud variable) a un objeto relocalizable en dos pasadas
(símbolos/offsets, luego codificación). Reconoce etiquetas, registros `$rN`,
inmediatos `#valor` y direcciones `0x…`.

```bash
./03-ensamblador/ensamblador programa.asm -o programa.obj -n nombre_modulo
```

La tabla de opcodes y formatos es compartida en [`include/isa.h`](include/isa.h).
El empaquetado coloca el opcode en los 16 bits más significativos del contenedor
de bytes de cada instrucción (ver `include/formatos.md`).

### Extensión FPU

Para la aritmética de punto flotante se añaden opcodes en el rango reservado
`0x006x`, que interpretan los registros como `double` IEEE-754:
`FADD FSUB FMUL FDIV ITOF FTOI FCMP FLDI`. `FLDI $rd, #inm` carga `inm/1000.0`.

---

## Fase C — Enlazador-Cargador

Implementa la sección 7 de la Guía Técnica:

1. **Validación de límites:** `D_base + N ≤ 4096`.
2. **Transferencia física** del código a RAM desde `D_base`.
3. **Relocalización:** `Dir_física = (Dir_relativa + D_base) mod 4096` sobre los
   campos de dirección de los Formatos 5 (memoria) y 6 (saltos).
5. **Arranque:** `PC ← D_base + Offset_PC`.

```bash
./04-enlazador/enlazador programa.obj -o programa.img -b 0x200
```

---

## Fase E — Emulador

Emula el computador Spry 1.0: RAM de 4 KB, banco de 16 registros (R13=SP,
R14=LR, R15=ACC), registro de banderas `FR` (Z N C V I), la ALU (entera y de
punto flotante) y el ciclo **Fetch-Decode-Execute** de la Unidad de Control.
Decodifica los 6 formatos de longitud variable, imprime mensajes por etapa y
muestra el estado final (registros, banderas y memoria observada).

```bash
./05-emulador/emulador programa.img            # traza completa
./05-emulador/emulador programa.img -q         # solo resultado
```
