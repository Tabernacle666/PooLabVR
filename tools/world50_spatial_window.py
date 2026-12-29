"""Use Visites' Tk screen in the independent Lean process, never on a game thread."""
import queue
import struct
import threading
import time
import traceback
from world50_build import Window, clock

def retained(job):
    # A paused worker need not load CUDA or read gigabytes just to show the
    # last checkpoint. Full CRC verification still runs on actual resume.
    try:
        mask=(job/'coverage').read_bytes()
        log=(job/'index').read_bytes()
    except OSError:return None
    if len(mask)!=180*360 or not any(mask):return None
    record=struct.Struct('<HHI')
    level={}
    for k,n,_ in record.iter_unpack(log[:len(log)-len(log)%record.size]):
        if k<len(mask) and mask[k] and n in (1,2,3):level[k]=n
    return len(level),sum(v==3 for v in level.values()),mask.count(1)

def caption(name,n,total):
    count=f'{n:,} / {total:,}'.replace(',',' ')
    # Truncate at display precision. An unfinished pass never reads 100 %.
    value='100 %' if n==total else f'{(10000*n//total)/100:.2f} %'.replace('.',',')
    return f'{name}    •    {count} tuiles    •    {value}'

class PassTimer:
    def __init__(self):
        self.phase=None
        self.baseline=0
        self.started=0.
    def estimate(self,details,elapsed):
        # Use actual CPU/GPU work instead of extrapolating tiny polar tiles
        # at the cost of a 256-grid equatorial tile. Never combine two passes.
        current=details.get('pass_id')
        if current=='exact':
            self.phase=current
            count=details['searched']
            if details['preview_left'] or details['validating'] or not count:return None
            return details['gpu_time']*details['remaining']/count
        if current!='wave':return None
        left=details['preview_left']
        if self.phase!=current:
            self.phase=current
            self.baseline=left
            self.started=elapsed
        delta=self.baseline-left
        return left*(elapsed-self.started)/delta if delta>0 and elapsed>self.started else None

class SpatialWindow(Window):
    def __init__(self,cache,job,name='Spatial',output=None):
        self.name,self.output=name,output
        self.cache,self.job=cache,job
        self.pause_file=cache/('paused' if output else 'spatial.paused')
        self.running=threading.Event()
        self.waiting=threading.Event()
        self.suspended=0.
        self.pause_start=None
        self.phase=None
        self.remaining=None
        self.last_update=0.
        super().__init__(None,None,None,full=True,team='Planète Prisme  •  '+name,
                         destination=cache,initial='Ouverture de World50…')
        self.network.set('Traitement local  •  source World50 en lecture seule')
        self.prism=name=='Prisme'
        if self.prism:
            import tkinter as tk
            from tkinter import ttk
            self.timer=PassTimer()
            self.count.set('1  ·  Ondes    •    Lecture du journal')
            self.exact=tk.StringVar(value='2  ·  Affinage CUDA    •    En attente')
            line=tk.Label(self.window,textvariable=self.exact,bg='#0d1b25',fg='white',
                          font=('Segoe UI',14),anchor='w',wraplength=700,justify='left')
            line.pack(after=self.bar,fill='x',pady=4)
            self.extra=ttk.Progressbar(self.window,length=680,mode='determinate',maximum=100)
            self.extra.pack(after=line,fill='x',pady=14)
            self.storage.set('Lecture des tuiles conservées')
            self.estimate_label='Estimation'
            saved=retained(cache)
            if saved:
                self.bars(*saved)
                state='Planète jouable' if saved[0]==saved[2] else 'Progression enregistrée'
                self.storage.set(state+'    •    Vérification à la reprise')
            self.action.set('Priorité Windows inférieure à la normale    •    Débit libre')
        if self.pause_file.exists():
            self.pause_start=self.start
            self.pause.config(text='Reprendre la préparation')
        else:
            self.running.set()

    def pause_bake(self):
        if self.running.is_set():
            self.pause_file.touch()
            self.running.clear()
            self.pause_start=time.monotonic()
            self.pause.config(text='Reprendre la préparation')
        else:
            self.pause_file.unlink(missing_ok=True)
            self.suspended+=time.monotonic()-self.pause_start
            self.pause_start=None
            self.running.set()
            self.pause.config(text='Mettre en pause et conserver les tuiles sur disque')

    def checkpoint(self):
        if not self.running.is_set():
            self.waiting.set()
            self.running.wait()
            self.waiting.clear()

    def work(self):
        try:
            self.checkpoint()
            self.job(self.checkpoint,self.q.put)
        except Exception as exc:
            traceback.print_exc()
            self.q.put(dict(error=str(exc)))
        else:
            self.q.put(dict(finished=True))

    def bars(self,preview,final,total):
        self.bar.stop()
        self.bar.configure(mode='determinate',maximum=total,value=preview)
        self.extra.configure(maximum=total,value=final)
        self.count.set(caption('1  ·  Ondes',preview,total))
        self.exact.set(caption('2  ·  Affinage CUDA',final,total))

    def show_prism(self,m,elapsed):
        d=m.get('details') or {}
        total=m['total']
        if 'preview' in d:self.bars(d['preview'],d['final'],total)
        self.remaining=None
        self.last_update=elapsed
        self.destination.set(str(self.cache))
        gpu=d.get('gpu','Lecture locale')
        self.network.set(f'World50  •  {m["original"]/1e9:.3f} Go    •    {gpu}    •    Priorité basse, débit libre')
        if m['stage']=='RESUME':
            self.action.set(f'Lecture et contrôle du disque    •    {m["done"]:,} / {total:,}'.replace(',',' '))
            self.estimate_label='Vérification'
            return
        self.storage.set(f'{m["spatial"]/1e9:.3f} Go sur disque    •    {m["free"]/1e9:.1f} Go libres')
        if m['stage']=='CHECK':
            self.storage.set(f'Planète jouable    •    {m["spatial"]/1e9:.3f} Go vérifiés')
            self.action.set(f'Vérification finale    •    {m["done"]:,} / {total:,} tuiles'.replace(',',' '))
            self.estimate_label='Contrôle final'
            return
        exact=d['pass_id']=='exact'
        self.remaining=self.timer.estimate(d,elapsed)
        if self.remaining is None:self.estimate_label='Estimation'
        else:self.estimate_label='Calcul GPU restant' if exact else 'Couverture restante'
        if d['preview']==total:
            self.storage.set('Planète jouable    •    '+self.storage.get())
        task='Affinage CUDA' if exact else 'Ondes'
        if d['validating']:task='Contrôle du laboratoire'
        info=f'{task}    •    {d["location"]}    •    {d["block"]} / {d["blocks"]} blocs'
        if d['batch']:info+=f'    •    {d["batch"]} sur GPU'
        self.action.set(info)

    def update_progress(self,m,elapsed):
        if self.prism:return self.show_prism(m,elapsed)
        stage=m['stage']
        source=m['original']
        size=m['spatial']
        target=self.output or ('world50-spatial.gpu' if size or stage in ('PACK','RESUME') else 'world50.gpu')
        # Keep the one-time table preparation and reference check out of throughput.
        details=m.get('details') or {}
        phase=(stage,target,details.get('validating'),details.get('gpu','').split(' · ')[-1])
        n,total=m['done'],m['total']
        position,limit=m['position'],m['limit']
        if phase!=self.phase:
            self.phase=phase
            self.started=elapsed
            self.origin=position
            self.remaining=None
            self.bar.stop()
            self.bar.configure(mode='determinate',maximum=100)
            self.destination.set(str(self.cache/target))
        fraction=position/limit if limit else 0
        self.bar.configure(value=100*fraction)
        title={'COPY':'Copie de World50','PACK':'Fabrication de '+self.name,
               'RESUME':'Relecture des tuiles conservées','CHECK':'Vérification de '+self.name if self.output else 'Vérification de '+target}[stage]
        amount=(f'{n/1e9:.2f} / {total/1e9:.2f} Go' if stage=='COPY' else
                f'{n:,} / {total:,} tuiles'.replace(',',' '))
        self.count.set(f'{title}    •    {amount}    •    {fraction:.2%}')
        used=position if stage=='COPY' else size if self.output else size or source
        estimate=f'    •    projection {size/fraction/1e9:.2f} Go' if stage=='PACK' and fraction else ''
        if 'final_size' in details:
            estimate=f'    •    taille finale {details["final_size"]/1e9:.3f} Go'
        self.storage.set(f'{used/1e9:.3f} Go sur disque{estimate}    •    {m["free"]/1e9:.1f} Go libres')
        duration=elapsed-self.started
        rate=(position-self.origin)/duration if duration>0 else 0
        if rate>0 and not details.get('validating'):
            self.remaining=(limit-position)/rate
            self.last_update=elapsed
        speed=f'    •    {rate/1e6:.1f} Mo/s' if rate else ''
        if details:
            speed='    •    '+(details.get('gpu') or 'Lecture World50')
        self.network.set(f'World50  •  {source/1e9:.3f} Go    •    lecture locale{speed}')
        self.action.set({'COPY':'Lecture partagée  •  original conservé',
                         'RESUME':'Contrôle des tuiles avant reprise',
                         'PACK':('Traitement local de World50' if self.output else 'Compression sans perte  •  comparaison après décodage'),
                         'CHECK':'Contrôle des empreintes avant publication'}[stage])

        if 'blocks' in details:
            action=f'Tuile {details.get("location",n+1)}    •    {details["block"]} / {details["blocks"]} blocs terminés'
            if details.get('validating'):
                action+='    •    '+('contrôle CUDA' if details.get('gpu') else 'préparation CUDA')
            elif details.get('batch'):
                action+=f'    •    {details["batch"]} blocs sur GPU'
            self.action.set(action)

    def poll(self):
        elapsed=(self.pause_start if self.pause_start is not None else time.monotonic())-self.start-self.suspended
        while True:
            try:m=self.q.get_nowait()
            except queue.Empty:break
            if 'finished' in m or 'error' in m:
                if 'error' in m:
                    from tkinter import messagebox
                    messagebox.showerror('Planète Prisme',m['error']+'\n\nLes données sont conservées. '
                                         'Relance Intégration pour réessayer.',parent=self.window)
                else:self.code=0
                self.window.destroy()
                return
            self.update_progress(m,elapsed)
        eta='calcul en cours' if self.remaining is None else clock(max(0,self.remaining-elapsed+self.last_update))
        note='Reste estimé pour cette étape '+eta
        if self.prism:
            note=self.estimate_label+('  ≈  '+eta if self.remaining is not None else ' en cours')
        if not self.running.is_set():
            note='En pause' if self.waiting.is_set() else 'Pause après les travaux en cours…'
        label='Session' if self.prism else 'Écoulé'
        self.time.set(f'{label} {clock(elapsed)}    •    {note}')
        self.window.after(150,self.poll)
