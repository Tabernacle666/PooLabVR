"""OASIS • Centre de développement"""
import ctypes as ct
from concurrent.futures import ThreadPoolExecutor
from dataclasses import replace
import json
import os
import queue
import sys
import time
from datetime import date
import tkinter as tk
from tkinter import messagebox
import workshops as ws
import world50_session as planet
import quest_usb as quest
import face_tool

INK, MINT = '#07121c', '#60ffc1'
DEFAULTS = ("90's simulator", "Centre de développement")


def week_id():
    return list(date.today().isocalendar()[:2])


NAMES = {'acuite': 'Acuité', 'capacites': 'Capacité', 'vegetation': 'Végétation', 'vehicules': 'Véhicules',
         'planete': 'Planète', 'planete-visites': 'Planète visites', 'ergo': 'Ergonomie', 'urbanisme-reception': 'Urbanisme réception',
         'urbanisme-ilot': 'Urbanisme îlot'}


def team(branch):
    if branch == ws.MAIN:
        return 'MAIN'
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
        width = min(1440, root.winfo_screenwidth()-60, (root.winfo_screenheight()-90)*16//9)
        root.geometry(f'{width}x{width*9//16}')
        root.minsize(900, 540)
        self.pool = ThreadPoolExecutor(max_workers=12)
        self.events = queue.SimpleQueue()
        self.states, self.busy = {}, {}
        self.active = None
        self.game = None
        self.stopping = False
        self.planet_watched = False
        self.planet_checked = False
        self.variants_checked = set()
        self.planet_paused = False
        self.quest_version = ''
        self.quest_target = self.quest_sent = None
        self.quest_label = ''
        self.lag = None
        self.restart = self.closing = False
        self.scanning = False
        self.sync_note = ''
        self.failures = {}
        self.touched = set()
        self.targets = {}
        self.pads = Pads()
        self.material = self.profile = 0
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
        self.dialog = None
        def names(key):
            values = config.get(key)
            return {v for v in values if isinstance(v,str)} if isinstance(values,list) else set()
        self.enabled = names('enabled')
        self.week = week_id()
        self.this_week = names('this_week') if config.get('week') == self.week else set()
        self.sound = config.get('sound', True)
        self.weekly = config.get('weekly', True)
        from dashboard import Dashboard
        self.ui = Dashboard(self, team)
        self.status = self.ui
        self.show_titles()
        root.protocol('WM_DELETE_WINDOW', self.close)
        self.refresh()
        self.tick()
        root.after(120000, self.periodic)

    def show_titles(self):
        self.root.title('  /  '.join(self.titles))
        self.draw()

    def draw(self):
        self.ui.invalidate()

    def show_activity(self):
        self.draw()

    def save(self, titles, parked):
        try:
            self.prefs.parent.mkdir(exist_ok=True)
            tmp = self.prefs.with_suffix('.tmp')
            tmp.write_text(json.dumps(dict(title=titles[0], subtitle=titles[1],
                                           parked=sorted(parked), plays=self.plays,
                                           enabled=sorted(self.enabled), week=self.week, this_week=sorted(self.this_week),
                                           sound=self.sound, weekly=self.weekly), ensure_ascii=False), 'utf-8')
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

    def reserved(self, key):
        state = self.states[key]
        return key in self.parked or (key not in self.enabled and
               (key == ws.MAIN or state.action == 'Installer'))

    def toggle(self, key):
        active = self.enabled.copy()
        parked = self.parked.copy()
        if self.reserved(key):
            self.enabled.add(key)
            parked.discard(key)
        else:
            self.enabled.discard(key)
            parked.add(key)
        if not self.save(self.titles, parked):
            self.enabled = active

    def available(self, key):
        if 'update' in self.busy:
            return False
        if key == 'stop':
            return self.game is not None and not self.stopping and self.game.poll() is None
        if key in ('update', 'refresh'):
            return not self.scanning and not self.blocking_tasks()
        if key in ('quest','rubin','museum','voxel','race-report'):
            return not self.active and not self.scanning
        if key in ('audio','face'):
            return not self.active
        if key in ('usb-log','packaging','quit','edit'):
            return True
        base = key.removeprefix('pull:').removeprefix('compile:')
        branch = ws.FLAT if base in ('solo','split') else base
        state = self.states.get(branch)
        if not state or branch in self.busy:
            return False
        if key.startswith('compile:'):
            return state.needs_compile or (branch == planet.TEAM and self.planet_paused)
        if key.startswith('pull:'):
            return bool(state.next_commit)
        return not (self.active and state.action == 'Jouer')

    def submit(self, job, done):
        future = self.pool.submit(job)
        future.add_done_callback(lambda f: self.events.put((done, f)))

    def blocking_tasks(self):
        return any(k != planet.TEAM or not self.planet_watched for k in self.busy)

    def periodic(self):
        if not self.blocking_tasks() and not self.scanning:
            self.refresh()
        self.root.after(120000, self.periodic)

    def refresh(self):
        if self.scanning or self.blocking_tasks():
            return
        self.scanning = True
        self.sync_start = time.monotonic()
        self.sync_note = 'Lecture locale'
        self.local_elapsed = None
        self.failures.clear()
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
            # Run from the local snapshot, even if the remote fetch fails.
            state = fresh.get(planet.TEAM)
            if state and state.head and not state.error and not self.planet_checked:
                self.planet_checked = True
                try:
                    self.planet_paused = planet.paused(state.path)
                    if planet.active(state.path):
                        self.watch_planet(state)
                    elif planet.interrupted(state):
                        self.watch_planet(state, start=True)
                except OSError as exc:
                    self.failures[planet.TEAM] = str(exc)
                    self.status.config(text=str(exc))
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
            for branch, state in local.items():
                if not state.head or state.error or branch in self.variants_checked:
                    continue
                self.variants_checked.add(branch)
                try:
                    planet.resume_variants(branch, state)
                except (OSError, RuntimeError) as exc:
                    # A variant failure does not invalidate the last playable build.
                    self.events.put((self.status.config, dict(text=str(exc))))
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

    def watch_planet(self, state, start=False):
        key = planet.TEAM
        if self.planet_watched:
            return
        child = planet.start(state) if start else None
        self.planet_watched = True
        self.busy[key] = 'Préparation 50 m…'
        if self.scanning:
            self.touched.add(key)
        self.draw()

        def finished(f):
            self.planet_watched = False
            self.busy.pop(key, None)
            if self.scanning:
                self.touched.add(key)
            try:
                self.states[key], self.planet_paused, error = f.result()
                if error:
                    raise RuntimeError(error)
                note = 'En pause · tuiles conservées' if self.planet_paused else 'Préparation terminée'
                self.status.config(text=f'Planète visites · {note}')
            except Exception as exc:
                self.failures[key] = str(exc)
                self.status.config(text=f'Planète visites · {str(exc)[-160:]}')
            self.reconcile(key)
            self.draw()

        def poll():
            if self.restart or self.closing:
                return
            if (child is not None and child.poll() is None) or planet.active(state.path):
                self.root.after(1000, poll)
                return
            cache = planet.folder(state.path)
            error = cache / 'compilation.error'
            if child is None and not error.exists() and planet.interrupted(replace(state, built=ws.built_revision(state.path))):
                # The previous owner died while the launcher was reattaching.
                self.planet_watched = False
                self.busy.pop(key, None)
                try:
                    self.watch_planet(state, start=True)
                except OSError as exc:
                    self.failures[key] = str(exc)
                    self.status.config(text=str(exc))
                    self.draw()
                return
            target = self.states.get(key, state).target

            def inspect():
                problem = error.read_text(encoding='utf-8') if error.is_file() else ''
                if child is not None and child.returncode and not problem:
                    problem = 'Voir ' + str(cache / 'supervision.log')
                return ws.inspect(key, state.path, target), planet.paused(state.path), problem

            self.submit(inspect, finished)

        self.root.after(1000, poll)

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

    def stop_game(self):
        game, key = self.game, self.active
        if not messagebox.askyesno(
                'Forcer l’arrêt',
                f'Arrêter {team(key)} (OASIS.exe, PID {game.pid}) ?\n'
                'Les changements non sauvegardés seront perdus.',
                parent=self.root, icon='warning', default='no'):
            return
        # A modal dialog can process events, including the end of this session.
        if self.game is not game or game.poll() is not None:
            return
        try:
            game.kill()
        except OSError as exc:
            if game.poll() is None:
                messagebox.showerror('Arrêt impossible', str(exc), parent=self.root)
            return
        self.stopping = True
        self.progress(key, 'Arrêt en cours…')

    def invoke(self, key, port=None):
        if not self.available(key):
            return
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
        if key == 'stop':
            return self.stop_game()
        if key == 'quit':
            return self.close()
        if key == 'update':
            return self.update_launcher()
        if key == 'refresh':
            return self.refresh()
        if key == 'edit':
            return self.edit_titles()
        if key == 'face':
            face_tool.open_window(self.root, self.states.get('team/social'))
            return
        if key == 'audio':
            self.active = key
            def done(f):
                self.busy.pop(key, None)
                self.active = None
                if f.exception():
                    messagebox.showerror('Audio', str(f.exception()), parent=self.root)
                self.status.config(text='Audio · ' + ('Erreur' if f.exception() else 'Fermé'))
                self.draw()
            def stage(label):
                self.progress(key, label)
                self.status.config(text='Audio · ' + label)
            stage('Préparation…')
            self.submit(lambda: ws.run_fairlady(lambda label: self.events.put((stage, label))), done)
            return
        pulling = key.startswith('pull:')
        compiling = key.startswith('compile:')
        key = key.removeprefix('pull:').removeprefix('compile:')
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
        action = 'Pull' if pulling else 'Compiler' if compiling else state.action
        if key == planet.TEAM and action == 'Compiler':
            try:
                self.watch_planet(state, start=not planet.active(state.path))
            except OSError as exc:
                self.status.config(text=str(exc))
            return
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

        def notify(update):
            if key == ws.FLAT:
                return self.flat_progress(update)
            label, process = update
            if play:
                self.game = process
            self.progress(key, label)

        def work():
            if action in ('Installer', 'Pull'):
                ws.advance(key, state)
            elif action in ('Compiler', 'Jouer'):
                ws.execute(key, state, play, choice,
                           lambda update: self.events.put((notify, update)))
            else:
                raise RuntimeError(state.error)
            if play:
                # A first launch can finish indexing a pre-manifest game.
                # Re-read the installed build without querying the source tree.
                built = ws.built_revision(state.path)
                return replace(state, signature=ws.build_signature(state.path),
                               built=built, action='Jouer' if built else 'Compiler')
            return ws.inspect(key, state.path, state.target)

        def done(f):
            self.busy.pop(key)
            stopped = play and self.stopping
            if play:
                self.active = self.game = None
                self.stopping = False
            if stopped and (not f.exception() or isinstance(f.exception(), ws.GameExit)):
                self.status.config(text=f'{team(key)} · Arrêt forcé')
            elif f.exception():
                self.failures[key] = str(f.exception())
                if isinstance(f.exception(), ws.InvalidBuild) or action == 'Compiler':
                    self.states[key] = replace(state, action='Compiler', built='')
                self.status.config(text=f'Échec · {team(key)} · {str(f.exception())[-165:]}')
                if play and key == ws.FLAT:
                    messagebox.showerror('OASIS · Flat', str(f.exception()), parent=self.root)
            else:
                self.states[key] = f.result()
                if play and key not in (ws.FLAT, ws.MAIN):
                    if self.week != week_id():
                        self.week, self.this_week = week_id(), set()
                    self.this_week.add(key)
                    self.plays[key] = self.plays.get(key, 0) + 1
                    self.save(self.titles, self.parked)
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

    def tick(self):
        while not self.events.empty():
            fn, arg = self.events.get()
            fn(arg)
        if self.restart or self.closing:
            return
        focused = not self.dialog and self.root.focus_displayof() is self.ui.canvas
        for port, edges in self.pads.poll():
            if edges and focused:
                self.ui.pad(port, edges)
                if self.closing:
                    return
        if focused:
            self.ui.advance_ribbon(self.pads.previous)
        else:
            self.ui.hold = None
        self.root.after(16, self.tick)

    def close(self):
        if self.blocking_tasks():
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
        from dashboard_runtime import make_window
        app = make_window()
        launcher = Launcher(app)
        app.mainloop()
        if launcher.restart:
            # The batch file waits for process exit, including mutex release.
            if '--batch' in sys.argv:
                sys.exit(42)
            ct.windll.kernel32.CloseHandle(ct.c_void_p(handle))
            os.execv(sys.executable, [sys.executable, str(ws.ROOT / 'launcher.py')])
