#!/usr/bin/env python3
# ============================================================
# SPL Spry 1.0 - Interfaz grafica sencilla (Tkinter)
#
# Permite:
#   - ver los programas disponibles en la carpeta ejemplos/
#   - ejecutarlos con un clic
#   - ver el log de ejecucion de las 5 etapas del pipeline
#   - ver el resultado (lo que el programa "muestra" en pantalla)
#
# Orquesta directamente los binarios de cada fase para poder
# reportar el estado de cada etapa por separado. Paleta verde.
# ============================================================
import os
import sys
import threading
import subprocess
import tkinter as tk
from tkinter import ttk, scrolledtext

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EJEMPLOS = os.path.join(ROOT, "ejemplos")

BIN = {
    "comp2":   os.path.join(ROOT, "02-compilador", "fase2", "spryc"),
    "comp1":   os.path.join(ROOT, "02-compilador", "compilador"),
    "preproc": os.path.join(ROOT, "01-preprocesador", "preprocesador"),
    "asm":     os.path.join(ROOT, "03-ensamblador", "ensamblador"),
    "link":    os.path.join(ROOT, "04-enlazador", "enlazador"),
    "emu":     os.path.join(ROOT, "05-emulador", "emulador"),
}

# --- Paleta de verdes ---
C_BG      = "#0d1f13"   # fondo general (verde muy oscuro)
C_PANEL   = "#13301d"   # paneles
C_ACCENT  = "#1db954"   # verde brillante (acento)
C_ACCENT2 = "#2e7d32"   # verde medio
C_TEXT    = "#d7ffe0"   # texto claro verdoso
C_DIM     = "#6fbf87"   # texto atenuado
C_LOG_BG  = "#07140b"   # fondo del log
C_OK      = "#49e06f"
C_ERR     = "#ff6b6b"
C_RUN     = "#ffd166"
C_IDLE    = "#3a5c45"

MONO = ("DejaVu Sans Mono", 10)
UI   = ("DejaVu Sans", 10)
UIB  = ("DejaVu Sans", 11, "bold")


class Etapa:
    """Define una etapa del pipeline: nombre + como ejecutarla."""
    def __init__(self, titulo, func):
        self.titulo = titulo
        self.func = func   # (ctx) -> (ok, log, extra_result)


class SpryGUI:
    def __init__(self, root):
        self.root = root
        root.title("SPL Spry 2.0 — Ejecutor de programas")
        root.configure(bg=C_BG)
        root.geometry("1040x680")

        self._estilo()
        self._construir()
        self._cargar_ejemplos()
        self.ejecutando = False

    # ---------------- estilo ----------------
    def _estilo(self):
        s = ttk.Style()
        try:
            s.theme_use("clam")
        except tk.TclError:
            pass
        s.configure("TFrame", background=C_BG)
        s.configure("Panel.TFrame", background=C_PANEL)
        s.configure("TLabel", background=C_BG, foreground=C_TEXT, font=UI)
        s.configure("Title.TLabel", background=C_BG, foreground=C_ACCENT,
                    font=("DejaVu Sans", 16, "bold"))
        s.configure("Panel.TLabel", background=C_PANEL, foreground=C_DIM, font=UIB)
        s.configure("Verde.TButton", background=C_ACCENT, foreground="#06240f",
                    font=UIB, borderwidth=0, focusthickness=0, padding=8)
        s.map("Verde.TButton",
              background=[("active", C_OK), ("disabled", C_IDLE)])

    # ---------------- layout ----------------
    def _construir(self):
        cab = ttk.Frame(self.root)
        cab.pack(fill="x", padx=14, pady=(12, 6))
        ttk.Label(cab, text="SPL Spry 2.0", style="Title.TLabel").pack(side="left")
        ttk.Label(cab, text="Sistema de Procesamiento del Lenguaje — compilar y ejecutar",
                  foreground=C_DIM).pack(side="left", padx=14)

        cuerpo = ttk.Frame(self.root)
        cuerpo.pack(fill="both", expand=True, padx=14, pady=6)

        # --- panel izquierdo: lista de programas ---
        izq = ttk.Frame(cuerpo, style="Panel.TFrame")
        izq.pack(side="left", fill="y", padx=(0, 10))
        ttk.Label(izq, text="PROGRAMAS EN ejemplos/", style="Panel.TLabel").pack(
            anchor="w", padx=12, pady=(12, 4))

        self.lista = tk.Listbox(izq, width=26, height=20, bg=C_LOG_BG, fg=C_TEXT,
                                selectbackground=C_ACCENT2, selectforeground="#ffffff",
                                highlightthickness=1, highlightbackground=C_ACCENT2,
                                borderwidth=0, font=MONO, activestyle="none")
        self.lista.pack(fill="y", expand=True, padx=12, pady=4)
        self.lista.bind("<<ListboxSelect>>", self._al_seleccionar)
        self.lista.bind("<Double-Button-1>", lambda e: self._ejecutar())

        self.btn = ttk.Button(izq, text="▶  EJECUTAR", style="Verde.TButton",
                              command=self._ejecutar)
        self.btn.pack(fill="x", padx=12, pady=(6, 4))
        self.btn_rec = ttk.Button(izq, text="⟳  Recargar lista", style="Verde.TButton",
                                  command=self._cargar_ejemplos)
        self.btn_rec.pack(fill="x", padx=12, pady=(0, 12))

        # --- panel derecho: etapas + log + resultado ---
        der = ttk.Frame(cuerpo)
        der.pack(side="left", fill="both", expand=True)

        # indicadores de las 5 etapas
        etapas_frame = ttk.Frame(der, style="Panel.TFrame")
        etapas_frame.pack(fill="x")
        ttk.Label(etapas_frame, text="ETAPAS DEL PIPELINE", style="Panel.TLabel").pack(
            anchor="w", padx=12, pady=(10, 2))
        fila = ttk.Frame(etapas_frame, style="Panel.TFrame")
        fila.pack(fill="x", padx=12, pady=(0, 10))
        self.ind = []
        nombres = ["1 · Compilador", "2 · Preprocesador", "3 · Ensamblador",
                   "4 · Enlazador", "5 · Emulador"]
        for i, nom in enumerate(nombres):
            lab = tk.Label(fila, text="○ " + nom, bg=C_PANEL, fg=C_IDLE,
                           font=("DejaVu Sans", 10, "bold"), anchor="w")
            lab.grid(row=0, column=i, sticky="w", padx=(0, 14))
            self.ind.append(lab)

        # log de ejecucion
        ttk.Label(der, text="LOG DE EJECUCION", style="TLabel",
                  foreground=C_DIM).pack(anchor="w", pady=(10, 2))
        self.log = scrolledtext.ScrolledText(der, height=16, bg=C_LOG_BG, fg=C_TEXT,
                                             insertbackground=C_TEXT, font=MONO,
                                             borderwidth=0, highlightthickness=1,
                                             highlightbackground=C_ACCENT2, wrap="word")
        self.log.pack(fill="both", expand=True)
        self.log.tag_config("etapa", foreground=C_ACCENT, font=UIB)
        self.log.tag_config("ok", foreground=C_OK)
        self.log.tag_config("err", foreground=C_ERR)
        self.log.tag_config("dim", foreground=C_DIM)

        # resultado en pantalla
        ttk.Label(der, text="RESULTADO EN PANTALLA (salida del programa)",
                  style="TLabel", foreground=C_DIM).pack(anchor="w", pady=(10, 2))
        self.result = scrolledtext.ScrolledText(der, height=7, bg="#02160a",
                                                fg=C_OK, font=("DejaVu Sans Mono", 12, "bold"),
                                                borderwidth=0, highlightthickness=1,
                                                highlightbackground=C_ACCENT, wrap="word")
        self.result.pack(fill="x")

        # barra de estado
        self.estado = ttk.Label(self.root, text="Listo.", foreground=C_DIM)
        self.estado.pack(fill="x", padx=16, pady=(2, 8))

    # ---------------- datos ----------------
    def _cargar_ejemplos(self):
        self.lista.delete(0, tk.END)
        self.archivos = []
        if not os.path.isdir(EJEMPLOS):
            self.lista.insert(tk.END, "(no hay carpeta ejemplos/)")
            return
        for f in sorted(os.listdir(EJEMPLOS)):
            if f.endswith((".spry", ".spryc", ".asm")):
                self.archivos.append(f)
                self.lista.insert(tk.END, f)
        if self.archivos:
            self.lista.selection_set(0)
            self._al_seleccionar()

    def _al_seleccionar(self, _evt=None):
        sel = self.lista.curselection()
        if sel and sel[0] < len(self.archivos):
            self.estado.config(text="Seleccionado: " + self.archivos[sel[0]])

    # ---------------- indicadores ----------------
    def _marca(self, i, estado):
        simb = {"idle": ("○", C_IDLE), "run": ("◐", C_RUN),
                "ok": ("●", C_OK), "err": ("✖", C_ERR), "skip": ("○", C_IDLE)}
        s, c = simb[estado]
        txt = self.ind[i].cget("text")[2:]
        self.ind[i].config(text=f"{s} {txt}", fg=c)

    def _reset_indicadores(self):
        for i in range(5):
            self._marca(i, "idle")

    def _log(self, texto, tag=None):
        self.log.insert(tk.END, texto, tag or ())
        self.log.see(tk.END)
        self.log.update_idletasks()

    # ---------------- ejecucion ----------------
    def _ejecutar(self):
        if self.ejecutando:
            return
        sel = self.lista.curselection()
        if not sel or sel[0] >= len(self.archivos):
            self.estado.config(text="Selecciona un programa primero.")
            return
        archivo = self.archivos[sel[0]]
        self.ejecutando = True
        self.btn.config(state="disabled")
        self.log.delete("1.0", tk.END)
        self.result.delete("1.0", tk.END)
        self._reset_indicadores()
        self.estado.config(text="Ejecutando " + archivo + " ...")
        threading.Thread(target=self._pipeline, args=(archivo,), daemon=True).start()

    def _run(self, args):
        """Ejecuta un binario y devuelve (returncode, stdout, stderr)."""
        try:
            p = subprocess.run(args, capture_output=True, text=True, timeout=30)
            return p.returncode, p.stdout, p.stderr
        except FileNotFoundError:
            return 127, "", f"no se encontro el ejecutable: {args[0]}\n(¿ejecutaste 'make'?)"
        except subprocess.TimeoutExpired:
            return 124, "", "tiempo de ejecucion agotado (30s)"

    def _pipeline(self, archivo):
        src = os.path.join(EJEMPLOS, archivo)
        stem, ext = os.path.splitext(archivo)
        ext = ext.lstrip(".")
        asmf = f"/tmp/gui_{stem}.asm"
        spp  = f"/tmp/gui_{stem}.spp"
        obj  = f"/tmp/gui_{stem}.obj"
        img  = f"/tmp/gui_{stem}.img"
        base = "0x200"

        # construir las etapas segun la extension
        if ext in ("spry", "spryc"):
            comp = BIN["comp2"] if ext == "spry" else BIN["comp1"]
            etapas = [
                ("1 · Compilador",    [comp, src, "-o", asmf], 0),
                ("2 · Preprocesador", [BIN["preproc"], asmf, "-o", spp], 1),
                ("3 · Ensamblador",   [BIN["asm"], spp, "-o", obj, "-n", stem], 2),
                ("4 · Enlazador",     [BIN["link"], obj, "-o", img, "-b", base], 3),
                ("5 · Emulador",      [BIN["emu"], img, "-q", "-m", "500000"], 4),
            ]
        else:  # .asm -> sin compilador (etapa 1 se marca como omitida)
            etapas = [
                (None, None, 0),
                ("2 · Preprocesador", [BIN["preproc"], src, "-o", spp], 1),
                ("3 · Ensamblador",   [BIN["asm"], spp, "-o", obj, "-n", stem], 2),
                ("4 · Enlazador",     [BIN["link"], obj, "-o", img, "-b", base], 3),
                ("5 · Emulador",      [BIN["emu"], img, "-q", "-m", "500000"], 4),
            ]
            self.root.after(0, self._marca, 0, "skip")
            self.root.after(0, self._log,
                            "ETAPA 1 omitida: el archivo ya es ensamblador (.asm)\n\n", "dim")

        self.root.after(0, self._log,
                        f"Programa: {archivo}   (base de carga {base})\n"
                        f"{'='*54}\n\n", "dim")

        salida_emu = ""
        for titulo, args, idx in etapas:
            if args is None:
                continue
            self.root.after(0, self._marca, idx, "run")
            self.root.after(0, self._log, f">>> {titulo}\n", "etapa")
            rc, out, err = self._run(args)

            # el log util de cada fase va por stderr
            for linea in (err or "").splitlines():
                self.root.after(0, self._log, "    " + linea + "\n", "dim")
            if idx == 4:   # emulador: su stdout tiene el resultado
                salida_emu = out

            if rc != 0:
                self.root.after(0, self._marca, idx, "err")
                self.root.after(0, self._log,
                                f"\n[FALLO] la etapa termino con codigo {rc}.\n", "err")
                self.root.after(0, self._finalizar, False, archivo)
                return
            self.root.after(0, self._marca, idx, "ok")
            self.root.after(0, self._log, "    [OK]\n\n", "ok")

        # extraer el resultado (lineas [OUT] del emulador)
        self.root.after(0, self._mostrar_resultado, salida_emu)
        self.root.after(0, self._finalizar, True, archivo)

    def _mostrar_resultado(self, salida):
        lineas = []
        for ln in salida.splitlines():
            s = ln.strip()
            if s.startswith("[OUT]"):
                # "[OUT] (entero) 12"  ->  "entero  ->  12"
                resto = s[len("[OUT]"):].strip()
                lineas.append("  ►  " + resto)
            elif s.startswith("[IN]") or s.startswith("[NET]"):
                lineas.append("  " + s)
        if not lineas:
            # si no hubo 'mostrar' (p.ej. un .asm), resumir registros != 0
            lineas.append("  (sin 'mostrar'; registros con valor distinto de 0)")
            for ln in salida.splitlines():
                s = ln.strip()
                if s.startswith("R") and "=" in s:
                    try:
                        val = s.split("=", 1)[1].strip().split()[0]
                        if val not in ("0", "0x000"):
                            lineas.append("  ►  " + s)
                    except IndexError:
                        pass
            if len(lineas) == 1:
                lineas.append("  (el programa termino sin salida visible)")
        self.result.insert(tk.END, "\n".join(lineas) + "\n")

    def _finalizar(self, ok, archivo):
        self.ejecutando = False
        self.btn.config(state="normal")
        if ok:
            self.estado.config(text=f"✔ {archivo} ejecutado correctamente.",
                               foreground=C_OK)
        else:
            self.estado.config(text=f"✖ {archivo} fallo. Revisa el log.",
                               foreground=C_ERR)


def main():
    root = tk.Tk()
    SpryGUI(root)
    root.mainloop()


if __name__ == "__main__":
    main()
