"""Face reconstruction workspace; first stage: isolated bootstrap and source discovery."""
import os
from pathlib import Path
import queue
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog

def open_window(parent, social):
    win = tk.Toplevel(parent)
    win.title('OASIS / VISAGE')
    win.geometry('1000x650')
    root = Path(os.environ.get('LOCALAPPDATA', str(Path.home()))) / 'OASIS' / 'faces'
    root.mkdir(parents=True, exist_ok=True)
    refs = root / 'references'
    refs.mkdir(exist_ok=True)
    panels = tk.Frame(win)
    panels.pack(fill='both', expand=True)
    left = tk.LabelFrame(panels, text='Angelina Jolie / références')
    right = tk.LabelFrame(panels, text='Lara / source réelle')
    for panel in (left, right):
        panel.pack(side='left', fill='both', expand=True, padx=8, pady=8)
    listing = tk.Listbox(left)
    listing.pack(fill='both', expand=True)
    def refresh():
        listing.delete(0, 'end')
        for p in sorted(refs.iterdir()):
            if p.is_file(): listing.insert('end', p.name)
    def add():
        import shutil
        for name in filedialog.askopenfilenames(parent=win, filetypes=[('Images','*.jpg *.jpeg *.png *.webp')]):
            p = Path(name)
            target = refs / p.name
            if not target.exists(): shutil.copy2(p, target)
        refresh()
    tk.Button(left, text='Ajouter les photographies', command=add).pack(fill='x')
    refresh()
    source = social.path / 'art/social' if social else None
    tk.Label(right, text=str(source or 'Atelier social non installé'), wraplength=430).pack()
    for suffix in ('bin','face','rig'):
        p = source / ('Lara20.' + suffix) if source else None
        tk.Label(right, text=(p.name + ' : ' + str(p.stat().st_size) + ' octets') if p and p.is_file() else 'Lara20.' + suffix + ' absent').pack(anchor='w')
    log = tk.Text(win, height=12, wrap='word')
    log.pack(fill='both', padx=8, pady=8)
    events = queue.Queue()
    def run(args):
        events.put('> ' + subprocess.list2cmdline(args))
        with subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)) as proc:
            for line in proc.stdout: events.put(line.rstrip())
            if proc.wait(): raise RuntimeError('Commande échouée')
    def bootstrap():
        try:
            env = root / 'runtime'
            python = env / 'Scripts' / 'python.exe'
            if not python.exists(): run([sys.executable, '-m', 'venv', str(env)])
            run([str(python), '-m', 'pip', 'install', 'numpy', 'pillow', 'opencv-python', 'mediapipe'])
            events.put('Dépendances de base installées. Reconstruction et aperçu 3D non encore intégrés.')
        except Exception as exc: events.put('ERREUR : ' + str(exc))
    def tick():
        while not events.empty():
            log.insert('end', events.get() + '\n')
            log.see('end')
        win.after(100, tick)
    threading.Thread(target=bootstrap, daemon=True).start()
    tick()
