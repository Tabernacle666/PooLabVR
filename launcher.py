"""OASIS • Centre de développement"""
import ctypes as ct
from concurrent.futures import ThreadPoolExecutor
from dataclasses import replace
import json
import os
import queue
import sys
import time
import tkinter as tk
from tkinter import messagebox
import workshops as ws
import quest_usb as quest
import face_tool

INK, PANEL, PAPER, MINT, GOLD = '#07121c', '#193245', '#f2faff', '#60ffc1', '#ffd783'
DEFAULTS = ("90's simulator", "Centre de développement")


def paginate(states, parked, capacity, plays=None):
    plays = plays or {}
    teams = sorted((k for k in states if k not in (ws.MAIN, ws.FLAT, quest.BRANCH)),
                   key=lambda k: (-plays.get(k, 0), k))
    active = [k for k in teams if k not in parked]
    reserve = [k for k in teams if k in parked]
    pages = [active[i:i+capacity] for i in range(0,len(active),capacity)]
    if reserve:
        pages.append(reserve)
    return pages or [[]], reserve


NAMES = {'capacites': 'Capacité', 'vegetation': 'Végétation', 'vehicules': 'Véhicules',
         'ergo': 'Ergonomie', 'urbanisme-reception': 'Urbanisme réception',
         'urbanisme-ilot': 'Urbanisme îlot'}


def team(branch):
    if branch == ws.MAIN:
        return 'MAIN · OASIS'
    name = branch.removeprefix('team/')
    return NAMES.get(name, name.replace('-', ' ').title())


class Pads:
    def __init__(self):
        self.read = ct.WinDLL('xinput1_4').XInputGetState
        self.previous = [None] * 4

    def poll(self):
        for port in range(4):
            data = (ct.c_ushort * 8)()
            if self.read(port, ct.byref(data)):
                self.previous[port] = None
                continue
            keys = data[2]
            x, y = (ct.c_short(data[i]).value for i in (4, 5))
            keys |= (4 if x < -17000 else 8 if x > 17000 else 0)
            keys |= (2 if y < -17000 else 1 if y > 17000 else 0)
            prior, self.previous[port] = self.previous[port], keys
            yield port, keys & ~(keys if prior is None else prior)


class Launcher:
    def __init__(self, root):
        self.root = root
        root.configure(bg=INK)
        root.geometry(f'{min(1280,root.winfo_screenwidth()-60)}x{min(920,root.winfo_screenheight()-90)}')
        root.minsize(900, 540)
        self.pool = ThreadPoolExecutor(max_workers=12)
        self.events = queue.SimpleQueue()
        self.states, self.busy, self.buttons = {}, {}, {}
        self.active = None
        self.quest_version = ''
        self.quest_target = self.quest_sent = None
        self.quest_label = ''
        self.lag = None
        self.restart = self.closing = False
        self.scanning = False
        self.hover = None
        self.sync_note = ''
        self.started = {}
        self.failures = {}
        self.touched = set()
        self.targets = {}
        self.pads = Pads()
        self.material = self.profile = 0
        self.cursor = 'solo'
        self.page = 0
        self.on_reserve = False
        self.visible = []
        self.prefs = ws.ROOT / '.oasis-local' / 'dashboard.json'
        try:
            config = json.loads(self.prefs.read_text('utf-8'))
            if not isinstance(config, dict):
                config = {}
        except (ValueError, OSError):
            config = {}
        self.titles = [v if isinstance(v := config.get(k), str) and v.strip() else default
                       for k, default in zip(('title', 'subtitle'), DEFAULTS)]
        parked = config.get('parked')
        self.parked = {k for k in parked if isinstance(k, str)} if isinstance(parked, list) else set()
        counts = config.get('plays')
        self.plays = {k:v for k,v in counts.items() if type(v) is int and v > 0} if isinstance(counts, dict) else {}
        self.tiles = {}
        self.dialog = None
        self.rows = 3
        self.cards = []
        self.body = tk.Frame(root, bg=INK)
        self.body.pack(fill='both', expand=True, padx=16, pady=8)
        top = tk.Frame(self.body, bg=INK)
        top.pack(fill='x', pady=(0, 6))
        globe = tk.Canvas(top, width=82, height=66, bg=INK, highlightthickness=0)
        globe.pack(side='left')
        globe.create_oval(13, 5, 69, 61, fill='#103744', outline=MINT, width=2)
        for w in (9, 19):
            globe.create_oval(41-w, 5, 41+w, 61, outline='#388990')
        for h in (9, 19):
            globe.create_oval(13, 33-h, 69, 33+h, outline='#388990')
        globe.create_line(3, 51, 31, 43, 60, 29, 79, 15, smooth=True, fill=MINT, width=2)
        globe.create_oval(65, 19, 71, 25, fill=GOLD, outline='')
        for key, label in [('quit','Quitter'), ('refresh','Actualiser'), ('update','Lanceur'), ('edit','Titres')]:
            self.button(top, key, label).pack(side='right', padx=3)
        brand = tk.Frame(top, bg=INK)
        brand.pack(fill='both', expand=True)
        self.heading = []
        for size, color in [(-29, PAPER), (-18, MINT)]:
            title = tk.Label(brand, anchor='w', bg=INK, fg=color, font=('Segoe UI', size, 'bold'))
            title.pack(fill='x')
            title.bind('<Button-1>', lambda _: self.edit_titles())
            self.heading.append(title)
        self.show_titles()
        self.groups = [
            ('JOUER', MINT, [('solo','Solo'), ('split','Split'), ('quest','Quest 3S'), ('rubin','Rubin')]),
            ('ATELIERS', '#89dcff', [('fairlady','Audio'), ('face','Visage'), ('packaging','Jaquettes DVD'), (ws.MAIN,'MAIN · OASIS')]),
            ('RAPPORTS', '#d1baff', [('museum','Musée'), ('race-report','Rubin'), ('voxel','Voxel'), ('usb-log','Journal USB')])]
        dock = tk.Frame(self.body, bg=INK)
        dock.pack(fill='x')
        for col, (label, color, entries) in enumerate(self.groups):
            dock.columnconfigure(col, weight=1, uniform='dock')
            group = tk.Frame(dock, bg='#101f2d')
            group.grid(row=0, column=col, sticky='nsew', padx=3)
            tk.Label(group, text=label, bg='#101f2d', fg=color, anchor='w', padx=8,
                     font=('Segoe UI', -16, 'bold')).grid(row=0, column=0, columnspan=2, sticky='ew')
            for i, (key, name) in enumerate(entries):
                group.columnconfigure(i%2, weight=1, uniform='pair')
                if key in ('solo', 'split', ws.MAIN):
                    pair = tk.Frame(group, bg=INK)
                    pair.grid(row=1+i//2, column=i%2, sticky='nsew', padx=3, pady=3)
                    self.button(pair, key, name, 15).pack(fill='both', expand=True)
                    self.button(pair, 'pull:'+key, '', 14).pack(fill='x', pady=(2,0))
                    for k in (key, 'pull:'+key):
                        self.buttons[k].config(pady=2, padx=1, width=1)
                    continue
                b = self.button(group, key, name)
                b.config(height=2, width=1, pady=3)
                b.grid(row=1+i//2, column=i%2, sticky='nsew', padx=3, pady=3)
        self.settings = tk.Label(self.body, bg=INK, fg='#bfd4e0', anchor='w', font=('Segoe UI', -16))
        self.settings.pack(fill='x', padx=4, pady=4)
        bar = tk.Frame(self.body, bg=INK)
        bar.pack(fill='x', pady=3)
        self.section = tk.Label(bar, fg=MINT, bg=INK, font=('Segoe UI', -19, 'bold'))
        self.section.pack(side='left')
        self.button(bar, 'next', 'Suivante ›').pack(side='right', padx=3)
        self.count = tk.Label(bar, bg=INK, fg=PAPER, font=('Segoe UI', -17,'bold'))
        self.count.pack(side='right', padx=6)
        self.button(bar, 'prev', '‹ Préc.').pack(side='right')
        self.button(bar, 'park', 'Sans mandat').pack(side='right', padx=6)
        self.status = tk.Label(self.body, bg=INK, fg=PAPER, anchor='w', justify='left',
                               font=('Segoe UI', -16), height=2)
        self.status.pack(side='bottom', fill='x')
        self.activity = tk.Label(self.body, width=1, bg='#102638', fg=GOLD, anchor='w', padx=6,
                                 font=('Segoe UI', -15, 'bold'))
        self.activity.pack(side='bottom', fill='x')
        self.view = tk.Canvas(self.body, bg=INK, highlightthickness=0, height=1, width=1)
        self.view.pack(fill='both', expand=True)
        self.scroll = tk.Scrollbar(self.body, command=self.view.yview)
        self.view.config(yscrollcommand=self.scroll.set)
        self.grid = tk.Frame(self.view, bg=INK)
        self.window = self.view.create_window(0, 0, anchor='nw', window=self.grid)
        for i in range(3):
            self.grid.columnconfigure(i, weight=1, uniform='col')
        self.view.bind('<Configure>', self.resize)
        root.bind('<MouseWheel>', lambda e: self.view.yview_scroll(-80 if e.delta > 0 else 80, 'units'))
        root.bind('<Key-p>', lambda _: self.toggle(self.cursor))
        root.bind('<F2>', lambda _: self.edit_titles())
        root.protocol('WM_DELETE_WINDOW', self.close)
        root.bind('<Escape>', lambda _: self.close())
        root.bind('<F5>', lambda _: self.refresh())
        root.bind('<Return>', lambda _: self.invoke(self.cursor))
        for name, delta in [('Left', -1), ('Right', 1), ('Up', -3), ('Down', 3)]:
            root.bind('<'+name+'>', lambda _, d=delta: self.move(d))
        self.refresh()
        self.tick()
        self.clock()
        root.after(120000, self.periodic)

    def show_titles(self):
        self.root.title('  /  '.join(self.titles))
        for label, title in zip(self.heading, self.titles):
            label.config(text=title, cursor='hand2')

    def save(self, titles, parked):
        try:
            self.prefs.parent.mkdir(exist_ok=True)
            tmp = self.prefs.with_suffix('.tmp')
            tmp.write_text(json.dumps(dict(title=titles[0], subtitle=titles[1],
                                           parked=sorted(parked), plays=self.plays), ensure_ascii=False), 'utf-8')
            tmp.replace(self.prefs)
        except OSError as exc:
            messagebox.showerror('Préférences', str(exc), parent=self.dialog or self.root)
            return False
        self.titles, self.parked = titles, parked
        self.show_titles()
        return True

    def edit_titles(self):
        if self.dialog:
            return
        win = self.dialog = tk.Toplevel(self.root, bg=INK)
        win.title('Modifier les titres')
        win.transient(self.root)
        fields = []
        for name, value in zip(('Titre principal', 'Sous-titre'), self.titles):
            tk.Label(win, text=name, bg=INK, fg=MINT, font=('Segoe UI', -17)).pack(anchor='w', padx=16)
            entry = tk.Entry(win, font=('Segoe UI', -20), width=36)
            entry.insert(0, value)
            entry.pack(padx=16, pady=8)
            fields.append(entry)
        def close(*_):
            self.dialog = None
            win.destroy()
        def apply(*_):
            if self.save([e.get().strip() or d for e,d in zip(fields, DEFAULTS)], self.parked):
                close()
        tk.Button(win, text='Enregistrer', command=apply, bg=MINT, fg=INK,
                  font=('Segoe UI', -17, 'bold')).pack(pady=10)
        win.bind('<Return>', apply)
        win.bind('<Escape>', close)
        win.protocol('WM_DELETE_WINDOW', close)
        win.grab_set()
        fields[0].focus_set()
        fields[0].selection_range(0, 'end')

    def toggle(self, key):
        key = key.removeprefix("pull:")
        if key in self.cards and self.save(self.titles, self.parked ^ {key}):
            self.draw()
            self.status.config(text=team(key) + (' · Sans mandat' if key in self.parked else ' · Réactivée'))

    def resize(self, event):
        self.rows = max(1, event.height // 80)
        current = self.cursor.removeprefix('pull:')
        if current in self.cards and not self.on_reserve:
            pages, _ = paginate(self.states, self.parked, self.rows*3, self.plays)
            self.page = next((i for i,p in enumerate(pages) if current in p), self.page)
        self.status.config(wraplength=event.width)
        self.draw()

    def button(self, parent, key, text, size=16):
        b = tk.Button(parent, text=text, relief='flat', borderwidth=0, highlightthickness=0,
                      padx=6, pady=6, cursor='hand2', font=('Segoe UI', -size, 'bold'),
                      bg=PANEL, fg=PAPER, activebackground=MINT, activeforeground=INK,
                      disabledforeground='#b9cedb', command=lambda: self.invoke(key))
        self.buttons[key] = b
        b.bind('<Enter>', lambda _: self.point(key))
        b.bind('<Leave>', lambda _: self.point(None))
        return b

    def point(self, key):
        previous, self.hover = self.hover, key
        self.paint({k for k in (previous, key) if k in self.visible})
        self.show_activity()

    def clock(self):
        self.show_activity()
        self.root.after(250, self.clock)

    def show_activity(self):
        now = time.monotonic()
        notes = []
        if self.hover in self.buttons:
            key = self.hover.removeprefix('pull:')
            branch = ws.FLAT if key in ('solo','split') else key
            state = self.states.get(branch)
            error = self.failures.get(branch) or (state.error if state else '')
            label = self.buttons[self.hover]['text'].replace('\n', ' ')
            if state:
                label = team(branch) + ' · ' + label
            if error:
                label += ' · ' + error.replace('\n', ' ')[-85:]
            elif self.buttons[self.hover]['state'] == 'disabled' and branch not in self.busy:
                if state and self.hover.startswith('pull:') and not state.next_commit:
                    label += ' · Aucun commit à tirer'
                elif self.active:
                    label += ' · ' + team(self.active) + ' en cours'
                elif self.scanning:
                    label += ' · Synchronisation en cours'
                else:
                    label += ' · Indisponible'
            notes.append(label)
        for key, action in self.busy.items():
            elapsed = int(now - self.started.setdefault(key, now))
            notes.append(f'{team(key)} · {action} {elapsed}s')
        if self.scanning:
            notes.append(f'{self.sync_note} · {now-self.sync_start:.1f}s')
        elif self.sync_note:
            notes.append(self.sync_note)
        self.activity.config(text='     |     '.join(notes))

    def labels(self, branch):
        state = self.states.get(branch)
        if not state:
            return '…', '…', '?'
        action = self.busy.get(branch, state.action)
        if action == 'Pull…':
            action = state.action
        revision = state.head or (state.target if state.action == 'Installer' else '')
        local = f'{action} #{revision[:7]}' if revision else action
        pull = ('Pull…' if self.busy.get(branch) == 'Pull…' else 'Pull')
        remote = f'{pull} #{state.next_commit[:7]}' if state.next_commit else 'À jour' if state.behind == 0 else '—'
        return local, remote, str(state.behind) if state.behind is not None else '—'

    def draw(self):
        lag = f' +{self.lag}' if self.lag else ''
        self.buttons['update'].config(text=f'Lanceur{lag}\n' + self.busy.get('update','Mettre à jour'))
        self.buttons['refresh'].config(text='En cours…' if self.scanning else 'Actualiser')
        self.buttons['fairlady'].config(text='Audio\n' + self.busy.get('fairlady','Fairlady'))
        for mode in ('solo', 'split', ws.MAIN):
            branch = ws.MAIN if mode == ws.MAIN else ws.FLAT
            local, remote, lag = self.labels(branch)
            name = 'MAIN' if branch == ws.MAIN else mode.title()
            size = 13 if self.view.winfo_width() < 1100 else 15
            self.buttons[mode].config(text=f'{name} · Retard {lag}\n{local}', font=('Segoe UI', -size, 'bold'))
            self.buttons['pull:'+mode].config(text=remote)
        usb = self.busy.get('quest') or self.quest_label or 'Déployer USB'
        if self.view.winfo_width() < 1150:
            usb = usb.replace(' par USB', '').replace('Stéréo OK · ', '')
        self.buttons['quest'].config(text=f'Quest 3S {self.quest_version}\n{usb}')
        self.buttons['rubin'].config(text='Rubin · Quest\n' + self.busy.get('rubin','Déployer USB'))
        mats = ('Boue', 'Neige', 'Eau', 'Mousse')
        profiles = ('Complet', 'Sans immeuble', 'Sans arbres', 'Sans végétation', 'Terrain et véhicules')
        self.settings.config(text=f'Solo et Split · Manette requise      X   {mats[self.material]}      Y   {profiles[self.profile]}      Start   Mode en jeu')
        pages, reserve = paginate(self.states, self.parked, self.rows*3, self.plays)
        self.has_reserve = bool(reserve)
        self.last = len(pages)-1
        self.page = self.last if self.on_reserve and reserve else min(self.page, self.last)
        self.on_reserve = bool(reserve) and self.page == self.last
        cards = pages[self.page]
        self.section.config(text='SANS MANDAT' if self.on_reserve else 'ÉQUIPES  /  VR SOLO')
        self.count.config(text=f'{self.page+1} / {self.last+1}')
        self.buttons['park'].config(text='Équipes actives' if self.on_reserve else f'Sans mandat  ·  {len(reserve)}')
        if cards != self.cards:
            for key in self.cards:
                self.tiles[key][0].grid_forget()
            self.view.yview_moveto(0)
            self.cards = cards
        width, height = self.view.winfo_width(), self.view.winfo_height()
        rows = max(1, (len(cards)+2)//3)
        extent = max(height, rows*80)
        if extent > height and not self.scroll.winfo_manager():
            self.scroll.pack(side='right', fill='y', before=self.view)
        elif extent <= height and self.scroll.winfo_manager():
            self.scroll.pack_forget()
        self.view.itemconfigure(self.window, width=width, height=extent)
        self.view.config(scrollregion=(0, 0, width, extent), yscrollincrement=1)
        if extent == height:
            self.view.yview_moveto(0)
        for i in range(max(rows, self.grid.grid_size()[1])):
            self.grid.rowconfigure(i, weight=int(i < rows), uniform='row' if i < rows else '')
        for i, key in enumerate(cards):
            if key not in self.tiles:
                tile = tk.Frame(self.grid, bg='#102638')
                title = tk.Label(tile, bg='#102638', fg=MINT, font=('Segoe UI', -16, 'bold'))
                title.pack(fill='x')
                self.tiles[key] = tile, title
                for widget in (title, self.button(tile, key, ''), self.button(tile, 'pull:'+key, '')):
                    widget.bind('<Button-3>', lambda _, k=key: self.toggle(k))
                for k in (key, 'pull:'+key):
                    self.buttons[k].config(width=1, height=2, pady=0, padx=1)
                    self.buttons[k].pack(side='left', expand=True, fill='both', padx=1)
            tile, title = self.tiles[key]
            local, remote, lag = self.labels(key)
            problem = key in self.failures or self.states[key].error
            tag = 'Échec · ' if problem else ''
            title.config(text=f'{tag}{team(key)}   ·   Retard {lag}', fg='#ffadad' if problem else MINT)
            size = min(21, max(16, width//60), max(16, extent//rows//5))
            for k, label in ((key, local), ('pull:'+key, remote)):
                self.buttons[k].config(text=label.replace(' #', '\n#'), font=('Segoe UI', -size, 'bold'))
            tile.grid(row=i//3, column=i%3, sticky='nsew', padx=3, pady=3)
        self.nav = [['edit','update','refresh','quit']]
        for row in (0, 2):
            self.nav.append([k for _,_,entries in self.groups for k,_ in entries[row:row+2]])
        self.nav.append(['park','prev','next'])
        self.nav.extend([k for card in cards[i:i+3] for k in (card, 'pull:'+card)] for i in range(0,len(cards),3))
        self.visible = [k for row in self.nav for k in row]
        self.visible.extend(['pull:solo', 'pull:split', 'pull:'+ws.MAIN])
        if self.cursor not in self.visible:
            self.cursor = cards[0] if cards else 'solo'
        self.started = {k:v for k,v in self.started.items() if k in self.busy}
        if self.hover not in self.visible:
            self.hover = None
        self.paint()
        self.show_activity()

    def paint(self, keys=None):
        for key in (self.visible if keys is None else keys):
            base = key.removeprefix('pull:')
            branch = ws.FLAT if base in ('solo', 'split') else base
            disabled = False
            if branch in (ws.MAIN, ws.FLAT) or branch in self.states:
                state = self.states.get(branch)
                disabled = (not state or branch in self.busy
                            or (not state.next_commit if key.startswith('pull:') else
                                self.active is not None and state.action == 'Jouer'))
            elif key in ('quest','rubin','museum','voxel','race-report'):
                disabled = self.active is not None or self.scanning
            elif key in ('fairlady','face'):
                disabled = self.active is not None
            elif key in ('prev','next'):
                disabled = not self.last
            elif key == 'park':
                disabled = not self.has_reserve or not self.last
            elif key in ('update','refresh'):
                disabled = self.scanning or bool(self.busy)
            disabled = disabled or 'update' in self.busy
            accent = {'quest':'#144a49','rubin':'#144a49',ws.MAIN:'#174664',
                      'museum':'#352e53','voxel':'#352e53','race-report':'#352e53','usb-log':'#352e53'}.get(key,PANEL)
            if key.startswith('pull:'):
                accent = '#493b25'
            running = branch in self.busy and (key.startswith('pull:') == (self.busy[branch] == 'Pull…'))
            if branch in self.failures or (branch in self.states and self.states[branch].error):
                accent = '#853648'
            if running:
                accent = '#995607'
            selected = self.cursor == key and not disabled
            color = MINT if selected else accent
            if key == self.hover and not running:
                color = '#405263' if disabled else GOLD
            self.buttons[key].config(bg=color, fg=INK if color in (MINT, GOLD) else PAPER,
                                     activebackground=GOLD, activeforeground=INK,
                                     disabledforeground=PAPER if running else '#b9cedb',
                                     cursor='hand2' if not disabled else 'arrow',
                                     state='disabled' if disabled else 'normal')

    def submit(self, job, done):
        future = self.pool.submit(job)
        future.add_done_callback(lambda f: self.events.put((done, f)))

    def periodic(self):
        if not self.busy and not self.scanning:
            self.refresh()
        self.root.after(120000, self.periodic)

    def refresh(self):
        if self.scanning or self.busy:
            return
        self.scanning = True
        self.sync_start = time.monotonic()
        self.sync_note = 'Lecture locale'
        self.local_elapsed = None
        self.failures.clear()
        self.status.config(text='A  Choisir     B  Quitter     F5  Actualiser     Clic droit / P / RB  Changer le mandat')
        self.touched.clear()
        self.targets.clear()
        previous = self.states.copy()
        self.draw()

        def publish(data):
            fresh, stage = data
            for key in self.touched:
                if key in self.states:
                    fresh[key] = self.states[key]
            changed = self.states != fresh
            self.states = fresh
            self.sync_note = stage
            if changed and self.scanning:
                self.draw()
            else:
                self.show_activity()
            if self.local_elapsed is None:
                self.local_elapsed = time.monotonic() - self.sync_start

        def scan():
            paths = ws.local_heads()
            refs = ws.remote_refs()
            refs.pop(quest.BRANCH, None)
            local = ws.snapshot(refs, paths, previous)
            self.events.put((publish, (local.copy(), 'Git · réseau')))
            if self.closing:
                return
            ws.sync_refs()
            refs = ws.remote_refs()
            if not refs:
                raise RuntimeError('Aucune équipe trouvée')
            target = refs.pop(quest.BRANCH, None)
            changes = {k:v for k,v in refs.items() if k not in local or local[k].target != v}
            fresh = {k:v for k,v in local.items() if k in refs}
            if changes:
                self.events.put((publish, (local.copy(), f'Git · {len(changes)} branche(s) modifiée(s)')))
                fresh.update(ws.snapshot(changes, paths, local))
            version = ''
            if target:
                try:
                    version = quest.revision(target)
                except (RuntimeError, OSError):
                    pass
            return fresh, ws.launcher_lag(), target, version, len(changes)

        def complete(f):
            self.scanning = False
            if self.closing:
                return
            elapsed = time.monotonic() - self.sync_start
            if f.exception():
                self.sync_note = f'Synchro échouée · {elapsed:.2f}s · données locales'
                self.status.config(text=str(f.exception())[-180:])
            else:
                fresh, self.lag, target, self.quest_version, count = f.result()
                if target != self.quest_target:
                    self.quest_label = 'Mise à jour USB' if self.quest_sent and self.quest_sent != target else ''
                self.quest_target = target
                self.targets = {k:state.target for k,state in fresh.items()}
                publish((fresh, f'Local {self.local_elapsed*1000:.0f} ms · Synchro {elapsed:.2f} s · {count} modifiée(s)'))
                for key in self.touched:
                    self.reconcile(key)
            self.draw()
        self.submit(scan, complete)

    def reconcile(self, key):
        # A local click and a fetch can finish in either order. Recompute only
        # this branch, using the new local HEAD and the latest remote tip.
        current = self.states.get(key)
        target = self.targets.get(key)
        if not current or not target or target == current.target or key in self.busy or self.scanning:
            return

        def finish(f):
            if self.states.get(key) is current and key not in self.busy and self.targets.get(key) == target:
                if f.exception():
                    self.failures[key] = str(f.exception())
                else:
                    self.states[key] = f.result()
                self.draw()

        self.submit(lambda: ws.inspect(key, current.path, target), finish)

    def update_launcher(self):
        def stage(name):
            self.busy['update'] = name + '…'
            self.status.config(text=f'OASIS · integration · {name}…')
            self.draw()

        def done(f):
            if f.exception():
                self.busy.pop('update')
                self.status.config(text=str(f.exception())[-180:])
                self.draw()
                messagebox.showerror('Mise à jour du lanceur', str(f.exception()), parent=self.root)
                return
            stage('Restart')
            self.restart = True
            self.root.after(200, self.root.destroy)

        stage('Pull')
        self.submit(lambda: ws.update_launcher(lambda name: self.events.put((stage, name))), done)

    def deploy_quest(self, report=False, rubin=False):
        self.active = slot = 'rubin' if rubin else 'quest'

        def stage(label):
            self.progress(slot, label)
            self.status.config(text='Quest 3S · ' + label)

        job = quest.Deployment(lambda label: self.events.put((stage, label)), rubin=rubin)
        operation = {'voxel': job.strata, 'rubin': job.race_report, True: job.report, False: job.run}[report]

        def finish(f):
            error = f.exception()
            if job.version and not rubin:
                self.quest_version, self.quest_target = job.version, job.target
            if isinstance(error, quest.Retry):
                stage('En attente · OK pour reprendre')
                if messagebox.askokcancel('OASIS · Quest 3S', str(error), parent=self.root):
                    stage('Reprise…')
                    self.submit(operation, finish)
                    return
            self.busy.pop(slot, None)
            self.active = None
            if error:
                if not report and not rubin:
                    self.quest_label = 'Réessayer par USB'
                if isinstance(error, quest.Retry):
                    self.status.config(text='Opération USB arrêtée · Journal USB disponible')
                    try:
                        quest.log('Annulation depuis le lanceur')
                    except OSError:
                        pass
                else:
                    self.status.config(text='Quest 3S · ' + str(error)[-140:])
                    messagebox.showerror('OASIS · Quest 3S', str(error), parent=self.root)
            elif report:
                name = {'voxel': 'strates', 'rubin': 'rubin', True: 'musee'}[report]
                self.status.config(text=f'{f.result()} · .oasis-local/quest3s-{name}.csv')
                try:
                    os.startfile(str(quest.journal().parent))
                except OSError:
                    pass
            elif rubin:
                self.status.config(text='Rubin · Première image soumise. Débranche quand le menu apparaît.')
            else:
                self.quest_sent = job.target
                self.quest_label = 'Stéréo OK · Redéployer'
                self.status.config(text='Quest 3S · Première image soumise. Débranche quand le portail apparaît.')
            self.draw()

        stage('Préparation…')
        self.submit(operation, finish)

    def invoke(self, key, port=None):
        if self.buttons[key]['state'] == 'disabled':
            return
        self.cursor = key
        if key == 'quest':
            return self.deploy_quest()
        if key == 'rubin':
            return self.deploy_quest(rubin=True)
        if key == 'race-report':
            return self.deploy_quest(report='rubin', rubin=True)
        if key == 'voxel':
            return self.deploy_quest(report='voxel')
        if key == 'museum':
            return self.deploy_quest(report=True)
        if key == 'packaging':
            try:
                folder = ws.prepare_packaging()
                os.startfile(str(folder))
                self.status.config(text=f"90's simulator · {folder}")
            except (OSError, RuntimeError) as error:
                self.status.config(text=str(error)[-170:])
                messagebox.showerror("90's simulator", str(error), parent=self.root)
            self.draw()
            return
        if key == 'usb-log':
            try:
                if quest.journal().is_file():
                    os.startfile(str(quest.journal()))
                else:
                    self.status.config(text='Le journal USB sera créé au premier déploiement.')
            except OSError as error:
                self.status.config(text=str(error)[-170:])
            return
        if key == 'quit':
            return self.close()
        if key == 'update':
            return self.update_launcher()
        if key == 'refresh':
            return self.refresh()
        if key == 'edit':
            return self.edit_titles()
        if key == 'park':
            self.page = 0 if self.on_reserve else self.last
            self.on_reserve = False
            self.draw()
            return
        if key in ('prev', 'next'):
            self.on_reserve = False
            self.page = (self.page + (1 if key == 'next' else -1)) % (self.last+1)
            self.draw()
            return
        if key == 'face':
            face_tool.open_window(self.root, self.states.get('team/social'))
            return
        if key == 'fairlady':
            self.active = key
            def done(f):
                self.busy.pop(key, None)
                self.active = None
                if f.exception():
                    messagebox.showerror('Fairlady', str(f.exception()), parent=self.root)
                self.status.config(text='Fairlady · ' + ('Erreur' if f.exception() else 'Fermé'))
                self.draw()
            def stage(label):
                self.progress(key, label)
                self.status.config(text='Fairlady · ' + label)
            stage('Préparation…')
            self.submit(lambda: ws.run_fairlady(lambda label: self.events.put((stage, label))), done)
            return
        pulling = key.startswith('pull:')
        key = key.removeprefix('pull:')
        mode = key
        if mode in ('solo', 'split'):
            key = ws.FLAT
        state = self.states[key]
        if state.error:
            self.status.config(text=state.error[-180:])
            return
        if self.scanning:
            self.touched.add(key)
        self.failures.pop(key, None)
        action = 'Pull' if pulling else state.action
        play = action == 'Jouer'
        choice = None
        if play:
            if self.active:
                return
            if key == ws.FLAT:
                pads = [p for p, _ in self.pads.poll()]
                if not pads:
                    self.status.config(text='Branche une manette XInput pour jouer en Flat.')
                    return
                player = port if port in pads else pads[0]
                choice = 1000 + (mode == 'split') + 2*self.material + 8*self.profile + 40*(player+1)
            self.active = key

        def work():
            if action in ('Installer', 'Pull'):
                ws.advance(key, state)
            elif action in ('Compiler', 'Jouer'):
                ws.execute(key, state, play, choice,
                           lambda update: self.events.put((self.flat_progress, update)))
            else:
                raise RuntimeError(state.error)
            return ws.inspect(key, state.path, state.target)

        def done(f):
            self.busy.pop(key)
            if play:
                self.active = None
            if f.exception():
                self.failures[key] = str(f.exception())
                if isinstance(f.exception(), ws.InvalidBuild):
                    self.states[key] = replace(state, action='Compiler')
                self.status.config(text=f'Échec · {team(key)} · {str(f.exception())[-165:]}')
                if play and key == ws.FLAT:
                    messagebox.showerror('OASIS · Flat', str(f.exception()), parent=self.root)
            else:
                self.states[key] = f.result()
                if play and key not in (ws.FLAT, ws.MAIN):
                    self.plays[key] = self.plays.get(key, 0) + 1
                    self.save(self.titles, self.parked)
                    pages, _ = paginate(self.states, self.parked, self.rows*3, self.plays)
                    if self.cursor == key:
                        self.page = next(i for i, page in enumerate(pages) if key in page)
                self.status.config(text=f'{team(key)} · {action} terminé · {state.path}')
            self.reconcile(key)
            self.draw()
        self.progress(key, action)
        self.submit(work, done)

    def flat_progress(self, update):
        label, pid = update
        self.busy[ws.FLAT] = label
        self.draw()
        if pid and self.root.focus_displayof():
            # Only the foreground launcher can reliably give the game focus.
            # Never activate another checkout or steal focus after Alt+Tab.
            user = ct.windll.user32
            find = user.FindWindowW
            find.restype = ct.c_void_p
            hwnd = ct.c_void_p(find('OASIS.Output', None))
            owner = ct.c_ulong()
            if hwnd and user.GetWindowThreadProcessId(hwnd, ct.byref(owner)) and owner.value == pid:
                if not user.IsWindowVisible(hwnd) or user.IsIconic(hwnd):
                    user.ShowWindowAsync(hwnd, 9)  # SW_RESTORE
                user.SetForegroundWindow(hwnd)

    def progress(self, key, action):
        if action == 'Jouer' and key == ws.FLAT:
            action = 'Préparation…'
        self.busy[key] = {'Installer':'Installation…', 'Pull':'Pull…', 'Compiler':'Compilation…',
                          'Jouer':'En jeu'}.get(action, action)
        self.draw()

    def move(self, d):
        # Dock pairs are stacked. VR pairs share a row.
        base = self.cursor.removeprefix('pull:')
        stacked = ('solo', 'split', ws.MAIN)
        current = base if base in stacked else self.cursor
        row = next(i for i, keys in enumerate(self.nav) if current in keys)
        col = self.nav[row].index(current)
        if d == 3 and current in stacked and self.cursor == current:
            self.cursor = 'pull:' + current
        elif d == -3 and current != self.cursor:
            self.cursor = current
        elif abs(d) == 3:
            new = max(0, min(row + d//3, len(self.nav)-1))
            col = int((col+0.5)*len(self.nav[new])/len(self.nav[row]))
            if current == 'solo' and d < 0:
                col = 1
            if current == 'update' and d > 0:
                col = 0
            self.cursor = self.nav[new][col]
            if d < 0 and self.cursor in stacked:
                self.cursor = 'pull:' + self.cursor
        else:
            col = max(0, min(col+d, len(self.nav[row])-1))
            target = self.nav[row][col]
            self.cursor = 'pull:'+target if current != self.cursor and target in stacked else target
        self.draw()
        current = self.cursor.removeprefix('pull:')
        if current in self.cards and len(self.cards) > self.rows*3:
            y = self.cards.index(current)//3 * 80
            top = self.view.canvasy(0)
            if y < top or y+80 > top+self.view.winfo_height():
                self.view.yview_moveto(y/(80*((len(self.cards)+2)//3)))

    def tick(self):
        while not self.events.empty():
            fn, arg = self.events.get()
            fn(arg)
        if self.restart:
            return
        for port, edges in self.pads.poll():
            if self.dialog or not edges or not self.root.focus_displayof():
                continue
            if edges & 0x2000:
                self.close()
                if not self.busy:
                    return
                continue
            if edges & 0x0200:
                self.toggle(self.cursor)
            elif edges & 0x1000:
                quitting = self.cursor == "quit" and not self.busy
                self.invoke(self.cursor, port)
                if quitting:
                    return
            elif edges & 0xc000:
                self.material = (self.material + bool(edges & 0x4000)) % 4
                self.profile = (self.profile + bool(edges & 0x8000)) % 5
                self.draw()
            else:
                for mask, d in [(1,-3),(2,3),(4,-1),(8,1)]:
                    if edges & mask:
                        self.move(d)
                        break
        self.root.after(48, self.tick)

    def close(self):
        if self.busy:
            self.status.config(text='Ferme la partie ou attends la fin des tâches avant de quitter.')
            return
        self.closing = True
        self.root.destroy()


if __name__ == '__main__':
    mutex = ct.windll.kernel32.CreateMutexW
    mutex.restype = ct.c_void_p
    handle = mutex(None, False, 'Local\\OASIS.Integration.Launcher')
    if not handle or ct.windll.kernel32.GetLastError() == 183:
        messagebox.showinfo('OASIS', 'Lanceur déjà actif ou inaccessible.')
    else:
        app = tk.Tk()
        launcher = Launcher(app)
        app.mainloop()
        if launcher.restart:
            # The batch file waits for process exit, including mutex release.
            if '--batch' in sys.argv:
                sys.exit(42)
            ct.windll.kernel32.CloseHandle(ct.c_void_p(handle))
            os.execv(sys.executable, [sys.executable, str(ws.ROOT / 'launcher.py')])
