import glob
import json
import os
import shutil
import subprocess
import sys
import threading
import time
import tkinter as tk
from tkinter import messagebox, filedialog

BASE_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
CFG_PATH = os.path.join(BASE_DIR, "config", "launcher_config.json")
LOCAL_DATA = os.path.join(os.environ.get("LOCALAPPDATA", ""), "PapuXDClient")
BACKUP_DIR = os.path.join(LOCAL_DATA, "backups")
if getattr(sys, "frozen", False):
    # Como .exe, __file__ es una carpeta temporal: guardar la config en un sitio fijo.
    CFG_PATH = os.path.join(LOCAL_DATA, "launcher_config.json")

def load_cfg():
    if os.path.exists(CFG_PATH):
        with open(CFG_PATH, "r", encoding="utf-8") as f:
            return json.load(f)
    return {
        "client_name": "PapuXD Client",
        "version": "1.0-launcher",
        "package_family": "Microsoft.MinecraftUWP_8wekyb3d8bbwe",
        "target_exe": "Minecraft.Windows.exe",
        "disable_vsync": True,
        "auto_backup_options": True,
        "mods": {
            "fps_counter": True,
            "cps_counter": True,
            "keystrokes": True,
            "crosshair": True,
            "coords_hud": False,
        },
    }

def save_cfg(cfg):
    os.makedirs(os.path.dirname(CFG_PATH), exist_ok=True)
    with open(CFG_PATH, "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=2)

def log(msg):
    console.configure(state="normal")
    console.insert("end", msg + "\n")
    console.see("end")
    console.configure(state="disabled")

def get_options_path(cfg):
    # Bedrock actual (GDK) guarda options.txt en %APPDATA%.
    found = glob.glob(os.path.join(
        glob.escape(os.environ.get("APPDATA", "")), "Minecraft Bedrock", "Users", "*",
        "games", "com.mojang", "minecraftpe", "options.txt"
    ))
    if found:
        return max(found, key=os.path.getmtime)
    pkg = cfg.get("package_family", "Microsoft.MinecraftUWP_8wekyb3d8bbwe")
    return os.path.join(
        os.environ.get("LOCALAPPDATA", ""),
        "Packages", pkg, "LocalState", "games", "com.mojang", "minecraftpe", "options.txt"
    )

def backup_and_patch_options(cfg):
    opt_path = get_options_path(cfg)
    if not os.path.exists(opt_path):
        log("[Launcher] options.txt no encontrado (se omite el parche).")
        return
    os.makedirs(BACKUP_DIR, exist_ok=True)
    if cfg.get("auto_backup_options", True):
        bak_name = f"options.txt.bak.{time.strftime('%Y%m%d_%H%M%S')}"
        shutil.copy2(opt_path, os.path.join(BACKUP_DIR, bak_name))
        log(f"[Backup] Respaldo guardado: {bak_name}")
    if cfg.get("disable_vsync", True):
        with open(opt_path, "r", encoding="utf-8", errors="ignore") as f:
            lines = f.read().splitlines()
        patched = False
        for i, line in enumerate(lines):
            if line.lower().startswith("gfx_vsync:"):
                lines[i] = "gfx_vsync:0"
                patched = True
        if not patched:
            lines.append("gfx_vsync:0")
        with open(opt_path, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
        log("[Options] gfx_vsync:0 aplicado.")

def restore_backup(cfg):
    opt_path = get_options_path(cfg)
    if not os.path.exists(BACKUP_DIR):
        messagebox.showinfo("PapuXD Launcher", "No hay respaldos disponibles.")
        return
    baks = sorted([f for f in os.listdir(BACKUP_DIR) if f.startswith("options.txt.bak.")])
    if not baks:
        messagebox.showinfo("PapuXD Launcher", "No hay respaldos disponibles.")
        return
    latest = os.path.join(BACKUP_DIR, baks[-1])
    os.makedirs(os.path.dirname(opt_path), exist_ok=True)
    shutil.copy2(latest, opt_path)
    log(f"[Restore] Restaurado {baks[-1]}")

def export_mods_ini(cfg):
    os.makedirs(LOCAL_DATA, exist_ok=True)
    ini_path = os.path.join(LOCAL_DATA, "mods.ini")
    with open(ini_path, "w", encoding="utf-8") as f:
        for k, v in cfg.get("mods", {}).items():
            f.write(f"{k}={1 if v else 0}\n")
    log(f"[Config] Exportado {ini_path}")

def run_launch():
    btn_play.configure(state="disabled")
    try:
        cfg = load_cfg()
        for k, var in mod_vars.items():
            cfg["mods"][k] = bool(var.get())
        cfg["disable_vsync"] = bool(vsync_var.get())
        cfg["auto_backup_options"] = bool(backup_var.get())
        save_cfg(cfg)
        export_mods_ini(cfg)
        backup_and_patch_options(cfg)
        log("[Launcher] Abriendo Minecraft Bedrock (minecraft:)...")
        subprocess.Popen(["cmd", "/c", "start", "minecraft:"], shell=False)
        log("[Launcher] Listo.")
    except Exception as e:
        log(f"[Error] {e}")
    finally:
        win.after(0, lambda: btn_play.configure(state="normal"))

def open_backup_folder():
    os.makedirs(BACKUP_DIR, exist_ok=True)
    os.startfile(BACKUP_DIR) if hasattr(os, "startfile") else None
    log(f"[Folder] {BACKUP_DIR}")

cfg = load_cfg()
win = tk.Tk()
win.title("PapuXD Client — Launcher")
win.geometry("540x440")
win.configure(bg="#0d1117")

tk.Label(win, text="PapuXD Client", fg="#eef2ff", bg="#0d1117", font=("Segoe UI", 21, "bold")).pack(pady=(16, 2))
tk.Label(win, text="Paso 1: Launcher, perfiles y respaldo de options.txt", fg="#8b949e", bg="#0d1117", font=("Segoe UI", 10)).pack()

card = tk.Frame(win, bg="#161b22", padx=16, pady=12)
card.pack(fill="x", padx=20, pady=12)

mod_vars = {}
for label, key in [
    ("FPS Counter", "fps_counter"),
    ("CPS Counter", "cps_counter"),
    ("Keystrokes", "keystrokes"),
    ("Crosshair", "crosshair"),
    ("Coords HUD", "coords_hud"),
]:
    v = tk.BooleanVar(value=cfg.get("mods", {}).get(key, False))
    mod_vars[key] = v
    tk.Checkbutton(card, text=label, variable=v, bg="#161b22", fg="#e6edf3", selectcolor="#0d1117", activebackground="#161b22").pack(anchor="w")

tk.Frame(card, height=1, bg="#30363d").pack(fill="x", pady=8)

vsync_var = tk.BooleanVar(value=cfg.get("disable_vsync", True))
backup_var = tk.BooleanVar(value=cfg.get("auto_backup_options", True))
tk.Checkbutton(card, text="Aplicar gfx_vsync:0 al lanzar", variable=vsync_var, bg="#161b22", fg="#79c0ff", selectcolor="#0d1117", activebackground="#161b22").pack(anchor="w")
tk.Checkbutton(card, text="Respaldo automático de options.txt", variable=backup_var, bg="#161b22", fg="#a5d6ff", selectcolor="#0d1117", activebackground="#161b22").pack(anchor="w")

actions = tk.Frame(win, bg="#0d1117")
actions.pack(pady=4)

btn_play = tk.Button(
    actions, text="JUGAR", command=lambda: threading.Thread(target=run_launch, daemon=True).start(),
    bg="#7c5cff", fg="#ffffff", relief="flat", font=("Segoe UI", 12, "bold"), padx=28, pady=8, cursor="hand2"
)
btn_play.pack(side="left", padx=6)

tk.Button(
    actions, text="Restaurar .bak", command=lambda: restore_backup(load_cfg()),
    bg="#21262d", fg="#e6edf3", relief="flat", font=("Segoe UI", 10), padx=14, pady=8, cursor="hand2"
).pack(side="left", padx=6)

tk.Button(
    actions, text="Carpeta backups", command=open_backup_folder,
    bg="#21262d", fg="#e6edf3", relief="flat", font=("Segoe UI", 10), padx=14, pady=8, cursor="hand2"
).pack(side="left", padx=6)

console = tk.Text(win, height=7, bg="#010409", fg="#7ee787", relief="flat", font=("Consolas", 9), state="disabled")
console.pack(fill="both", expand=True, padx=20, pady=(8, 16))

win.mainloop()
