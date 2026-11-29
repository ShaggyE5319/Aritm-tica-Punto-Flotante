#!/usr/bin/env bash
# ============================================================
# spry.sh - Orquestador del SPL (Spry 1.0)
# Encadena las fases:  Preprocesador -> Ensamblador -> Enlazador -> Emulador
# y muestra en que etapa va hasta el resultado en pantalla.
#
# Uso:
#   ./spry.sh <programa.asm|.spry> [-b 0xBASE] [opciones del emulador]
#
# Opciones del emulador que se reenvian: -q -w -d -f -m
# ============================================================
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREPROC="$ROOT/01-preprocesador/preprocesador"
COMPILA="$ROOT/02-compilador/compilador"
COMPILA2="$ROOT/02-compilador/fase2/spryc"
ASM="$ROOT/03-ensamblador/ensamblador"
LINK="$ROOT/04-enlazador/enlazador"
EMU="$ROOT/05-emulador/emulador"

if [[ $# -lt 1 ]]; then
  echo "uso: $0 <programa.spry|.spryc|.asm> [-b 0xBASE] [-q] [-w ADDR] [-d ADDR=VAL] [-f REGS] [-m N]"
  echo "  .spry   -> compilador Fase 2 (YACC) -> preproc -> ens -> enlazador -> emulador (5 fases)"
  echo "  .spryc  -> compilador Fase 1        -> preproc -> ens -> enlazador -> emulador (5 fases)"
  echo "  .asm    -> preprocesador -> ensamblador -> enlazador -> emulador (4 fases)"
  exit 1
fi

SRC="$1"; shift
BASE="0x200"
EMU_ARGS=()

# separar -b (enlazador) del resto (emulador)
while [[ $# -gt 0 ]]; do
  case "$1" in
    -b) BASE="$2"; shift 2 ;;
    *)  EMU_ARGS+=("$1"); shift ;;
  esac
done

base_name="$(basename "$SRC")"
stem="${base_name%.*}"
ext="${base_name##*.}"
ASMFILE="/tmp/spry_${stem}.asm"
SPP="/tmp/spry_${stem}.spp"
OBJ="/tmp/spry_${stem}.obj"
IMG="/tmp/spry_${stem}.img"

echo "============================================================"
echo " SPL Spry 1.0 - pipeline de '$SRC'  (base $BASE)"
echo "============================================================"

if [[ "$ext" == "spry" || "$ext" == "spryc" ]]; then
  # --- flujo de 5 fases: compilador de alto nivel incluido ---
  echo
  if [[ "$ext" == "spry" ]]; then
    echo ">>> ETAPA 1/5: COMPILADOR SpryC Fase 2 (YACC/Bison) -> ensamblador"
    "$COMPILA2" "$SRC" -o "$ASMFILE"
  else
    echo ">>> ETAPA 1/5: COMPILADOR SpryC Fase 1 -> ensamblador"
    "$COMPILA" "$SRC" -o "$ASMFILE"
  fi

  echo
  echo ">>> ETAPA 2/5: PREPROCESADOR (fase A)"
  "$PREPROC" "$ASMFILE" -o "$SPP"

  echo
  echo ">>> ETAPA 3/5: ENSAMBLADOR (fase B)"
  "$ASM" "$SPP" -o "$OBJ" -n "$stem"

  echo
  echo ">>> ETAPA 4/5: ENLAZADOR-CARGADOR (fase C)"
  "$LINK" "$OBJ" -o "$IMG" -b "$BASE"

  echo
  echo ">>> ETAPA 5/5: EMULADOR / EJECUCION (fase E)"
  "$EMU" "$IMG" "${EMU_ARGS[@]}"
  echo
  echo " Artefactos: $ASMFILE  $SPP  $OBJ  $IMG"
else
  # --- flujo de 4 fases: entrada ya en ensamblador ---
  echo
  echo ">>> ETAPA 1/4: PREPROCESADOR (fase A)"
  "$PREPROC" "$SRC" -o "$SPP"

  echo
  echo ">>> ETAPA 2/4: ENSAMBLADOR (fase B)"
  "$ASM" "$SPP" -o "$OBJ" -n "$stem"

  echo
  echo ">>> ETAPA 3/4: ENLAZADOR-CARGADOR (fase C)"
  "$LINK" "$OBJ" -o "$IMG" -b "$BASE"

  echo
  echo ">>> ETAPA 4/4: EMULADOR / EJECUCION (fase E)"
  "$EMU" "$IMG" "${EMU_ARGS[@]}"
  echo
  echo " Artefactos: $SPP  $OBJ  $IMG"
fi

echo "============================================================"
echo " Pipeline completo."
echo "============================================================"
