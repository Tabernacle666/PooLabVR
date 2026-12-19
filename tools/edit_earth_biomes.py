"""Edit the shared C++ / HLSL biome table without changing geographic IDs."""
from pathlib import Path
import re
import tkinter as tk
from tkinter import ttk, colorchooser, messagebox

TABLE = Path(__file__).resolve().parents[1] / "src/core/EarthBiomes.inc"
BEDS = {"Sable": "Sable", "Neige": "Neige", "Eau": "Eau", "Terre normale": "Terre",
        "Boue amusante": "BoueAmusante", "Boue fatale": "BoueFatale",
        "Herbe": "Herbe", "Mousse": "Mousse"}
LABEL = {value: name for name, value in BEDS.items()}
ROW = re.compile(r"^BIOME\( *(\d+), *0x([0-9a-fA-F]{6}), *(\w+)\) *// *([^\r\n]+)", re.M)


def parse(source):
    rows = [(int(i), title, "#" + rgb, LABEL[bed]) for i, rgb, bed, title in ROW.findall(source)]
    if [r[0] for r in rows] != list(range(17)):
        raise ValueError("La table doit contenir les 17 biomes dans l’ordre.")
    return rows


def render(source, values):
    def update(match):
        rgb, label = values[int(match[1])]
        if not re.fullmatch(r"#[0-9a-fA-F]{6}", rgb):
            raise ValueError("Couleur RGB invalide")
        line = match[0]
        def at(group):
            return match.start(group) - match.start()
        return (line[:at(2)] + rgb[1:].upper() + ", " + BEDS[label] + ")").ljust(35) + "// " + match[4]
    result = ROW.sub(update, source)
    parse(result)
    return result


def save_table(path, original, values):
    if path.read_bytes() != original:
        raise ValueError("La table a changé sur disque. Rouvre l’éditeur pour charger la nouvelle version.")
    data = render(original.decode("utf-8"), values).encode("utf-8")
    if data != original:
        path.write_bytes(data)
    return data


def main():
    win = tk.Tk()
    win.title("OASIS   /   Biomes de la Terre")
    try:
        original = TABLE.read_bytes()
        rows = parse(original.decode("utf-8"))
    except (OSError, ValueError, KeyError) as e:
        messagebox.showerror("Lecture impossible", str(e))
        win.destroy()
        return
    box = ttk.Frame(win, padding=18)
    box.pack(fill="both", expand=True)
    ttk.Label(box, text="Couleur et sol technique", font=("Segoe UI", 16, "bold")).pack(anchor="w")
    ttk.Label(box, text="Clique sur une couleur pour la modifier. Les changements prennent effet après recompilation.").pack(anchor="w", pady=(2, 12))
    columns = ttk.Frame(box)
    columns.pack(fill="x")
    fields = []
    def paint(button, rgb):
        brightness = sum(w * int(rgb[i:i+2], 16) for i, w in ((1, .299), (3, .587), (5, .114)))
        button.configure(bg=rgb, activebackground=rgb, fg="black" if brightness > 145 else "white", text=rgb)
    def choose(button, title):
        rgb = colorchooser.askcolor(button["text"], title=title, parent=win)[1]
        if rgb:
            paint(button, rgb.upper())
    for col, group in enumerate((rows[:9], rows[9:])):
        frame = ttk.Frame(columns)
        frame.grid(column=col, row=0, sticky="n", padx=(0, 20 if col == 0 else 0))
        for j, (i, title, rgb, bed) in enumerate(group):
            ttk.Label(frame, text=f"{i:02}  {title}").grid(column=0, row=j, sticky="w", padx=(0, 8))
            button = tk.Button(frame, width=9, relief="flat", font=("Consolas", 10, "bold"), cursor="hand2")
            paint(button, rgb)
            button.configure(command=lambda b=button, name=title: choose(b, name))
            button.grid(column=1, row=j, pady=4, padx=5)
            combo = ttk.Combobox(frame, values=list(BEDS), state="readonly", width=16)
            combo.set(bed)
            combo.grid(column=2, row=j)
            fields.append((button, combo))
    actions = ttk.Frame(box, padding=(0, 14, 0, 0))
    actions.pack(fill="x")
    status = ttk.Label(actions, text="Montréal conserve son mélange local de boues.")
    status.pack(side="left")
    def save():
        nonlocal original
        try:
            original = save_table(TABLE, original, [(b["text"], c.get()) for b, c in fields])
            status.configure(text="Enregistré. Relance run.bat pour recompiler.")
        except (ValueError, KeyError, OSError) as e:
            messagebox.showerror("Enregistrement impossible", str(e))
    def revert():
        for (button, combo), (_, _, rgb, label) in zip(fields, parse(original.decode("utf-8"))):
            paint(button, rgb)
            combo.set(label)
        status.configure(text="Dernière version enregistrée restaurée à l’écran.")
    ttk.Button(actions, text="Enregistrer", command=save).pack(side="right")
    ttk.Button(actions, text="Annuler les modifications", command=revert).pack(side="right", padx=10)
    win.resizable(False, False)
    win.mainloop()


if __name__ == "__main__":
    main()
