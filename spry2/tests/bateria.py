#!/usr/bin/env python3
"""Bateria de verificacion del compilador SpryC (Fase 2).

Programas de uso "normal" (recursion, algoritmos clasicos, TDA, E/S, errores)
cuyos resultados esperados se CALCULAN aqui en Python: no se copian de la salida
del compilador, asi que sirven para detectar errores del propio compilador.

Uso (desde spry2/, despues de `make`):
    python3 tests/bateria.py                # todas
    python3 tests/bateria.py burbuja matmul # solo algunas, por nombre
"""
import os, re, shutil, subprocess, sys, tempfile

RAIZ = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
_args = sys.argv[1:]
if _args and os.path.isdir(_args[0]):
    RAIZ = os.path.abspath(_args.pop(0))
FILTRO = set(_args)
SPRY = os.path.join(RAIZ, "spry.sh")
SPRYC = os.path.join(RAIZ, "02-compilador/fase2/spryc")
TMP = tempfile.mkdtemp(prefix="verif_")

def E(*vs):  return ["(entero) %d" % v for v in vs]
def R(*vs):  return ["(real) %g" % v for v in vs]

TESTS = []   # (nombre, fuente, esperado, stdin)
def T(nombre, fuente, esperado, stdin=None):
    TESTS.append((nombre, fuente, esperado, stdin))

# ---------------------------------------------------------------- ambitos
T("ambitos_bloques", """
programa Ambitos;
inicio
    entero x = 100;
    si (verdadero) { entero t = 1; mostrar t; }
    si (verdadero) { entero t = 2; mostrar t; }
    si (verdadero) { entero x = 7; mostrar x; }
    mostrar x;
    mientras (x > 98) { entero k = x; mostrar k; x = x - 1; }
    mostrar x;
fin Ambitos;
""", E(1, 2, 7, 100, 100, 99, 98))

# ---------------------------------------------------------------- recursion
T("recursion_mutua", """
funcion esPar(entero n) : entero {
    si (n == 0) { retornar 1; }
    retornar esImpar(n - 1);
}
funcion esImpar(entero n) : entero {
    si (n == 0) { retornar 0; }
    retornar esPar(n - 1);
}
programa Mutua;
inicio
    mostrar esPar(10);
    mostrar esImpar(10);
    mostrar esPar(7);
    mostrar esImpar(7);
fin Mutua;
""", E(1, 0, 0, 1))

def ack(m, n):
    if m == 0: return n + 1
    if n == 0: return ack(m - 1, 1)
    return ack(m - 1, ack(m, n - 1))
T("ackermann", """
funcion ack(entero m, entero n) : entero {
    si (m == 0) { retornar n + 1; }
    si (n == 0) { retornar ack(m - 1, 1); }
    retornar ack(m - 1, ack(m, n - 1));
}
programa Ack;
inicio
    mostrar ack(2, 3);
    mostrar ack(3, 2);
    mostrar ack(3, 3);
fin Ack;
""", E(ack(2, 3), ack(3, 2), ack(3, 3)))

T("hanoi_procedimiento_global", """
entero movs = 0;
procedimiento hanoi(entero n, entero a, entero b, entero c) {
    si (n == 0) { retornar; }
    hanoi(n - 1, a, c, b);
    movs++;
    hanoi(n - 1, c, b, a);
}
programa Hanoi;
inicio
    hanoi(3, 1, 2, 3);
    mostrar movs;
    movs = 0;
    hanoi(6, 1, 2, 3);
    mostrar movs;
fin Hanoi;
""", E(2**3 - 1, 2**6 - 1))

T("locales_se_conservan_en_recursion", """
funcion f2(entero n) : entero {
    entero r = n * 2;
    si (n <= 0) { retornar 0; }
    entero s = f2(n - 1);
    retornar r + s;
}
funcion arbol(entero n) : entero {
    si (n == 0) { retornar 1; }
    entero total = 1;
    entero i;
    desde i = 1 hasta 3 { total += arbol(n - 1); }
    retornar total;
}
funcion suma_pares(entero n) : entero {
    entero total = 0;
    desde j = 1 hasta n { total += j; }
    si (n > 1) { total += suma_pares(n - 1); }
    retornar total;
}
programa Locales;
inicio
    mostrar f2(4);
    mostrar arbol(3);
    mostrar suma_pares(4);
fin Locales;
""", E(sum(2 * k for k in range(0, 5)), sum(3 ** k for k in range(0, 4)),
       sum(k * (k + 1) // 2 for k in range(1, 5))))

def pot(b, e):
    if e == 0: return 1.0
    m = pot(b, e // 2)
    return m * m if e % 2 == 0 else m * m * b
T("recursion_decimal", """
funcion pot(decimal b, entero e) : decimal {
    si (e == 0) { retornar 1.0; }
    decimal m = pot(b, e / 2);
    si (e % 2 == 0) { retornar m * m; }
    retornar m * m * b;
}
programa Pot;
inicio
    mostrar pot(2.0, 10);
    mostrar pot(1.5, 5);
    mostrar pot(3, 3);
fin Pot;
""", R(pot(2.0, 10), pot(1.5, 5), pot(3, 3)))

# ---------------------------------------------------------------- globales
T("globales_en_funciones", """
entero contador = 10;
constante decimal PI = 3.14159;
decimal acum = 0.0;
funcion incrementa(entero d) : entero {
    contador += d;
    retornar contador;
}
procedimiento suma_area(decimal r) {
    acum += PI * r * r;
}
programa G;
inicio
    mostrar incrementa(5);
    mostrar incrementa(7);
    mostrar contador;
    suma_area(2.0);
    suma_area(1.0);
    mostrar acum;
fin G;
""", E(15, 22, 22) + R(3.14159 * 4 + 3.14159))

T("global_arreglo_en_funcion", """
arreglo tabla[5] de entero;
procedimiento llenar(entero n) {
    entero i;
    desde i = 0 hasta n - 1 { tabla[i] = i * i; }
}
funcion suma(entero n) : entero {
    entero s = 0;
    entero i;
    desde i = 0 hasta n - 1 { s += tabla[i]; }
    retornar s;
}
programa GA;
inicio
    llenar(5);
    mostrar suma(5);
    mostrar tabla[3];
fin GA;
""", E(sum(i * i for i in range(5)), 9))

T("llamadas_anidadas", """
funcion g(entero x) : entero { retornar x * 10; }
funcion f(entero a, entero b) : entero { retornar a - b; }
programa Anid;
inicio
    mostrar f(g(1), g(2));
    mostrar f(g(g(1)), 3);
    mostrar g(f(5, 2)) + g(1);
fin Anid;
""", E(10 - 20, 100 - 3, 30 + 10))

T("cortocircuito", """
entero cnt = 0;
funcion tocar() : logico { cnt++; retornar verdadero; }
programa SC;
inicio
    logico r;
    r = falso && tocar();
    r = verdadero || tocar();
    mostrar cnt;
    r = verdadero && tocar();
    r = falso || tocar();
    mostrar cnt;
    mostrar r;
fin SC;
""", E(0, 2, 1))

# ---------------------------------------------------------------- algoritmos
T("burbuja", """
programa Burbuja;
inicio
    arreglo v[8] de entero;
    entero i; entero j; entero t;
    v[0] = 5; v[1] = 2; v[2] = 9; v[3] = 1; v[4] = 7; v[5] = 3; v[6] = 8; v[7] = 4;
    desde i = 0 hasta 6 {
        desde j = 0 hasta 6 - i {
            si (v[j] > v[j + 1]) { t = v[j]; v[j] = v[j + 1]; v[j + 1] = t; }
        }
    }
    desde i = 0 hasta 7 { mostrar v[i]; }
fin Burbuja;
""", E(*sorted([5, 2, 9, 1, 7, 3, 8, 4])))

A = [[i * 3 + j + 1 for j in range(3)] for i in range(3)]
B = [[1, 0, 2], [0, 1, 0], [3, 0, 1]]
C = [[sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
T("matmul", """
programa MatMul;
inicio
    matriz a[3, 3] de entero;
    matriz b[3, 3] de entero;
    matriz c[3, 3] de entero;
    entero i; entero j; entero k;
    desde i = 0 hasta 2 { desde j = 0 hasta 2 { a[i][j] = i * 3 + j + 1; } }
    b[0][0] = 1; b[0][2] = 2; b[1][1] = 1; b[2][0] = 3; b[2][2] = 1;
    desde i = 0 hasta 2 {
        desde j = 0 hasta 2 {
            c[i][j] = 0;
            desde k = 0 hasta 2 { c[i][j] += a[i][k] * b[k][j]; }
        }
    }
    desde i = 0 hasta 2 { desde j = 0 hasta 2 { mostrar c[i][j]; } }
fin MatMul;
""", E(*[C[i][j] for i in range(3) for j in range(3)]))

x = 2.0
for _ in range(6): x = (x + 2.0 / x) / 2.0
T("newton_raiz", """
programa Newton;
inicio
    decimal x = 2.0;
    decimal n = 2.0;
    entero k;
    desde k = 1 hasta 6 { x = (x + n / x) / 2.0; }
    mostrar x;
fin Newton;
""", R(x))

datos = [2, 4, 4, 4, 5, 5, 7, 9]
media = sum(datos) / 8.0
var = sum((d - media) ** 2 for d in datos) / 8.0
T("estadistica_decimal", """
programa Est;
inicio
    arreglo d[8] de decimal;
    entero i;
    decimal s = 0.0;
    decimal m;
    decimal v = 0.0;
    d[0] = 2; d[1] = 4; d[2] = 4; d[3] = 4; d[4] = 5; d[5] = 5; d[6] = 7; d[7] = 9;
    desde i = 0 hasta 7 { s += d[i]; }
    m = s / 8;
    desde i = 0 hasta 7 { v += (d[i] - m) * (d[i] - m); }
    v = v / 8;
    mostrar m;
    mostrar v;
fin Est;
""", R(media, var))

T("arreglo_decimal_compuestos", """
programa AD;
inicio
    arreglo d[3] de decimal;
    d[0] = 1.5; d[1] = 2; d[2] = 0.25;
    d[0] += 1;
    d[1] *= 1.5;
    d[2] /= 2;
    d[1]++;
    mostrar d[0]; mostrar d[1]; mostrar d[2];
fin AD;
""", R(2.5, 2 * 1.5 + 1, 0.125))

def collatz(n):
    p = 0
    while n != 1:
        n = n // 2 if n % 2 == 0 else 3 * n + 1
        p += 1
    return p
def primos(n):
    return sum(1 for k in range(2, n) if all(k % d for d in range(2, k)))
T("collatz_primos_bucles", """
programa Bucles;
inicio
    entero n = 27;
    entero pasos = 0;
    entero k; entero d; entero cuenta = 0; entero primo;
    entero s = 0; entero i;
    mientras (n != 1) {
        si (n % 2 == 0) { n = n / 2; } sino { n = 3 * n + 1; }
        pasos++;
    }
    mostrar pasos;
    desde k = 2 hasta 49 {
        primo = 1;
        desde d = 2 hasta k - 1 {
            si (k % d == 0) { primo = 0; romper; }
        }
        si (primo == 1) { cuenta++; }
    }
    mostrar cuenta;
    desde i = 1 hasta 1000 { s += i; }
    mostrar s;
fin Bucles;
""", E(collatz(27), primos(50), sum(range(1, 1001))))

# ---------------------------------------------------------------- expresiones
T("operadores_enteros", """
programa Ops;
inicio
    mostrar -5;
    mostrar 7 % 3;
    mostrar 2 << 4;
    mostrar 256 >> 3;
    mostrar ~0;
    mostrar !0;
    mostrar !5;
    mostrar 10 / 3;
    mostrar -7 / 2;
    mostrar -7 % 3;
    mostrar 0xFF;
    mostrar 'A';
    mostrar 3 + 4 * 2 - 6 / 3;
    mostrar (3 + 4) * 2;
fin Ops;
""", E(-5, 1, 32, 32, -1, 1, 0, 3, -3, -1, 255, 65, 3 + 4 * 2 - 6 // 3, 14))

T("mezcla_decimal_entero", """
programa Mez;
inicio
    entero k = 3;
    decimal d = 1.5;
    mostrar -2.5;
    mostrar k + d;
    mostrar k * 0.5;
    mostrar (k > 0) ? 1 : 2.5;
    mostrar (k < 0) ? 1 : 2.5;
    si (k == 3.0) { mostrar 111; }
    si (1.5 < 2) { mostrar 222; }
    si (2 > 1.5) { mostrar 333; }
    si (d >= 1.5 && d <= 1.5) { mostrar 444; }
    d++;
    mostrar d;
    d--; d--;
    mostrar d;
fin Mez;
""", R(-2.5, 4.5, 1.5, 1.0, 2.5) + E(111, 222, 333, 444) + R(2.5, 0.5))

# ---------------------------------------------------------------- control
T("romper_en_ciclos", """
programa Rom;
inicio
    entero i = 0;
    mientras (verdadero) { i++; si (i == 5) { romper; } }
    mostrar i;
    desde i = 1 hasta 100 { si (i * i > 50) { romper; } }
    mostrar i;
    repetir { i--; si (i < 3) { romper; } } mientras (verdadero);
    mostrar i;
    desde i = 1 hasta 3 {
        segun (i) {
            caso 1: mostrar 10;
            caso 2: mostrar 20; romper; mostrar 99;
            predeterminado: mostrar 30;
        }
    }
fin Rom;
""", E(5, 8, 2, 10, 20, 30))

T("desde_bordes", """
programa DB;
inicio
    entero i; entero n = 0;
    desde i = 5 hasta 1 { n++; }
    mostrar n;
    desde i = 3 hasta 3 { n++; }
    mostrar n;
    desde i = 1 hasta 5 paso -1 { n += 100; }
    mostrar n;
    desde i = 10 hasta 1 paso -3 { mostrar i; }
fin DB;
""", E(0, 1, 1, 10, 7, 4, 1))

T("segun_expresiones", """
programa Seg;
inicio
    entero a = 4;
    segun (a * 2) {
        caso 1 + 1: mostrar 1;
        caso 4 * 2: mostrar 2;
        predeterminado: mostrar 3;
    }
    segun (99) {
        caso 1: mostrar 10;
        predeterminado: mostrar 20;
    }
    segun (1) {
        caso 1: mostrar 30;
    }
fin Seg;
""", E(2, 20, 30))

T("retornar_en_programa", """
programa Ret;
inicio
    mostrar 1;
    retornar;
    mostrar 2;
fin Ret;
""", E(1))

T("booleanos_y_multiples_mostrar", """
programa Bool;
inicio
    logico b = verdadero;
    logico c = falso;
    mostrar b, c, b && !c, b || c;
    mostrar 1, 2, 3;
fin Bool;
""", E(1, 0, 1, 1, 1, 2, 3))

# ---------------------------------------------------------------- E/S
T("leer_stdin", """
programa Leer;
inicio
    entero a;
    decimal d;
    arreglo v[2] de entero;
    leer a, v[1];
    leer d;
    mostrar a;
    mostrar v[1];
    mostrar d + 0.5;
fin Leer;
""", E(5, 7) + R(3.5), stdin="5\n7\n3\n")

T("memoria_directa", """
programa Mem;
inicio
    entero x;
    escribir 42 hacia {0xE00};
    leer x desde {0xE00};
    mostrar x;
fin Mem;
""", E(42))

# ---------------------------------------------------------------- TDA
T("tda_global_y_funcion", """
tda Punto { decimal x; decimal y; };
Punto origen;
procedimiento mover(decimal dx, decimal dy) {
    origen.x += dx;
    origen.y = origen.y + dy;
}
funcion norma2(decimal x, decimal y) : decimal {
    Punto p = nuevo Punto(x, y);
    retornar p.x * p.x + p.y * p.y;
}
programa TG;
inicio
    mover(1.5, 2);
    mover(1, 1);
    mostrar origen.x;
    mostrar origen.y;
    mostrar norma2(3, 4);
fin TG;
""", R(2.5, 3, 25))

T("tda_en_bucle_reinicia_defaults", """
tda Cont { entero n = 5; };
programa TB;
inicio
    entero i;
    desde i = 1 hasta 3 {
        Cont c;
        c.n += i;
        mostrar c.n;
    }
fin TB;
""", E(6, 7, 8))

T("tda_matriz_de_tda", """
tda Celda { entero id; decimal v; entero z[2]; };
programa TM;
inicio
    matriz g[2, 3] de Celda;
    entero i; entero j;
    desde i = 0 hasta 1 {
        desde j = 0 hasta 2 {
            g[i][j].id = i * 10 + j;
            g[i][j].v = i + j * 0.5;
            g[i][j].z[1] = 100 + i * 3 + j;
        }
    }
    mostrar g[0][0].id, g[1][2].id, g[1][1].id;
    mostrar g[1][2].v, g[0][1].v;
    mostrar g[1][2].z[1], g[0][0].z[1], g[0][0].z[0];
fin TM;
""", E(0, 12, 11) + R(1 + 2 * 0.5, 0.5) + E(100 + 3 + 2, 100, 0))

T("tda_campos_incremento_y_arreglo", """
tda Alumno { entero id; decimal nota[3]; decimal prom; };
programa TA;
inicio
    Alumno a;
    entero i;
    decimal s = 0.0;
    a.id = 9;
    a.id++;
    a.nota[0] = 4.0; a.nota[1] = 3.5; a.nota[2] = 5;
    desde i = 0 hasta 2 { s += a.nota[i]; }
    a.prom = s / 3;
    a.prom++;
    mostrar a.id;
    mostrar a.prom;
    a.nota[1] += 1;
    mostrar a.nota[1];
fin TA;
""", E(10) + R((4.0 + 3.5 + 5) / 3 + 1, 4.5))

T("tda_autocopia_y_nuevo_parcial", """
tda P { entero a; entero b = 7; entero c; };
programa TS;
inicio
    P p = nuevo P(1);
    mostrar p.a, p.b, p.c;
    p = p;
    p.c = 3;
    P q = p;
    q.a = 50;
    mostrar p.a, q.a, q.b, q.c;
    P r = nuevo P(1, 2, 3);
    mostrar r.a, r.b, r.c;
fin TS;
""", E(1, 7, 0, 1, 50, 7, 3, 1, 2, 3))

# ---------------------------------------------------------------- errores
NEG = []   # (nombre, fuente, fragmento_esperado_en_stderr)
def N(nombre, fuente, frag): NEG.append((nombre, fuente, frag))

N("var_no_declarada", "programa X; inicio mostrar zz; fin X;", "no declarado")
N("decimal_a_entero", "programa X; inicio entero a; a = 1.5; fin X;", "decimal a destino entero")
N("error_sintactico", "programa X; inicio entero a mostrar a; fin X;", "SINTACTICO")
N("funcion_inexistente", "programa X; inicio mostrar foo(1); fin X;", "funcion no declarada")
N("compuesto_entero_decimal", "programa X; inicio entero a = 1; a += 2.5; fin X;", "decimal a destino entero")
N("constante_incremento", "programa X; inicio constante entero M = 1; M++; fin X;", "no se puede modificar la constante")
N("constante_compuesta", "programa X; inicio constante entero M = 1; M += 2; fin X;", "no se puede modificar la constante")
N("campo_de_no_tda", "programa X; inicio entero a; a.x = 1; fin X;", "no es un TDA")
N("indexar_escalar", "programa X; inicio entero a; a[1] = 2; fin X;", "no es un arreglo")
N("retorno_decimal_en_entera", "funcion f() : entero { retornar 1.5; } programa X; inicio mostrar f(); fin X;", "decimal en una funcion de tipo entero")
N("funcion_duplicada", "funcion f() : entero { retornar 1; } funcion f() : entero { retornar 2; } programa X; inicio mostrar f(); fin X;", "redeclaracion")
N("tda_se_contiene", "tda A { A x; }; programa X; inicio A a; fin X;", "se contiene a si mismo")
N("tda_campo_duplicado", "tda A { entero x; entero x; }; programa X; inicio A a; fin X;", "campo duplicado")
N("tda_no_declarado", "programa X; inicio Foo f; fin X;", "no declarado")
N("variable_duplicada", "programa X; inicio entero a; entero a; fin X;", "redeclaracion")
N("argumentos_tipo", "funcion f(entero a) : entero { retornar a; } programa X; inicio mostrar f(1.5); fin X;", "decimal a un parametro entero")

# ---------------------------------------------------------------- ejecucion
def run_pos(nombre, fuente, esperado, stdin):
    ruta = os.path.join(TMP, nombre + ".spry")
    open(ruta, "w").write(fuente)
    p = subprocess.run([SPRY, ruta, "-b", "0x200", "-q", "-m", "80000000"],
                       input=stdin, capture_output=True, text=True, timeout=180)
    obtenido = ["(%s) %s" % m for m in re.findall(r"\[OUT\] \((\w+)\)\s+(\S+)", p.stdout)]
    ok = (obtenido == esperado and p.returncode == 0)
    return ok, obtenido, p

def run_neg(nombre, fuente, frag):
    ruta = os.path.join(TMP, "neg_" + nombre + ".spry")
    salida = os.path.join(TMP, "neg_" + nombre + ".asm")
    open(ruta, "w").write(fuente)
    if os.path.exists(salida): os.remove(salida)
    p = subprocess.run([SPRYC, ruta, "-o", salida], capture_output=True, text=True, timeout=60)
    ok = p.returncode != 0 and not os.path.exists(salida) and frag in p.stderr
    return ok, p

fallos = 0
total = 0
for nombre, fuente, esperado, stdin in TESTS:
    if FILTRO and nombre not in FILTRO: continue
    total += 1
    try:
        ok, obtenido, p = run_pos(nombre, fuente, esperado, stdin)
    except subprocess.TimeoutExpired:
        ok, obtenido, p = False, ["<timeout>"], None
    if ok:
        print("ok     %s" % nombre)
    else:
        fallos += 1
        print("FALLA  %s" % nombre)
        print("   esperado:", esperado)
        print("   obtenido:", obtenido)
        if p is not None:
            errs = [l for l in (p.stderr + p.stdout).splitlines()
                    if re.search(r"error|ERROR|abortado|SEMANTICO|SINTACTICO|CODEGEN|\[ASM\]|\[LINK\]|\[EMU\].*(error|fuera|limite|desconoc)", l)]
            for l in errs[:6]: print("   >", l.strip())
for nombre, fuente, frag in NEG:
    if FILTRO and "neg_" + nombre not in FILTRO and nombre not in FILTRO: continue
    total += 1
    ok, p = run_neg(nombre, fuente, frag)
    if ok:
        print("ok     negativo/%s" % nombre)
    else:
        fallos += 1
        print("FALLA  negativo/%s  (rc=%d, se esperaba '%s')" % (nombre, p.returncode, frag))
        for l in p.stderr.splitlines()[-4:]: print("   >", l.strip())
print("-" * 60)
print("total: %d   fallos: %d" % (total, fallos))
if not os.environ.get("BATERIA_CONSERVAR"):
    shutil.rmtree(TMP, ignore_errors=True)
sys.exit(1 if fallos else 0)
