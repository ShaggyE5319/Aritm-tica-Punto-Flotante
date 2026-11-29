# Acciones semánticas y generación de código — compilador SpryC (Fase 2)

Parte 5 del Taller 2. Describe **qué acción semántica se ejecuta en cada
producción de la gramática** (`SPRY.ebnf`) y **qué código ensamblador de Spry 1.0
se genera para cada construcción**. Los fragmentos de ensamblador de este
documento están copiados de la salida real del compilador.

```
programa.spry
   │  léxico (FLEX)  comp2_lexer.l         → tokens
   │  sintáctico (Bison) comp2_parser.y    → acciones semánticas que construyen el AST
   │  semántico      semantica.cpp         → tabla de símbolos + tipos anotados en el AST
   │  generación     codegen.cpp           → programa.asm
   ▼
 preprocesador → ensamblador → enlazador-cargador → emulador      (resultado en pantalla)
```

Cada etapa tiene una única responsabilidad: el parser no genera código y el
generador no vuelve a validar tipos (confía en las anotaciones del AST).

---

## 1. Acciones semánticas del analizador sintáctico (`comp2_parser.y`)

Cada regla de Bison tiene una acción `{ ... }` que, al reducirse la producción,
construye un nodo del AST (`ast.h`). El valor semántico de casi todos los no
terminales es un `Nodo*`; los de `tipo` son un `TipoInfo {tipo, nombre}`.

| Producción (EBNF) | Acción semántica | Nodo del AST |
|---|---|---|
| `Unidad ::= DeclaracionGlobal* "programa" ID ";" BloquePrograma` | Antepone las declaraciones globales al cuerpo del programa y fija `g_raiz` | `N_PROGRAMA` → `N_BLOQUE` (con `sval` = nombre del programa) |
| `Tipo ::= "entero" \| "decimal" \| … \| Identificador` | Devuelve el `TipoDato`; si es un identificador conserva **el nombre del TDA** | valor `TipoInfo{t, n}` |
| `DeclaracionVariable ::= Tipo ID DimensionTipo? ("=" Expr)? ";"` | Crea la declaración; hijos: `[0]` dimensiones (lista, vacía si es escalar), `[1]` inicializador opcional | `N_DECL_VAR` |
| `DeclaracionConstante` | Declaración con su valor | `N_DECL_CONST` |
| `DeclaracionArreglo` / `DeclaracionMatriz` | Tamaño(s) como hijos; guarda tipo y nombre del tipo de elemento | `N_DECL_ARR` / `N_DECL_MAT` |
| `DeclaracionTDA ::= "tda" ID "{" CampoTDA+ "}" ";"` | Une los campos como hijos | `N_DECL_TDA` → `N_CAMPO_TDA`* (`[0]` dimensiones, `[1]` valor por defecto) |
| `DeclaracionFuncion` / `DeclaracionProcedimiento` | Guarda nombre, tipo de retorno (void si no lo hay), lista de parámetros y cuerpo | `N_DECL_FUNC` / `N_DECL_PROC` → `N_PARAM`* |
| `SentenciaAsignacion ::= Destino OpAsig Expr ";"` | Guarda el operador (`=`, `+=`, …) en `sval`; hijos: destino y valor | `N_ASIGN` |
| `SentenciaSi` (con `sino` y `sino si`) | Hijos: condición, bloque, [bloque \| otro `si`] | `N_SI` |
| `SentenciaMientras` / `SentenciaRepetir` | Condición y cuerpo (en `repetir` el cuerpo va primero) | `N_MIENTRAS` / `N_REPETIR` |
| `SentenciaDesde ::= "desde" ID "=" e "hasta" e ("paso" e)? Bloque` | Hijos `[inicio, hasta, paso, cuerpo]`; si no hay `paso` **inserta el literal 1** | `N_DESDE` |
| `SentenciaSegun` | Hijos: expresión, un hijo por `caso` (lista marcada `"caso"`), y el `predeterminado` (marcado `"pred"`) | `N_SEGUN` |
| `SentenciaRetorno`, `SentenciaRomper` | Con o sin valor | `N_RETORNAR`, `N_ROMPER` |
| `SentenciaEntrada` / `SentenciaSalida` | Acumulan la lista de destinos / expresiones | `N_LEER` / `N_MOSTRAR` |
| `SentenciaMemoria` (`leer x desde {a}`, `escribir e hacia {a}`) | Variable o valor y dirección | `N_LEER_MEM` / `N_ESCRIBIR_MEM` |
| `Expresion` en cada nivel de precedencia (`\|\|`, `&&`, `==`, `<`, `<<`, `+`, `*`, …) | `nodo_binop(op, izq, der)`: **la precedencia y la asociatividad por la izquierda quedan codificadas en la forma del árbol** | `N_BINOP` |
| `ExpresionUnaria` (`+ - ! ~`) | `nodo_unop(op, e)` | `N_UNOP` |
| `ExpresionTernaria` | Condición, rama verdadera, rama falsa | `N_TERNARIO` |
| `Postfijo` (`[e]`, `.campo`, `++`, `--`, `(args)`) | Envuelve la expresión base: índice, acceso a campo, post-incremento, llamada | `N_INDICE`, `N_CAMPO`, `N_POSTINC/DEC`, `N_LLAMADA` |
| `Constructor ::= "nuevo" ID ("(" args ")")?` | Nombre del TDA y argumentos | `N_NUEVO` |
| `Literal` | Valor ya convertido por el léxico (entero, hex, real, booleano, carácter, cadena) | `N_LIT_*` |

Los nodos que pueden originar un error llevan su número de línea (`linea`) para
que los mensajes digan dónde ocurrió.

---

## 2. Acciones del análisis semántico (`semantica.cpp`)

Recorre el AST una vez, con una **pila de ámbitos** (`TablaSimbolos`). Dos
pasadas: primero se registran los TDA y las **firmas** de las funciones globales
(para permitir recursión mutua), después se analizan los cuerpos.

Atributos de cada `Simbolo` (`simbolos.h`): `nombre`, `tipo`, `clase`,
`tipo_nombre`, `longitud`, `filas/columnas`, `etiqueta`, `linea_declaracion`,
`nivel_ambito`, `parametros` (nombre y tipo de cada parámetro) y `campos` (mapa de
campos de un TDA, más su orden de declaración).

**Anotación de tipos.** `tipo_expr(n)` calcula el tipo de cada expresión y lo
escribe en `Nodo::tipo` (y el nombre del TDA en `Nodo::tipo_nombre`). El
generador usa esa anotación para elegir entre aritmética entera y de punto
flotante.

| Regla de tipado | Resultado |
|---|---|
| `+ - * /` | `decimal` si algún operando es `decimal`, si no `entero` |
| `% << >>` | `entero` |
| `== != < <= > >= && \|\| !` | `logico` |
| `x.campo` | el tipo declarado del campo en el TDA de `x` |
| `a[i]`, `m[i][j]` | el tipo de los elementos de `a` / `m` |
| `f(args)` | el tipo de retorno declarado de `f` |

**Comprobaciones** (cada una produce un mensaje `[SEMANTICO] error (linea N): …`):

- identificador / función / tipo TDA no declarado; redeclaración en el mismo ámbito;
- asignar un `decimal` a un destino `entero` (también al inicializar y al retornar);
- llamada: número de argumentos, y `decimal` pasado a un parámetro `entero`;
- `x.campo`: que `x` sea un TDA y que el campo exista; campo duplicado en un TDA;
- `nuevo T(...)`: que `T` exista y no haya más argumentos que campos;
- asignar TDA solo entre el mismo TDA; `nuevo` solo hacia una variable TDA;
- no modificar una constante (asignación, compuesta, `++/--`, `leer`);
- funciones: máximo **8 parámetros**, sin parámetros ni retorno de tipo TDA, arreglo o matriz;
- `desde`: la variable de control, el inicio, el límite y el paso deben ser **enteros**
  (el ciclo compara y suma con aritmética entera; con un decimal daría basura);
- un TDA no puede contenerse a sí mismo, ni directa ni indirectamente.

Cada bloque `{ }` abre un ámbito nuevo y lo cierra al salir; el generador de
código hace exactamente lo mismo.

---

## 3. Generación de código (`codegen.cpp`)

### 3.1 Convenciones

| Elemento | Convención |
|---|---|
| Resultado de una expresión | **R15 (ACC)** |
| Temporales | R11, R12 (y R10 en `++/--`); R13 = SP y R14 = LR no se tocan salvo por `PUSH/POP/CALL/RET` |
| Argumentos al entrar en una función | R1 … R8 (solo durante el prólogo) |
| Variables, arreglos, matrices, TDA | RAM, palabras de 64 bits, accedidas **por etiqueta** (`LOAD/STORE/LEA`) para que el enlazador las relocalice |
| Decimales | IEEE-754 de 64 bits con instrucciones FPU (`FADD FSUB FMUL FDIV FCMP ITOF`); un entero se promueve con `ITOF` cuando el otro operando es real |
| Constantes enteras | `LDI` si caben en 0…65535 (el inmediato es de 16 bits **sin signo**); si no, se guardan en la zona de datos y se cargan con `LOAD` |
| Constantes decimales | siempre en la zona de datos (`.word` con el patrón IEEE-754) y `LOAD` |
| Salida | `OUT R15, #0` (entero) / `OUT R15, #1` (real) según el tipo anotado |

El ISA **no tiene direccionamiento base + desplazamiento**: solo `LOAD/STORE`
por etiqueta y `LOADA/STORER` por dirección en un registro. De ahí que todo valor
asignable se resuelva calculando su **dirección** en R15 (`gen_addr`).

### 3.2 Plantillas por construcción

**Operación binaria** `a + b` — el operando izquierdo se guarda en la pila mientras
se evalúa el derecho (así una llamada dentro del derecho no lo destruye):

```
        <a>                  ; → R15
        PUSH $r15
        <b>                  ; → R15
        MOV $r12, $r15
        POP $r11
        ADD $r15,$r11,$r12   ; FADD si algún operando es decimal
```

**Comparación** (`a > b`) → 0/1. `CMP`/`FCMP` fijan Z y N; `JL`, `JG`, `JZ`, `JNZ` deciden;
`<=` y `>=` se obtienen invirtiendo `>` y `<`. Con decimales se usa `FCMP`, escrito con **tres
operandos** (`FCMP $r0, $r11, $r12`; `$r0` es el `rd`, que `FCMP` no usa): el ensamblador solo
trata `CMP` y `TEST` como instrucciones de dos fuentes, y la forma de dos operandos
(`FCMP $r11, $r12`) se codifica como si comparara R12 contra R0.

```
        CMP $r11, $r12
        JG L_cmp_t_8
        LDI $r15, #0
        JMP L_cmp_x_9
L_cmp_t_8:
        LDI $r15, #1
L_cmp_x_9:
```

**Cortocircuito** `&&` / `||`: si el primer operando decide el resultado, el segundo
no se evalúa.

**`si` / `sino`**: se evalúa la condición, `CMP` con 0, `JZ` al `sino` (o al final).
**`mientras`**: etiqueta de inicio, condición, `JZ` a la salida, cuerpo, `JMP` al inicio.
**`repetir … mientras (c)`**: cuerpo, condición, `JNZ` al inicio.
**`romper`**: `JMP` a la etiqueta de salida del ciclo (o `segun`) más interno.

**`desde i = a hasta b paso p`**: el sentido de la comparación depende del **signo
del paso**. Si es un literal se decide al compilar (`JG` para paso ≥ 0, `JL` para paso < 0);
si es una expresión, se decide en cada vuelta:

```
L_ds_7:
        <p>                  ; paso → R15
        LDI $r11,#0
        CMP $r15,$r11
        JL L_ds_neg_9        ; paso < 0
        <i> <b> CMP          ; paso ≥ 0: salir si i > b
        JG L_ds_x_8
        JMP L_ds_cuerpo_10
L_ds_neg_9:
        <i> <b> CMP          ; paso < 0: salir si i < b
        JL L_ds_x_8
L_ds_cuerpo_10:
        ...cuerpo...   i = i + p   JMP L_ds_7
```

**`segun`**: el valor se guarda en una posición temporal **propia de esa sentencia**
(`seg_tmp_N`); cada `caso` compara y salta al siguiente si no coincide; al terminar el
cuerpo de un caso se salta al final (no hay "caída" al caso siguiente).

**Asignación.** Un destino escalar simple usa `STORE` directo. Cualquier otro
(`a[i]`, `m[i][j]`, `p.x`, …) calcula primero su dirección:

```
        <dirección del destino>   ; → R15
        PUSH $r15
        <valor>                   ; → R15 (ITOF si el destino es decimal)
        POP  $r11
        STORER $r15, $r11
```

**Asignación compuesta** (`a[2] += 10`): lee el valor actual, opera y lo vuelve a escribir
(`LOADA` → operación → `STORER`). Para `x op= v` sobre una variable simple es
`LOAD`/`STORE`.

**Arreglos y matrices.** `gen_addr` indexa una dimensión a la vez:
`dirección = base + índice × (tamaño del elemento × dimensiones restantes) × 8`.
Con eso una matriz `m[i][j]` es `base + (i·columnas + j)·8`, y los campos que son
arreglos o matrices dentro de un TDA (`p.notas[i]`, `p.m[i][j]`) usan el mismo
mecanismo.

**`x++` / `x--`**: devuelve el valor **anterior** (postfijo) y guarda el nuevo; también
sobre elementos (`a[1]++`) y decimales (`FLDI $r10,#1000` = 1.0).

### 3.3 Funciones, llamadas y recursión

Convenio de llamada:

1. El llamador evalúa los argumentos de izquierda a derecha, los **promueve a decimal**
   si el parámetro lo es, y los apila con `PUSH`.
2. `CALL func_X` deja la dirección de retorno en R14 (LR).
3. La función saca sus argumentos de la pila (en orden inverso, a R1…Rn).
4. El valor de retorno queda en R15.

Como los parámetros y las variables locales escalares son posiciones fijas de RAM,
**cada activación guarda en la pila los valores que tenían al entrar y los restaura al
salir**. Eso es lo que hace posible la recursión sin direccionamiento relativo:

```
func_fact:
        POP $r1                 ; argumento n
        LOAD $r11, var_n_0      ; ┐ guarda el n de la activación anterior
        PUSH $r11               ; ┘
        LOAD $r11, lr_fact      ; ┐ y su dirección de retorno
        PUSH $r11               ; ┘
        STORE $r1, var_n_0      ; n pasa a ser el argumento recibido
        STORE $r14, lr_fact     ; guarda el LR de esta activación
        ...cuerpo...            ; 'retornar e' = evaluar e → R15 y  JMP fin_fact
fin_fact:
        LOAD $r14, lr_fact      ; LR de ESTA activación
        POP $r11                ; ┐ restaura lr_fact
        STORE $r11, lr_fact     ; ┘
        POP $r11                ; ┐ restaura n
        STORE $r11, var_n_0     ; ┘
        RET                     ; R15 sigue conteniendo el valor de retorno
```

`retornar` **nunca emite `RET` suelto**: siempre salta al epilogo, que restaura LR y las
posiciones. En el programa principal `retornar` emite `HLT`.

### 3.4 TDA

Un TDA ocupa palabras consecutivas de 64 bits, un campo tras otro en orden de
declaración (un campo arreglo/matriz ocupa todas sus palabras; un campo de otro TDA
ocupa el tamaño de ese TDA). Para `tda Punto { decimal x; decimal y; entero id; }`:

| campo | offset |
|---|---|
| `x` | 0 |
| `y` | 8 |
| `id` | 16 |

La dirección de `p.y` es `LEA p` + `ADDI #8`, calculada al compilar:

```
        LEA  $r15, var_p_1   ; &p
        ADDI $r15, #8        ; campo y
```

- **Declarar** `Punto p;` reserva el bloque (`.space 3`) y, cada vez que se ejecuta la
  declaración, aplica los **valores por defecto** de los campos (también los de TDA anidados).
- **`nuevo Punto(1.0, 2.0, 7)`**: como no hay *heap*, los argumentos se guardan por orden de
  campo directamente en el bloque de la variable destino. Solo es válido como inicializador
  o como lado derecho de una asignación a un TDA.
- **`q = p`** copia el bloque palabra a palabra (`LOADA` / `STORER`).
- Soporta TDA anidados (`a.nacimiento.dia`), arreglos de TDA (`gente[1].id`) y campos
  arreglo/matriz.

### 3.5 Entrada/salida

`mostrar e1, e2;` emite `OUT` por cada expresión (puerto 0 entero, puerto 1 real).
`leer x;` emite `IN` (el emulador lee un entero); si `x` es decimal el valor leído se
convierte con `ITOF`.

### 3.6 Datos globales

Las funciones se generan **antes** que el cuerpo del programa, así que las variables,
constantes, arreglos, matrices y TDA globales se **declaran y reservan antes de generar
las funciones**; su código de inicialización (`STORE`) se emite después, en su sitio, dentro
del programa principal. Sin esto una función no podía ver las globales.

---

## 4. Traza completa: Euclides

Fuente (`ejemplos/euclides.spry`):

```
programa Euclides;
inicio
    entero a = 48;
    entero b = 36;
    mientras (a != b) {
        si (a > b) { a = a - b; } sino { b = b - a; }
    }
    mostrar a;
fin Euclides;
```

**AST** construido por las acciones del parser:

```
N_PROGRAMA
└─ N_BLOQUE  (sval = "Euclides")
   ├─ N_DECL_VAR a  [ N_LISTA(), N_LIT_ENT 48 ]
   ├─ N_DECL_VAR b  [ N_LISTA(), N_LIT_ENT 36 ]
   ├─ N_MIENTRAS
   │   ├─ N_BINOP "!="  [ N_ID a, N_ID b ]
   │   └─ N_BLOQUE
   │       └─ N_SI
   │           ├─ N_BINOP ">"  [ N_ID a, N_ID b ]
   │           ├─ N_BLOQUE [ N_ASIGN "=" [ N_ID a, N_BINOP "-" [a, b] ] ]
   │           └─ N_BLOQUE [ N_ASIGN "=" [ N_ID b, N_BINOP "-" [b, a] ] ]
   └─ N_MOSTRAR [ N_ID a ]
```

**Análisis semántico:** `a` y `b` quedan en la tabla de símbolos como `C_VARIABLE`
de tipo `entero`; todas las expresiones se anotan `entero` o `logico`.

**Código generado** (resumen; `make` + `./spry.sh ejemplos/euclides.spry` muestra el completo):

```
main_inicio:
        LDI $r15, #48
        STORE $r15, var_a_0        ; a = 48
        LDI $r15, #36
        STORE $r15, var_b_1        ; b = 36
L_wh_2:                            ; mientras (a != b)
        <a != b → R15>  CMP  JZ L_wh_x_3
        <a > b → R15>   CMP  JZ L_si_e_6
        LOAD a ; PUSH ; LOAD b ; ... SUB $r15,$r11,$r12 ; STORE $r15, var_a_0
        JMP L_si_x_7
L_si_e_6:
        ... SUB $r15,$r11,$r12 ; STORE $r15, var_b_1
L_si_x_7:
        JMP L_wh_2
L_wh_x_3:
        LOAD $r15, var_a_0
        OUT $r15, #0               ; mostrar a
        HLT
```

**Ejecución** (`./spry.sh ejemplos/euclides.spry -b 0x200 -q`): `[OUT] (entero) 12`.
La traza de valores es la de `PRUEBAS.md` (a=48,b=36 → a=12 → b=24 → b=12 → fin).

---

## 5. Limitaciones conocidas

| Tema | Límite |
|---|---|
| Recursión | ~120 niveles para una función de un parámetro (la pila de 4 KB choca con el código; **falla sin salida**, no con un error). Cada nivel consume 8 bytes por cada posición salvada más los temporales de la expresión. |
| Variables locales de una función | Solo los **escalares** y parámetros se salvan entre activaciones; arreglos, matrices y TDA locales son compartidos por todas las activaciones. |
| Parámetros | Máximo 8; no se admiten parámetros ni retorno de tipo TDA, arreglo o matriz (error semántico explícito). |
| `mostrar` | Solo enteros, lógicos y decimales: el emulador solo tiene los puertos 0 y 1. Una cadena compila con un **aviso** y se evalúa como 0; los caracteres se muestran como su código. |
| Inicializadores de arreglo (`= {1, 2, 3}`) | No soportados: el parser toma `{expr}` como una dirección de memoria. |
| `leer` | El emulador lee un entero; hacia un `decimal` se convierte con `ITOF`. |
| `nuevo` | No hay *heap*: solo construye sobre una variable TDA. Si sus argumentos leen la propia variable destino (`p = nuevo Punto(p.y, p.x)`) ven valores ya modificados. |
| Valores por defecto de campos | No se aplican a los elementos de un arreglo de TDA. |
| `desde` | La variable de control es entera; si el paso es una expresión se evalúa dos veces por vuelta. |
| Tamaño del programa | Código + datos deben caber en la RAM de 4 KB junto con la pila (con base `0x200`, unos 3.5 KB). Una sentencia simple como `mostrar a + b * 2;` ocupa unos 48 bytes, o sea unas 70 sentencias; si no cabe, el enlazador lo informa (`el modulo no cabe en RAM`). |
| `romper` | Fuera de un ciclo o `segun` se ignora sin avisar. |
| `segun` | No hay "caída" entre casos: cada caso termina saltando al final. |
| Gramática | Bison informa 14 conflictos *shift/reduce* en `comp2_parser.y` (ya estaban en el parser base). `%error-verbose` reemplaza a `%define parse.error verbose` para compilar con el Bison 2.3 de macOS; en Bison 3.x solo da un aviso de obsoleto. |
| Ensamblador (fuera de esta parte) | (1) `FCMP` con dos operandos se codifica mal (ver 3.2); el generador lo evita con tres operandos, pero conviene corregir `ensamblador.l` agregando `0x0067` junto a `CMP`/`TEST`. (2) Con programas de miles de instrucciones (unas 600 sentencias) el ensamblador se cae con *Bus error*; con tamaños que caben en la RAM funciona. |

---

## 6. Cómo probar

```bash
make                       # compila todo (requiere flex, bison, g++, make)
make tests                 # 29 pruebas: 20 programas con salida esperada + 9 negativos
make bateria               # 46 casos (30 programas y 16 errores) con resultados calculados en Python
tests/run.sh factorial_rec # una sola
./spry.sh ejemplos/tda_avanzado.spry -b 0x200 -q   # compilar y ejecutar un programa
./02-compilador/fase2/spryc ejemplos/euclides.spry -o euclides.asm   # solo el compilador
```

Los programas de `ejemplos/` con un `.esperado` se ejecutan y se compara cada línea
`[OUT]`; los de `ejemplos/negativos/` deben **fallar** con el mensaje de su `.error` y
sin dejar un `.asm`.

| Prueba | Qué ejercita |
|---|---|
| `euclides`, `estadistica`, `matriz`, `potencia`, `circulo` | Las 5 pruebas originales (`PRUEBAS.md`) |
| `factorial_rec`, `fib_rec`, `euclides_rec`, `recursion_profundidad` | Recursión simple, binaria, con módulo y a 100 niveles |
| `compuestos_arreglo` | `+= -= *= /= %=` y `++` sobre elementos de arreglo y matriz |
| `desde_descendente` | `desde` con paso negativo, mayor que 1 y en una variable |
| `segun_multi` | `segun` anidado y en más de un ámbito |
| `llamada_decimal` | Promoción entero → decimal en argumentos y en `retornar` |
| `literales_grandes` | Constantes enteras fuera del inmediato de 16 bits |
| `comparaciones_decimales`, `comparaciones_mixtas` | Los 6 operadores de comparación con decimales (negativos incluidos) y mezclando entero y decimal |
| `globales_en_funciones` | Variables, constantes y arreglos globales usados desde funciones y procedimientos |
| `segun_expresiones` | `segun` con expresiones aritméticas como valor de `caso` |
| `tda_punto`, `tda_avanzado` | TDA: campos, `nuevo`, copia, anidados, arreglos de TDA, valores por defecto |
| `negativos/*` | `tda_parametro`, `mas_de_8_parametros`, `campo_inexistente`, `args_incorrectos`, `modificar_constante`, `nuevo_suelto`, `tda_incompatible`, `tda_ciclico`, `desde_decimal` |

`tests/bateria.py` (`make bateria`) agrega 30 programas de uso normal —recursión mutua,
Ackermann, Torres de Hanoi, ordenamiento burbuja, producto de matrices, raíz por Newton,
estadística con decimales, Collatz y primos, `leer` por entrada estándar, TDA anidados y
arreglos de TDA— y 16 programas con errores que el compilador debe rechazar. Sus resultados
esperados se calculan en Python, no se copian de la salida del compilador.
