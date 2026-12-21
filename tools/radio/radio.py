"""OASIS / GT94. Python 3.10+ x64 with Tk, no pip modules."""
import json
import os
import secrets
import shutil
import subprocess
import time
import tkinter as tk
from dataclasses import asdict
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

from winmidi import Ports
from world import World, FIELDS, Link, CURVES

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SAVE = Path(os.getenv("LOCALAPPDATA", Path.home())) / "OASIS" / "radio-v1.json"
BG, PANEL, TEXT, MUTE, AMBER, MINT = "#11171a", "#1e292e", "#f2f5ef", "#a3b4b9", "#ffbd62", "#8be4be"
ERRORS = {
    "BAR": "Dans FL, sélectionne quatre temps en Playlist ou un pattern de quatre temps. Relis les contrôleurs.",
    "REC": "Désactive l’enregistrement dans FL, puis relis les contrôleurs.",
    "SCAN": "Un contrôleur a changé. Relis les contrôleurs.",
    "BUSY": "Arrête la lecture manuelle dans FL avant de relire les contrôleurs.",
    "STOP": "Lecture interrompue dans FL. Relis les contrôleurs pour reprendre.",
    "PROJECT": "Projet FL changé. Attends la fin du chargement, puis lis ses contrôleurs.",
    "LINK": "Liaison MIDI interrompue. Relis les contrôleurs.",
    "API": "Consulte le journal de script dans FL Studio puis relis les contrôleurs.",
}


def unhex(value):
    return bytes.fromhex(value).decode("utf-8")


def profile(path, links):
    return {"file": str(path), "links": {k: asdict(v) for k, v in links.items()}}


def write(saved):
    SAVE.parent.mkdir(exist_ok=True, parents=True)
    tmp = SAVE.with_suffix(".tmp")
    tmp.write_text(json.dumps(saved, indent=2, ensure_ascii=False), encoding="utf-8")
    tmp.replace(SAVE)


def install():
    start = Path.home() / "Documents" / "Image-Line" / "FL Studio" / "Settings" / "Hardware"
    folder = filedialog.askdirectory(title="Sélectionne le dossier Settings / Hardware de FL Studio",
                                     initialdir=start if start.is_dir() else Path.home())
    if not folder:
        return
    dst = Path(folder) / "OASIS" / "device_OASIS.py"
    dst.parent.mkdir(exist_ok=True)
    src = HERE / dst.name
    if dst.exists() and src.read_bytes() != dst.read_bytes():
        if not messagebox.askyesno("OASIS", f"Actualiser le script {dst} ?"):
            return
    shutil.copyfile(src, dst)
    messagebox.showinfo("OASIS", "Dans FL, actualise les scripts MIDI.\n"
                         "Entrée OASIS To FL · OASIS GT94 · port 94\n"
                         "Sortie FL To OASIS · port 94\n"
                         "Active l’entrée et laisse l’horloge MIDI désactivée.")


class Bridge:
    def __init__(self):
        self.port = None
        self.token = ""
        self.ready = self.sent = self.live = False
        self.title = ""
        self.catalog = {}
        self.deadline = 0.
        self.message = "Choisis un FLP, puis lis les contrôleurs quand FL a fini de charger."

    def stop(self):
        if self.port and self.sent:
            self.port.send("OFF", self.token)
        self.sent = self.live = False

    def reset(self):
        try:
            self.stop()
        finally:
            self.ready = False
            self.catalog.clear()
            self.token = ""
            self.deadline = 0
            self.title = ""

    def scan(self):
        self.reset()
        if not self.port:
            self.port = Ports()
        self.token = secrets.token_hex(4)
        self.port.send("SCAN", self.token)
        self.deadline = time.monotonic() + 5
        self.message = "Lecture des effets du mélangeur FL…"

    def receive(self, event):
        kind, token, *fields = event
        if not self.token or token != self.token:
            return
        if kind == "BEGIN":
            self.title = unhex(fields[0])
            self.catalog.clear()
        elif kind == "PARAM":
            number, track, slot, index, plugin, custom, name = fields
            label = f"{int(track):02d} / {int(slot)+1}   {unhex(custom)}  ·  {unhex(name)}  [{index}]"
            # The track, slot, original and user names and parameter must all match.
            self.catalog[number] = (label, "|".join(fields[1:]))
        elif kind == "END":
            self.deadline = 0
            if len(self.catalog) != int(fields[0]):
                raise OSError("Réponse MIDI incomplète. Relis les contrôleurs.")
            self.ready = True
            self.message = f"{self.title or 'FL Studio'}   ·   {len(self.catalog)} paramètres Peak / XY / XYZ"
        elif kind == "ERROR":
            self.reset()
            self.message = ERRORS.get(fields[0], "Erreur du script FL.")
        elif kind == "ON":
            self.live = True
            self.deadline = time.monotonic() + 3
        elif kind == "OFF":
            self.live = False

    def tick(self, on, values, links):
        if not self.port:
            return
        for event in self.port.poll():
            self.receive(event)
        if self.deadline and time.monotonic() > self.deadline:
            raise OSError("FL ne répond pas. Vérifie le script et les deux ports 94, puis relis les contrôleurs.")
        if not self.ready or not on:
            if self.sent:
                self.stop()
                self.deadline = 0
            return
        words = []
        for number, (_, key) in self.catalog.items():
            if key in links and links[key].source in values:
                link = links[key]
                word = round(16383 * link.sample(values[link.source]) / 100)
                words.append(f"{number}={word}")
        self.port.send("PLAY", self.token, *words)
        if not self.sent:
            self.deadline = time.monotonic() + 3
        self.sent = True

    def disconnect(self):
        if self.port:
            self.port.close()
            self.port = None
        self.sent = self.ready = self.live = False
        self.deadline = 0


class Editor:
    def __init__(self, root):
        self.root = root
        root.title("OASIS   /   Radio GT94")
        root.configure(bg=BG)
        root.minsize(940, 560)
        root.geometry("1080x650")
        self.bridge, self.world = Bridge(), World()
        self.data = json.loads(SAVE.read_text(encoding="utf-8")) if SAVE.exists() else {}
        self.channel = tk.StringVar(value="1")
        self.flp = tk.StringVar()
        self.links = {}
        self.names = list(FIELDS)
        style = ttk.Style()
        style.theme_use("clam")
        root.option_add("*Font", "{Segoe UI} 10")
        style.configure(".", background=BG, foreground=TEXT, font=("Segoe UI", 10))
        style.configure("TButton", background=PANEL, borderwidth=0, padding=(12, 9))
        style.map("TButton", background=[("active", "#36505a")])
        style.configure("Go.TButton", background=AMBER, foreground=BG)
        style.map("Go.TButton", background=[("active", "#ffdb99")])
        style.configure("Treeview", background=PANEL, fieldbackground=PANEL, rowheight=31, borderwidth=0)
        style.map("Treeview", background=[("selected", "#375460")])
        style.configure("Treeview.Heading", background=BG, foreground=MUTE, padding=7)
        style.configure("TEntry", fieldbackground=PANEL, padding=6)
        style.map("TCombobox", fieldbackground=[("readonly", PANEL)], foreground=[("readonly", TEXT)])
        style.configure("TCheckbutton", indicatorbackground=PANEL)
        style.map("TCheckbutton", background=[("active", PANEL)])
        area = ttk.Frame(root, padding=22)
        area.pack(fill="both", expand=True)
        top = ttk.Frame(area)
        top.pack(fill="x")
        ttk.Label(top, text="OASIS    /    RADIO   GT94", foreground=AMBER,
                  font=("Segoe UI Semibold", 16)).pack(side="left")
        for label, action in [("Rouler", self.run), ("Installer le script MIDI", install),
                              ("Guide", lambda: os.startfile(str(HERE / "Guide.txt")))]:
            ttk.Button(top, text=label, command=action).pack(side="right", padx=3)
        bar = ttk.Frame(area)
        bar.pack(fill="x", pady=(20, 8))
        for i in ("1", "2", "3"):
            ttk.Radiobutton(bar, text="FM 0" + i, variable=self.channel, value=i,
                            command=self.select).pack(side="left", padx=(0, 9))
        ttk.Label(bar, textvariable=self.flp, foreground=MINT, width=24).pack(side="left", fill="x", expand=True)
        for label, action in [("Choisir un FLP", self.choose), ("Ouvrir", self.open),
                              ("Lire les contrôleurs", self.scan)]:
            ttk.Button(bar, text=label, command=action).pack(side="left", padx=3)
        self.status = ttk.Label(area, foreground=MUTE)
        self.status.pack(fill="x", pady=(5, 13))
        bottom = ttk.Frame(area)
        bottom.pack(side="bottom", fill="x", pady=(16, 0))
        self.live = ttk.Label(bottom, foreground=MINT)
        self.live.pack(side="left")
        ttk.Button(bottom, text="Retirer le lien", command=lambda: self.save(True)).pack(side="right")
        ttk.Button(bottom, text="Appliquer le lien", style="Go.TButton",
                   command=self.save).pack(side="right", padx=8)
        edit = ttk.Frame(area, width=300)
        edit.pack(side="right", fill="y", padx=(18, 0))
        self.table = ttk.Treeview(area, columns=("target", "source", "value"), show="headings", selectmode="browse")
        for key, name, width in (("target", "INSERT / SLOT    PARAMÈTRE FL", 300),
                                 ("source", "SOURCE OASIS", 172), ("value", "SORTIE", 72)):
            self.table.heading(key, text=name, anchor="w")
            self.table.column(key, width=width, minwidth=62, stretch=key == "target")
        scroll = ttk.Scrollbar(area, command=self.table.yview)
        scroll.pack(side="right", fill="y")
        self.table.configure(yscrollcommand=scroll.set)
        self.table.pack(fill="both", expand=True)
        self.table.bind("<<TreeviewSelect>>", self.pick)
        ttk.Label(edit, text="QUANTITÉ DU MONDE", foreground=MUTE).pack(anchor="w")
        self.source = ttk.Combobox(edit, width=32, values=[v[0] for v in FIELDS.values()], state="readonly")
        self.source.pack(fill="x", pady=5)
        self.source.bind("<<ComboboxSelected>>", self.defaults)
        self.bounds = []
        for name in ("Entrée", "Sortie %"):
            row = ttk.Frame(edit)
            row.pack(fill="x", pady=4)
            ttk.Label(row, text=name, width=9).pack(side="left")
            for i in ("min", "max"):
                ttk.Label(row, text=i, foreground=MUTE).pack(side="left", padx=4)
                var = tk.StringVar()
                ttk.Entry(row, textvariable=var, width=7).pack(side="left")
                self.bounds.append(var)
        self.curve = ttk.Combobox(edit, width=30, state="readonly", values=CURVES)
        self.curve.pack(fill="x", pady=(8, 4))
        self.inv = tk.BooleanVar()
        ttk.Checkbutton(edit, text="Inverser l’entrée", variable=self.inv).pack(anchor="w", pady=4)
        self.graph = tk.Canvas(edit, bg=PANEL, width=288, height=135, highlightthickness=0)
        self.graph.pack(pady=5)
        self.preview = ttk.Label(edit, foreground=AMBER)
        self.preview.pack(anchor="w")
        self.source.current(0)
        self.defaults()
        self.select()
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.tick()

    def run(self):
        subprocess.Popen(["cmd.exe", "/c", "run.bat"], cwd=ROOT)

    def select(self):
        self.bridge.reset()
        item = self.data.get(self.channel.get(), {})
        self.path = item.get("file", "")
        self.flp.set(Path(self.path).name or "Aucun projet")
        self.links = {key: Link(**data) for key, data in item.get("links", {}).items()}
        self.bridge.message = "Ouvre le FLP et attends son chargement avant de lire ses contrôleurs."
        self.clear()

    def choose(self):
        path = filedialog.askopenfilename(filetypes=[("Projet FL Studio", "*.flp")])
        if not path:
            return
        if path != self.path:
            if self.links and not messagebox.askyesno("OASIS", "Remplacer le profil et ses liens sur cette chaîne ?"):
                return
            self.data[self.channel.get()] = profile(path, {})
            write(self.data)
            self.select()
        self.open()

    def open(self):
        if not self.path:
            return self.choose()
        self.select()
        if Path(self.path).suffix.lower() != ".flp" or not Path(self.path).is_file():
            return messagebox.showerror("OASIS", "Projet FLP introuvable. Choisis son nouvel emplacement.")
        os.startfile(self.path)

    def clear(self):
        for item in self.table.get_children():
            self.table.delete(item)

    def scan(self):
        if not self.path:
            return self.choose()
        self.clear()
        try:
            self.bridge.scan()
        except OSError as error:
            self.error(error)

    def defaults(self, event=None):
        _, low, high = FIELDS[self.names[self.source.current()]]
        for var, number in zip(self.bounds, (low, high, 0, 100)):
            var.set(str(number))
        self.curve.current(0)
        self.inv.set(False)

    def key(self):
        sel = self.table.selection()
        if sel and sel[0] in self.bridge.catalog:
            return self.bridge.catalog[sel[0]][1]

    def pick(self, event):
        link = self.links.get(self.key())
        if link:
            self.source.current(self.names.index(link.source))
            for var, number in zip(self.bounds, (link.low, link.high, link.a, link.b)):
                var.set(str(number))
            self.curve.set(link.curve)
            self.inv.set(link.invert)
        else:
            self.defaults()

    def draft(self):
        return Link(self.names[self.source.current()], *(float(v.get().replace(",", ".")) for v in self.bounds),
                    self.curve.get(), self.inv.get())

    def save(self, remove=False):
        key = self.key()
        if not key or not self.bridge.ready:
            return messagebox.showinfo("OASIS", "Sélectionne un paramètre de FL Studio.")
        if remove:
            self.links.pop(key, None)
        else:
            try:
                self.links[key] = self.draft()
            except ValueError as error:
                return messagebox.showerror("OASIS", str(error))
        self.data[self.channel.get()] = profile(self.path, self.links)
        write(self.data)

    def draw(self, values):
        graph = self.graph
        graph.delete("all")
        for x in range(1, 4):
            graph.create_line(x*72, 0, x*72, 135, fill="#304248")
            graph.create_line(0, x*34, 288, x*34, fill="#304248")
        try:
            link = self.draft()
        except ValueError:
            self.preview.configure(text="Vérifie les bornes")
            return
        raw = values.get(link.source)
        points = [(6 + 276*i/64, 129 - 1.23*link.sample(link.low+(link.high-link.low)*i/64)) for i in range(65)]
        graph.create_line(points, fill=AMBER, width=2)
        if raw is None:
            self.preview.configure(text="Hors couverture" if values else "Aperçu · GT hors ligne")
        else:
            x = 6 + 276*max(0., min(1., (raw-link.low)/(link.high-link.low)))
            y = 129 - 1.23*link.sample(raw)
            graph.create_oval(x-4, y-4, x+4, y+4, fill=MINT, outline="")
            self.preview.configure(text=f"Aperçu    {raw:.3f}    →    {link.sample(raw):.2f} %")

    def error(self, error):
        self.bridge.disconnect()
        self.bridge.message = str(error)
        self.clear()

    def tick(self):
        on, values = self.world.read()
        b = self.bridge
        try:
            b.tick(on, values, self.links)
        except (OSError, ValueError, IndexError) as error:
            self.error(error)
        if not b.ready:
            self.clear()
        if b.ready:
            for number, (label, key) in b.catalog.items():
                link = self.links.get(key)
                row = (label, FIELDS[link.source][0] if link else "—",
                       f"{link.sample(values[link.source]):.1f} %" if link and link.source in values and b.live else "—")
                if not self.table.exists(number):
                    self.table.insert("", "end", iid=number, values=row)
                elif link or self.table.set(number, "source") != "—":
                    self.table.item(number, values=row)
        self.status.configure(text=b.message)
        text = "GT hors ligne" if not values else "Radio allumée" if on else "Radio éteinte"
        if b.live:
            text += "   /   FL en lecture"
        if b.ready:
            missing = len(self.links.keys() - {key for _, key in b.catalog.values()})
            text += f"   /   {len(self.links)-missing} liens"
            if missing:
                text += f"   /   {missing} absents"
        self.live.configure(text=text)
        self.draw(values)
        self.root.after(25, self.tick)

    def close(self):
        try:
            self.bridge.stop()
        finally:
            self.bridge.disconnect()
            self.root.destroy()


if __name__ == "__main__":
    window = tk.Tk()
    window.report_callback_exception = lambda kind, exc, trace: messagebox.showerror("OASIS", str(exc))
    Editor(window)
    window.mainloop()
