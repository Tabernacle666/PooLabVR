"""Build-owned window. Only this parent can publish or discard the new atlas."""
import json, os, queue, shutil, struct, subprocess, sys, tempfile, threading, time, zlib
from pathlib import Path

root=Path(__file__).resolve().parents[1]
cache=root/'.oasis-local'/'world50'
dest=cache/'world50.gpu'
part=cache/'world50.gpu.partial'
footer=struct.Struct('<8sIQ')

def complete(path):
    if not path.is_file() or path.stat().st_size<footer.size:return False
    with path.open('rb') as f:
        if f.read(8)!=b'OASW50Z2':return False
        f.seek(-footer.size,2)
        tag,n,end=footer.unpack(f.read(footer.size))
        return tag==b'W50READY' and n>0 and f.tell()==end+footer.size

def publish(stage):
    stage.mkdir(parents=True,exist_ok=True)
    tmp=stage/'world50.path.new'
    tmp.write_text(str(dest.resolve()),encoding='utf8')
    tmp.replace(stage/'world50.path')

def probe_data():
    # Include short rows, negative differences, signed elevations and full warps.
    for w,h in [(128,128),(73,41),(1,1)]:
        raw=bytearray()
        delta=bytearray()
        for y in range(h):
            last=0
            for x in range(w):
                z=(x*x+y*17)%2048-512
                raw+=struct.pack('<h',z)
                delta+=struct.pack('<h',z-last)
                last=z
        labels=bytes((x//5)%12 for x in range(w*h))
        a,b=(zlib.compress(v)[2:-4] for v in (delta,labels))
        yield struct.pack('<4I',len(a),len(b),w,h)+a+b+raw+labels

def clock(t):
    h,s=divmod(int(t),3600)
    return f'{h:02}:{s//60:02}:{s%60:02}'

class Window:
    def __init__(self,stage,probe):
        import tkinter as tk
        from tkinter import ttk
        self.stage,self.probe=stage,probe
        self.q=queue.Queue()
        self.stop=threading.Event()
        self.start=time.monotonic()
        self.eta=None
        self.received=0
        self.code=1
        self.window=w=tk.Tk()
        w.title('OASIS   /   Planète Visites')
        w.configure(bg='#0d1b25',padx=30,pady=24)
        def label(t,size,color):
            v=tk.StringVar(value=t)
            tk.Label(w,textvariable=v,bg='#0d1b25',fg=color,font=('Segoe UI',size),anchor='w',wraplength=700,justify='left').pack(fill='x',pady=4)
            return v
        label('Préparation de la planète  •  50 m',21,'#67ead7')
        self.count=label('Vérification du décodeur NVIDIA…',14,'white')
        self.bar=ttk.Progressbar(w,length=680,mode='indeterminate')
        self.bar.pack(fill='x',pady=14)
        self.bar.start()
        self.storage=label('Archive compressée directement sur disque',12,'#e3eef6')
        self.time=label('',12,'#e3eef6')
        self.action=label('',11,'#aec5d4')
        label(str(dest),10,'#aec5d4')
        self.button=tk.Button(w,text='Annuler et effacer la planète partielle',command=self.cancel,
                              font=('Segoe UI',13,'bold'),bg='#ffc58d',fg='#18242d',pady=8)
        self.button.pack(fill='x',pady=(18,0))
        w.protocol('WM_DELETE_WINDOW',self.cancel)
        w.bind('<Escape>',lambda e:self.cancel())
        w.lift()
        w.attributes('-topmost',True)
        w.after_idle(lambda:w.attributes('-topmost',False))
    def cancel(self):
        self.stop.set()
        self.button.config(state='disabled',text='Arrêt et suppression en cours…')
    def launch(self,args):
        if self.stop.is_set():return
        # A regular file keeps the worker cancellable even during a blocked HTTP read.
        with tempfile.TemporaryFile(mode='w+b') as log:
            with subprocess.Popen(args,cwd=root,stdout=log,stderr=subprocess.STDOUT,
                                  creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0),
                                  env=dict(os.environ,PYTHONUTF8='1',PYTHONDONTWRITEBYTECODE='1')) as child:
                while child.poll() is None:
                    if self.stop.wait(.15):
                        child.kill()
                        child.wait()
                        return
                log.seek(0)
                output=log.read().decode('utf8','replace')
                if output:print(output,flush=True)
                if child.returncode:raise RuntimeError(output.strip()[-450:] or f'Erreur {child.returncode} du contrôle NVIDIA')
    def bake(self,env):
        if self.stop.is_set():return
        with subprocess.Popen([sys.executable,'-u',root/'tools/bake_world50.py',part],cwd=root,
                              stdout=subprocess.PIPE,stderr=subprocess.STDOUT,encoding='utf8',errors='replace',
                              creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0),
                              env=dict(os.environ,PYTHONUTF8='1',PYTHONDONTWRITEBYTECODE='1',
                                       PYTHONPATH=str(env/'Lib/site-packages'))) as child:
            tail=[]
            def read():
                for line in child.stdout:
                    try:msg=json.loads(line)
                    except ValueError:
                        tail.append(line);print(line,end='',flush=True);continue
                    self.q.put(msg)
                    if 'done' in msg:print(line,end='',flush=True)
            reader=threading.Thread(target=read)
            reader.start()
            while child.poll() is None:
                if self.stop.wait(.15):
                    child.kill()
                    break
            child.wait()
            reader.join()
            if child.returncode and not self.stop.is_set():
                raise RuntimeError(''.join(tail)[-450:] or f'Erreur {child.returncode}')
    def work(self):
        try:
            with tempfile.TemporaryDirectory() as tmp:
                path=Path(tmp)/'control.bin'
                path.write_bytes(b''.join(probe_data()))
                self.launch([self.probe,path])
            self.q.put(dict(stage='Installation des outils cartographiques…'))
            env=cache/'python'
            exe=env/'Scripts/python.exe'
            if not exe.exists():self.launch([sys.executable,'-m','venv',env])
            self.launch([exe,'-m','pip','install','--disable-pip-version','numpy','scipy','requests','imagecodecs','tifffile'])
            self.q.put(dict(stage='Lecture du catalogue mondial…'))
            self.bake(env)
            self.q.put(dict(finished=True))
        except Exception as e:self.q.put(dict(error=str(e)))
    def poll(self):
        from tkinter import messagebox
        while not self.q.empty():
            m=self.q.get()
            if 'error' in m or 'finished' in m:
                try:
                    if self.stop.is_set():
                        part.unlink(missing_ok=True)
                        print('World50 cancelled. Partial archive deleted.',flush=True)
                    else:
                        if 'error' in m:raise RuntimeError(m['error'])
                        if not complete(part):raise RuntimeError('Archive incomplète.')
                        part.replace(dest)
                        publish(self.stage)
                    self.code=0
                except Exception as exc:
                    print(exc,flush=True)
                    if self.stop.is_set():messagebox.showerror('Suppression impossible',str(exc))
                    elif part.exists():
                        if not messagebox.askyesno('Préparation interrompue',str(exc)+'\n\nConserver les tuiles terminées pour reprendre à la prochaine compilation ?'):
                            try:part.unlink()
                            except OSError as err:messagebox.showerror('Suppression impossible',str(err))
                    else:messagebox.showerror('Préparation interrompue',str(exc))
                self.window.destroy()
                return
            if 'stage' in m:self.count.set(m['stage'])
            if 'verified' in m:self.count.set(f"Reprise • {m['verified']} / {m['total']} tuiles vérifiées")
            if 'done' in m:
                fraction=m['processed']/m['raw']
                self.bar.stop()
                self.bar.configure(mode='determinate',value=fraction*100)
                self.count.set(f"{m['done']:,} / {m['total']:,} tuiles    •    {fraction:.2%}".replace(',',' '))
                size=m['output']/1e9
                prediction=f"    •    projection {size/fraction:.1f} Go" if fraction else ''
                self.storage.set(f"{size:.3f} Go écrits{prediction}    •    {shutil.disk_usage(cache).free/1e9:.1f} Go libres")
                self.eta=m['eta']
            if 'tile' in m:self.tile=' / '.join(map(str,m['tile']))
            if 'retrying' in m:self.action.set('Téléchargement interrompu • nouvelle tentative…')
            if 'source' in m:
                self.received+=m['chunk']
                source='Relief' if m['source']=='dem' else 'Couverture'
                total=f" / {m['expected']/1e6:.1f}" if m['expected'] else ''
                self.action.set(f"{self.tile}   •   {source}   •   {m['received']/1e6:.1f}{total} Mo    •    {self.received/1e9:.2f} Go téléchargés")
            if 'packing' in m:self.action.set(self.tile+'    •    Compression sans perte')
        remaining=clock(self.eta) if self.eta is not None else 'calcul en cours'
        self.time.set(f'Écoulé {clock(time.monotonic()-self.start)}    •    Reste estimé {remaining}')
        self.window.after(150,self.poll)
    def run(self):
        threading.Thread(target=self.work).start()
        self.poll()
        self.window.mainloop()
        return self.code

def main(stage,probe):
    cache.mkdir(parents=True,exist_ok=True)
    # The launcher and a simultaneous manual build must not share a writer.
    import msvcrt
    with (cache/'writer.lock').open('a+b') as lock:
        lock.seek(0)
        msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
        if complete(dest):
            publish(stage)
            return 0
        if complete(part):
            part.replace(dest)
            publish(stage)
            return 0
        return Window(stage,probe).run()

if __name__=='__main__':
    sys.exit(main(Path(sys.argv[1]),Path(sys.argv[2])))
