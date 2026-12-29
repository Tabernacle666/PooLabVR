"""Use Visites' Tk screen in the independent Lean process, never on a game thread."""
import queue
import threading
import time
import traceback
from world50_build import Window, clock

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

    def update_progress(self,m,elapsed):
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
        if 'preview' in details:
            title='Prisme'
            amount=f"Ondes {details['preview']:,}   •   Affinées {n:,} / {total:,}".replace(',',' ')
        self.count.set(f'{title}    •    {amount}    •    {fraction:.2%}')
        used=position if stage=='COPY' else size if self.output else size or source
        estimate=f'    •    projection {size/fraction/1e9:.2f} Go' if stage=='PACK' and fraction else ''
        if 'preview' in details:estimate=''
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
        if not self.running.is_set():
            note='En pause' if self.waiting.is_set() else 'Pause après les travaux en cours…'
        self.time.set(f'Écoulé {clock(elapsed)}    •    {note}')
        self.window.after(150,self.poll)
