"""Face reconstruction workspace; first stage: isolated bootstrap and source discovery."""
import os
from pathlib import Path
import queue
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog


def preview(source):
    """Read the original neutral facial triangles, without runtime groom or edits."""
    import struct
    from PIL import Image, ImageDraw, ImageTk
    import numpy as np
    parts = []
    with (source / 'Lara20.face').open('rb') as f:
        def read(n):
            b = f.read(n)
            if len(b) != n:
                raise ValueError('Lara20.face tronqué')
            return b
        if struct.unpack('<I', read(4))[0] != 0x41303246:
            raise ValueError('Signature Lara20.face invalide')
        while True:
            tag = read(1)[0]
            if tag == 255:
                break
            kit, group = tag >> 2, tag & 3
            color = tuple(read(4)[:3])
            nv, ni = struct.unpack('<II', read(8))
            if not (0 < nv <= 65535 and 0 < ni <= 600000 and ni % 3 == 0 and kit <= 9):
                raise ValueError('Bloc facial invalide')
            idx = np.frombuffer(read(ni * 2), dtype='<u2').reshape(-1, 3)
            if idx.max() >= nv:
                raise ValueError('Indice facial invalide')
            raw = read(nv * 9)
            f.seek(nv * 9 * ({1: 9, 2: 21}.get(group, 1) - 1), 1)
            if kit or group != 2:
                continue
            vertices = np.ndarray((nv, 3), dtype='<i2', buffer=raw, strides=(9, 2)).astype(float) / 16000
            parts.append((vertices, idx, color))
    if not parts:
        raise ValueError('Aucun groupe facial')
    return parts

def show_mesh(parent, source):
    import numpy as np
    from PIL import Image, ImageDraw, ImageTk
    parts = preview(source)
    all_points = np.concatenate([p for p, _, _ in parts])
    center = (all_points.min(0) + all_points.max(0)) / 2
    label = tk.Label(parent)
    label.pack(fill='both', expand=True)
    angle = tk.DoubleVar(value=0)
    def render(*_):
        w, h = max(1, label.winfo_width()), max(1, label.winfo_height())
        a = np.deg2rad(angle.get())
        rotation = np.array([[np.cos(a),0,np.sin(a)],[0,1,0],[-np.sin(a),0,np.cos(a)]])
        scale = min(w,h) / np.linalg.norm(np.ptp(all_points, axis=0))
        triangles = []
        for points, idx, color in parts:
            p = (points-center) @ rotation.T
            screen = p[:, :2] * [-scale,-scale] + [w/2,h/2]
            for tri in idx:
                q = p[tri]
                n = np.cross(q[1]-q[0],q[2]-q[0])
                length = np.linalg.norm(n)
                if not length:
                    continue
                shade = abs(n[2])/length
                rgb = tuple(round(c*shade) for c in color)
                triangles.append((q[:,2].mean(), screen[tri], rgb))
        image = Image.new('RGB',(w,h),'#203f40')
        draw = ImageDraw.Draw(image)
        for _, coords, rgb in sorted(triangles,key=lambda t:-t[0]):
            draw.polygon([tuple(x) for x in coords],fill=rgb)
        label.image = ImageTk.PhotoImage(image)
        label.configure(image=label.image)
    tk.Scale(parent,from_=-180,to=180,orient='horizontal',variable=angle,command=render,label='Rotation (degrés)').pack(fill='x')
    label.bind('<Configure>',render)
    return sum(len(i) for _,i,_ in parts)

def open_window(parent, social):
    if not os.environ.get('OASIS_FACE_PREVIEW'):
        from tkinter import messagebox
        root = Path(os.environ.get('LOCALAPPDATA', str(Path.home()))) / 'OASIS' / 'faces'
        python = root / 'runtime' / 'Scripts' / 'python.exe'
        if python.is_file():
            try:
                env = dict(os.environ, OASIS_FACE_PREVIEW='1')
                journal = root / 'preview-startup.log'
                with journal.open('w', encoding='utf-8') as out:
                    proc = subprocess.Popen([str(python), '-u', str(Path(__file__).resolve()), str(social.path) if social else ''], env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
                def monitor():
                    code = proc.poll()
                    if code is None:
                        parent.after(500, monitor)
                    elif code:
                        messagebox.showerror('VISAGE', f'Python exit {code}: {journal}\n'+journal.read_text(encoding='utf-8',errors='replace'), parent=parent)
                parent.after(500, monitor)
                return
            except Exception as exc:
                messagebox.showerror('VISAGE', str(exc), parent=parent)
                return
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
    if os.environ.get('OASIS_FACE_PREVIEW'):
        try:
            count = show_mesh(right, source)
            events.put(f'Mesh facial original : {count} triangles, échantillon 0, sans groom.')
        except Exception as exc:
            events.put('ERREUR aperçu : ' + str(exc))
    else:
        threading.Thread(target=bootstrap, daemon=True).start()
    tick()

if __name__ == '__main__':
    from types import SimpleNamespace
    app = tk.Tk()
    open_window(app, SimpleNamespace(path=Path(sys.argv[1])) if sys.argv[1] else None)
    app.withdraw()
    for child in app.winfo_children():
        child.deiconify()
        child.lift()
        child.protocol('WM_DELETE_WINDOW', app.destroy)
    app.mainloop()
