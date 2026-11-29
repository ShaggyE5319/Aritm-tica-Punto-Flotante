# ============================================================
# Sistema de Procesamiento del Lenguaje (SPL) - Spry 1.0
# Construye las 4 fases (A,B,C,D) + el emulador (E).
# Cada fase es un ejecutable INDEPENDIENTE en su propio directorio.
# ============================================================
FLEX    := flex
BISON   := bison
CC      := gcc
CXX     := g++
CFLAGS  := -O2 -Wall -Iinclude
CXXFLAGS:= -O2 -std=c++17 -Wall

PREPROC := 01-preprocesador/preprocesador
LEXICO  := 02-compilador/lexico
COMPILA := 02-compilador/compilador
COMPILA2:= 02-compilador/fase2/spryc
ASM     := 03-ensamblador/ensamblador
LINK    := 04-enlazador/enlazador
EMU     := 05-emulador/emulador

.PHONY: all clean test test2 tests bateria gui

all: $(PREPROC) $(LEXICO) $(COMPILA) $(COMPILA2) $(ASM) $(LINK) $(EMU)
	@echo "==> SPL construido: preprocesador, lexico, compiladores (F1 y F2 YACC), ensamblador, enlazador, emulador."

# --- Fase A: Preprocesador (FLEX + C) ---
$(PREPROC): 01-preprocesador/preprocesador.l
	$(FLEX) -o 01-preprocesador/preprocesador.lex.c $<
	$(CC) $(CFLAGS) -o $@ 01-preprocesador/preprocesador.lex.c

# --- Fase D: Analizador Lexico del Compilador (FLEX + C) ---
$(LEXICO): 02-compilador/lexico.l
	$(FLEX) -o 02-compilador/lexico.lex.c $<
	$(CC) $(CFLAGS) -o $@ 02-compilador/lexico.lex.c

# --- Compilador completo: lexer FLEX + parser/codegen C++ (produce .asm) ---
$(COMPILA): 02-compilador/compilador.cpp 02-compilador/comp_lexer.l 02-compilador/comp_tokens.h include/isa.h
	$(FLEX) -o 02-compilador/comp_lexer.lex.c 02-compilador/comp_lexer.l
	$(CXX) $(CXXFLAGS) -Iinclude -I02-compilador -o $@ \
	    02-compilador/compilador.cpp 02-compilador/comp_lexer.lex.c

# --- Compilador FASE 2: lexer FLEX + parser YACC/Bison + semantica + codegen ---
F2 := 02-compilador/fase2
$(COMPILA2): $(F2)/comp2_parser.y $(F2)/comp2_lexer.l $(F2)/ast.cpp \
             $(F2)/semantica.cpp $(F2)/codegen.cpp $(F2)/main.cpp \
             $(F2)/ast.h $(F2)/simbolos.h
	$(BISON) -d -o $(F2)/comp2_parser.tab.c $(F2)/comp2_parser.y
	$(FLEX) -o $(F2)/comp2_lexer.lex.c $(F2)/comp2_lexer.l
	$(CXX) $(CXXFLAGS) -I$(F2) -o $@ \
	    $(F2)/comp2_parser.tab.c $(F2)/comp2_lexer.lex.c \
	    $(F2)/ast.cpp $(F2)/semantica.cpp $(F2)/codegen.cpp $(F2)/main.cpp

# --- Fase B: Ensamblador (FLEX + C) ---
$(ASM): 03-ensamblador/ensamblador.l include/isa.h
	$(FLEX) -o 03-ensamblador/ensamblador.lex.c $<
	$(CC) $(CFLAGS) -o $@ 03-ensamblador/ensamblador.lex.c

# --- Fase C: Enlazador-Cargador (FLEX + C) ---
$(LINK): 04-enlazador/enlazador.l
	$(FLEX) -o 04-enlazador/enlazador.lex.c $<
	$(CC) $(CFLAGS) -o $@ 04-enlazador/enlazador.lex.c

# --- Fase E: Emulador (C++) ---
$(EMU): 05-emulador/emulador.cpp
	$(CXX) $(CXXFLAGS) -o $@ $<

test: all
	@echo "==> Ejecutando ejemplos de demostracion..."
	@./spry.sh ejemplos/factorial.asm   -b 0x200 -q
	@./spry.sh ejemplos/fibonacci.asm   -b 0x200 -q
	@./spry.sh ejemplos/flotante.asm    -b 0x200 -q -f 0,1,2,3
	@echo "==> Compilando y ejecutando programa de alto nivel (5 fases)..."
	@./spry.sh ejemplos/programa.spryc  -b 0x200 -q

test2: all
	@echo "==> FASE 2: compilador YACC - 5 programas de prueba"
	@for p in euclides estadistica matriz potencia circulo; do \
	    echo "----- $$p -----"; \
	    ./spry.sh ejemplos/$$p.spry -b 0x200 -q -m 500000 2>/dev/null | grep -E "OUT"; \
	done

# Regresion con salidas esperadas (ejemplos/*.esperado y ejemplos/negativos/*.error)
tests: all
	@tests/run.sh

# Bateria de programas "reales" con resultados esperados calculados en Python
bateria: all
	@python3 tests/bateria.py

# --- Interfaz grafica (Tkinter) ---
gui: all
	@echo "==> Abriendo la interfaz grafica del SPL..."
	@python3 gui/spry_gui.py

clean:
	rm -f 01-preprocesador/preprocesador 01-preprocesador/*.lex.c
	rm -f 02-compilador/lexico 02-compilador/compilador 02-compilador/*.lex.c
	rm -f 02-compilador/fase2/spryc 02-compilador/fase2/*.lex.c \
	      02-compilador/fase2/comp2_parser.tab.c 02-compilador/fase2/comp2_parser.tab.h
	rm -f 03-ensamblador/ensamblador     03-ensamblador/*.lex.c
	rm -f 04-enlazador/enlazador         04-enlazador/*.lex.c
	rm -f 05-emulador/emulador
	rm -f /tmp/spry_*.spp /tmp/spry_*.obj /tmp/spry_*.img
	@echo "==> Limpieza completa."
