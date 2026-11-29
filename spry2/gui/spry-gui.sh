#!/usr/bin/env bash
# Lanzador de la interfaz grafica del SPL Spry 1.0.
# Compila el proyecto si hace falta y abre la GUI (Tkinter).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# construir los binarios si falta alguno
if [[ ! -x "$ROOT/05-emulador/emulador" || ! -x "$ROOT/02-compilador/fase2/spryc" ]]; then
  echo "Compilando el proyecto (make)..."
  make -C "$ROOT"
fi

exec python3 "$ROOT/gui/spry_gui.py"
