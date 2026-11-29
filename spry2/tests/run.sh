#!/usr/bin/env bash
# ============================================================
# tests/run.sh - Pruebas de regresion del compilador SpryC (Fase 2)
#
#  * ejemplos/<p>.spry + ejemplos/<p>.esperado
#      Se compila y se ejecuta en el emulador; las lineas "[OUT]" se
#      normalizan y se comparan con el .esperado (una por linea, p. ej.
#      "(entero) 12" o "(real) 37.5").
#  * ejemplos/negativos/<p>.spry + ejemplos/negativos/<p>.error
#      El compilador debe FALLAR (codigo != 0), imprimir en stderr el
#      texto contenido en <p>.error y NO generar el .asm.
#
# Uso:  tests/run.sh [nombre ...]      (sin argumentos corre todas)
# Requiere haber ejecutado `make` antes.
# ============================================================
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SPRYC="$ROOT/02-compilador/fase2/spryc"
EJ="$ROOT/ejemplos"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/spry_tests.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

if [[ ! -x "$SPRYC" ]]; then
  echo "No existe $SPRYC. Ejecuta 'make' primero." >&2
  exit 2
fi

pass=0; fail=0; failed=()
filtro=("$@")

quiere() {   # quiere <nombre>: true si no hay filtro o el nombre esta en el filtro
  [[ ${#filtro[@]} -eq 0 ]] && return 0
  local f; for f in "${filtro[@]}"; do [[ "$f" == "$1" ]] && return 0; done
  return 1
}

normalizar() { sed -n 's/^[[:space:]]*\[OUT\][[:space:]]*//p' | sed 's/[[:space:]][[:space:]]*/ /g'; }

# ---------- pruebas positivas ----------
for esp in "$EJ"/*.esperado; do
  [[ -e "$esp" ]] || continue
  nombre="$(basename "$esp" .esperado)"
  quiere "$nombre" || continue
  fuente="$EJ/$nombre.spry"
  if [[ ! -f "$fuente" ]]; then
    echo "FALLA  $nombre  (falta $nombre.spry)"; fail=$((fail+1)); failed+=("$nombre"); continue
  fi
  obtenido="$("$ROOT/spry.sh" "$fuente" -b 0x200 -q -m 2000000 2>"$TMP/$nombre.err" | normalizar)"
  esperado="$(cat "$esp")"
  if [[ "$obtenido" == "$esperado" ]]; then
    echo "ok     $nombre"; pass=$((pass+1))
  else
    echo "FALLA  $nombre"
    echo "  esperado:"; printf '%s\n' "$esperado" | sed 's/^/    /'
    echo "  obtenido:"; printf '%s\n' "$obtenido" | sed 's/^/    /'
    [[ -s "$TMP/$nombre.err" ]] && { echo "  stderr:"; tail -5 "$TMP/$nombre.err" | sed 's/^/    /'; }
    fail=$((fail+1)); failed+=("$nombre")
  fi
done

# ---------- pruebas negativas ----------
for err in "$EJ"/negativos/*.error; do
  [[ -e "$err" ]] || continue
  nombre="$(basename "$err" .error)"
  quiere "$nombre" || continue
  fuente="$EJ/negativos/$nombre.spry"
  salida="$TMP/$nombre.asm"
  "$SPRYC" "$fuente" -o "$salida" 2>"$TMP/$nombre.err" >/dev/null
  rc=$?
  esperado="$(head -n1 "$err")"
  if [[ $rc -ne 0 && ! -e "$salida" ]] && grep -qF -- "$esperado" "$TMP/$nombre.err"; then
    echo "ok     negativos/$nombre"; pass=$((pass+1))
  else
    echo "FALLA  negativos/$nombre  (rc=$rc, asm generado: $([[ -e "$salida" ]] && echo si || echo no))"
    echo "  se esperaba en stderr: $esperado"
    echo "  stderr:"; tail -5 "$TMP/$nombre.err" | sed 's/^/    /'
    fail=$((fail+1)); failed+=("negativos/$nombre")
  fi
done

echo "------------------------------------------------------------"
echo "pasaron: $pass   fallaron: $fail"
[[ $fail -eq 0 ]] || { echo "fallidas: ${failed[*]}"; exit 1; }
