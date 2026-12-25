"""OASIS • Montréal 1994"""
import ctypes as ct
from concurrent.futures import ThreadPoolExecutor
import os
import queue
import sys
import tkinter as tk
from tkinter import messagebox
import workshops as ws
import quest_usb as quest
import face_tool

INK, PANEL, PAPER, MINT, GOLD = '#0d1e21', '#203f40', '#f3f0d7', '#92cdb4', '#fbbc3d'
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
        root.title('OASIS   /   Montréal 1994')
        root.configure(bg=INK)
        root.geometry(f'{min(1150,root.winfo_screenwidth()-60)}x{min(870,root.winfo_screenheight()-90)}')
        root.minsize(760, 520)
        self.pool = ThreadPoolExecutor(max_workers=12)
        self.events = queue.SimpleQueue()
        self.states, self.busy, self.buttons = {}, {}, {}
        self.active = None
        self.quest_version = ''
        self.quest_target = self.quest_sent = None
        self.quest_label = ''
        self.lag = None
        self.restart = False
        self.scanning = False
        self.pads = Pads()
        self.material = self.profile = 0
        self.cursor = 'solo'
        self.page = 0
        self.visible = []
        tk.Frame(root, height=6, bg=GOLD).pack(fill='x')
        self.body = tk.Frame(root, bg=INK)
        self.body.pack(fill='both', expand=True, padx=24, pady=10)
        top = tk.Frame(self.body, bg=INK)
        top.pack(fill='x')
        tk.Label(top, text='OASIS', bg=INK, fg=PAPER, font=('Segoe UI Black', 24)).pack(side='left')
        tk.Label(top, text='   MONTRÉAL   /   1994', bg=INK, fg=MINT,
                 font=('Segoe UI', 10, 'bold')).pack(side='left')
        self.button(top, 'quit', 'Quitter').pack(side='right', padx=4)
        self.button(top, 'refresh', 'Actualiser').pack(side='right', padx=4)
        self.button(top, 'update', '').pack(side='right', padx=4)
        self.flat = self.label('FLAT   /   ATELIER AUDIO')
        row = tk.Frame(self.body, bg=INK)
        row.pack(fill='x')
        for key in ('solo', 'split'):
            self.button(row, key, key.upper(), 15).pack(side='left', expand=True, fill='both', padx=4)
        self.button(row, 'fairlady', 'FAIRLADY', 15).pack(side='left', expand=True, fill='both', padx=4)
        self.button(row, 'face', 'VISAGE', 15).pack(side='left', expand=True, fill='both', padx=4)
        self.settings = self.label('', 10)
        self.button(self.body, 'packaging', "90's simulator · Jaquettes DVD", 10).pack(anchor='w', pady=(0, 3))
        vr_header = tk.Frame(self.body, bg=INK)
        vr_header.pack(fill='x', pady=3)
        tk.Label(vr_header, text='VR SOLO', bg=INK, fg=MINT,
                 font=('Segoe UI', 12, 'bold')).pack(side='left')
        self.button(vr_header, 'usb-log', 'Journal USB', 9).pack(side='right', padx=4)
        self.button(vr_header, 'voxel', 'Rapport voxel', 9).pack(side='right', padx=4)
        self.button(vr_header, 'race-report', 'Rapport Rubin', 9).pack(side='right', padx=4)
        self.button(vr_header, 'museum', 'Rapport musée', 9).pack(side='right', padx=4)
        self.grid = tk.Frame(self.body, bg=INK)
        self.grid.pack(fill='both', expand=True)
        for i in range(3):
            self.grid.columnconfigure(i, weight=1, uniform='col')
        self.rows = 5 if root.winfo_screenheight() >= 850 else 3
        for i in range(self.rows):
            self.grid.rowconfigure(i, weight=1, uniform='row')
        bottom = tk.Frame(self.body, bg=INK)
        bottom.pack(fill='x', pady=4)
        self.button(bottom, 'next', 'Page suivante  ›').pack(side='right')
        self.button(bottom, 'prev', '‹').pack(side='right', padx=4)
        self.status = tk.Label(bottom, bg=INK, fg=PAPER, anchor='w', justify='left',
                               wraplength=530, font=('Segoe UI', 10))
        self.status.pack(fill='x', expand=True)
        root.protocol('WM_DELETE_WINDOW', self.close)
        root.bind('<Escape>', lambda _: self.close())
        root.bind('<F5>', lambda _: self.refresh())
        root.bind('<Return>', lambda _: self.invoke(self.cursor))
        for name, delta in [('Left', -1), ('Right', 1), ('Up', -3), ('Down', 3)]:
            root.bind('<'+name+'>', lambda _, d=delta: self.move(d))
        self.refresh()
        self.tick()
        root.after(120000, self.periodic)

    def label(self, text, size=12):
        widget = tk.Label(self.body, text=text, bg=INK, fg=MINT, anchor='w',
                          font=('Segoe UI', size, 'bold'))
        widget.pack(fill='x', pady=5)
        return widget

    def button(self, parent, key, text, size=10):
        b = tk.Button(parent, text=text, relief='flat', borderwidth=0, padx=12, pady=5,
                      cursor='hand2', font=('Segoe UI', size, 'bold'), bg=PANEL, fg=PAPER,
                      activebackground=MINT, activeforeground=INK, disabledforeground='#8da5a3',
                      command=lambda: self.invoke(key))
        self.buttons[key] = b
        return b

    def action_text(self, branch):
        state = self.states.get(branch)
        if not state:
            return '…'
        action = self.busy.get(branch, state.action)
        if state.behind is None:
            return action
        plural = 's' if state.behind != 1 else ''
        return f'{state.behind} commit{plural}   ·   {action}'

    def draw(self):
        lag = f' · +{self.lag}' if self.lag else ''
        action = self.busy.get('update', 'Pull | Compile | Restart')
        self.buttons['update'].config(text=f'Lanceur{lag} · {action}')
        self.flat.config(text='FLAT  ·  MANETTE REQUISE POUR SOLO ET SPLIT        /        ATELIER AUDIO')
        self.buttons['fairlady'].config(text='FAIRLADY   ·   ' + self.busy.get('fairlady', 'Ouvrir'))
        for mode in ('solo', 'split'):
            self.buttons[mode].config(text=f'{mode.upper()}   ·   {self.action_text(ws.FLAT)}')
        mats = ('Boue', 'Neige', 'Eau', 'Mousse')
        profiles = ('Complet', 'Sans immeuble', 'Sans arbres', 'Sans végétation', 'Terrain et véhicules')
        self.settings.config(text=f'X   {mats[self.material]}       Y   {profiles[self.profile]}       •       Start en jeu pour changer de mode')
        vr = sorted(((k, v) for k, v in self.states.items() if k not in (ws.MAIN, ws.FLAT, quest.BRANCH)), key=ws.order)
        # Fixed shortcuts always occupy the first row, including on small screens.
        fixed = 3 if ws.MAIN in self.states else 2
        n = self.rows*3-fixed
        self.last = max(0, (len(vr)-1)//n)
        self.page = min(self.page, self.last)
        for key, button in self.buttons.items():
            if key == ws.MAIN or key.startswith('team/'):
                button.grid_forget()
        self.visible = ['solo', 'split', 'fairlady', 'face']
        if 'quest' not in self.buttons:
            self.button(self.grid, 'quest', '')
        version = '  ·  ' + self.quest_version if self.quest_version else ''
        usb = self.busy.get('quest') or self.quest_label or 'Déployer par USB'
        self.buttons['quest'].config(text=f'QUEST 3S{version}\n{usb}')
        self.buttons['quest'].grid(row=0, column=0, sticky='nsew', padx=4, pady=3)
        self.visible.append('quest')
        if 'rubin' not in self.buttons:
            self.button(self.grid, 'rubin', '')
        self.buttons['rubin'].config(text='RUBIN  ·  QUEST 3S' + chr(10) + self.busy.get('rubin', 'Déployer par USB'))
        self.buttons['rubin'].grid(row=0, column=1, sticky='nsew', padx=4, pady=3)
        self.visible.append('rubin')
        if ws.MAIN in self.states:
            if ws.MAIN not in self.buttons:
                self.button(self.grid, ws.MAIN, '')
            self.buttons[ws.MAIN].config(text=f'{team(ws.MAIN)}\n{self.action_text(ws.MAIN)}')
            self.buttons[ws.MAIN].grid(row=0, column=2, sticky='nsew', padx=4, pady=3)
            self.visible.append(ws.MAIN)
        for i, (key, _) in enumerate(vr[self.page*n:(self.page+1)*n], fixed):
            if key not in self.buttons:
                self.button(self.grid, key, '')
            b = self.buttons[key]
            b.config(text=f'Équipe {team(key)}\n{self.action_text(key)}')
            b.grid(row=i//3, column=i%3, sticky='nsew', padx=4, pady=3)
            self.visible.append(key)
        self.buttons['next'].config(text=f'{self.page+1} / {self.last+1}   ›')
        if self.last:
            self.visible.extend(['prev', 'next'])
        self.visible.extend(['update', 'refresh', 'quit', 'usb-log', 'museum', 'voxel', 'race-report', 'packaging'])
        if self.cursor not in self.visible:
            self.cursor = 'solo'
        for key in self.visible + ['prev', 'next']:
            selected = self.cursor == key
            branch = ws.FLAT if key in ('solo', 'split') else key
            disabled = False
            if branch == ws.FLAT or branch in self.states:
                state = self.states.get(branch)
                disabled = (not state or self.scanning or branch in self.busy
                            or (self.active is not None and state.action == 'Jouer'))
            elif key in ('quest', 'rubin', 'museum', 'voxel', 'race-report'):
                disabled = self.active is not None or self.scanning
            elif key in ('fairlady', 'face'):
                disabled = self.active is not None
            elif key in ('prev', 'next'):
                disabled = not self.last
            elif key in ('update', 'refresh'):
                disabled = self.scanning or bool(self.busy)
            accent = {'quest': '#145650', 'rubin': '#692446', ws.MAIN: '#244778'}.get(key, PANEL)
            self.buttons[key].config(bg=GOLD if selected else accent, fg=INK if selected else PAPER,
                                     state='disabled' if disabled or 'update' in self.busy else 'normal')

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
        self.status.config(text='Vérification des branches…')
        self.draw()
        def discovered(f):
            if f.exception() or not f.result()[0]:
                self.scanning = False
                self.status.config(text=str(f.exception() or 'Aucune équipe trouvée')[-180:])
                self.draw()
                return
            teams, self.lag, version = f.result()
            target = teams.pop(quest.BRANCH, (None, None))[1]
            if target != self.quest_target:
                self.quest_label = 'Mettre à jour par USB' if self.quest_sent and self.quest_sent != target else ''
            self.quest_target, self.quest_version = target, version
            if not teams:
                self.states = {}
                self.scanning = False
                self.status.config(text='Quest 3S · Prêt pour le déploiement USB')
                self.draw()
                return
            self.pending = len(teams)
            self.fresh = {}
            for key, (path, rev) in teams.items():
                def collect(result, k=key, p=path, r=rev):
                    self.fresh[k] = (ws.State(p, r, None, 'Bloqué', str(result.exception()))
                                     if result.exception() else result.result())
                    self.pending -= 1
                    if not self.pending:
                        self.states = self.fresh
                        self.scanning = False
                        self.status.config(text='Croix ou stick   ·   A choisir   ·   B quitter   ·   F5 actualiser')
                        self.draw()
                self.submit(lambda k=key,p=path,r=rev: ws.inspect(k,p,r), collect)
        def scan():
            teams = ws.catalog()
            version = ''
            if quest.BRANCH in teams:
                try:
                    version = quest.revision(teams[quest.BRANCH][1])
                except (RuntimeError, OSError):
                    pass  # A missing manifest must not hide other teams.
            return teams, ws.launcher_lag(), version
        self.submit(scan, discovered)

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
        if key in ('prev', 'next'):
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
        mode = key
        if mode in ('solo', 'split'):
            key = ws.FLAT
        state = self.states[key]
        if state.error:
            self.status.config(text=state.error[-180:])
            return
        play = state.action == 'Jouer'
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
            if state.action in ('Installer', 'Pull'):
                ws.advance(key, state)
            elif state.action in ('Compiler', 'Jouer'):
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
                self.status.config(text=f'{team(key)} · {str(f.exception())[-165:]}')
                if play and key == ws.FLAT:
                    messagebox.showerror('OASIS · Flat', str(f.exception()), parent=self.root)
            else:
                self.states[key] = f.result()
                self.status.config(text=f'{team(key)} · {state.path}')
            self.draw()
        self.progress(key, state.action)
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
        i = self.visible.index(self.cursor)
        if abs(d) == 3:
            if i < 3 and d < 0:
                self.cursor = 'update'
                return self.draw()
            if self.cursor == 'update' and d > 0:
                self.cursor = 'solo'
                return self.draw()
        self.cursor = self.visible[max(0, min(i+d, len(self.visible)-1))]
        self.draw()

    def tick(self):
        while not self.events.empty():
            fn, arg = self.events.get()
            fn(arg)
        if self.restart:
            return
        for port, edges in self.pads.poll():
            if not edges or not self.root.focus_displayof():
                continue
            if edges & 0x2000:
                self.close()
                if not self.busy:
                    return
                continue
            if edges & 0x1000:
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
