"""Prisme monitor. Tk owns all widgets. The worker sends only counters and
changed degree IDs. No game calls, CUDA work, third-party UI or tile reads."""
import struct
from world50_build import clock

NAMES=('Ondes','Bosses et creux','Ruptures droites','Ruptures courbes','Réajustement','Compétition complète')
IDS=('wave','bell','line','arc','adjust','exact')
# Current visible progress, by immutable on-disk generation (2 is partial).
RANK=(0,1,5,6,2,3,4,5)
COLORS=('#62abef','#47d6ce','#f5bf6b','#ff8f76','#b59bff','#8ce7a4')
BG='#09141e'
CARD='#102333'
TRACK='#20384a'
WHITE='#edf6ff'
LIGHT='#b5cfde'
MUTED='#8daabd'
MINT='#67ead7'
OCEAN='#091b2b'
LAND='#304859'
NOTICE=struct.Struct('<HHI')

def number(n):
    return f'{n:,}'.replace(',',' ')

def percent(n,total):
    return ('100 %' if n==total else f'{(10000*n//total)/100:.2f} %'.replace('.',',')) if total else '—'

def saved_state(job):
    try:
        mask=(job/'coverage').read_bytes()
        data=(job/'index').read_bytes()
    except OSError:return None
    if len(mask)!=180*360 or not any(mask):return None
    levels=bytearray(len(mask))
    for k,n,_ in NOTICE.iter_unpack(data[:len(data)-len(data)%NOTICE.size]):
        if k<len(mask) and mask[k] and 0<n<len(RANK):levels[k]=n
    return mask,levels

def counts(levels):
    return tuple(sum(levels.count(j) for j,n in enumerate(RANK) if n>i) for i in range(len(NAMES)))

class Atlas:
    def __init__(self):
        self.water=bytes.fromhex(OCEAN[1:])
        self.palette=[bytes.fromhex(s[1:]) for s in (LAND,*COLORS)]
        self.data=bytearray(self.water*(360*180))
        self.dirty=True
    def set(self,k,rank):
        row,x=divmod(k,360)
        start=3*((179-row)*360+x)
        self.data[start:start+3]=self.palette[rank]
        self.dirty=True
    def load(self,mask,levels):
        self.data[:]=self.water*(360*180)
        for k,land in enumerate(mask):
            if land:self.set(k,RANK[levels[k]])
    def ppm(self):
        return b'P6\n360 180\n255\n'+bytes(self.data)

class PassTimer:
    def __init__(self):
        self.phase=None
        self.baseline=0
        self.started=0.
    def estimate(self,d,elapsed):
        phase=d.get('pass_id')
        if phase=='exact':
            self.phase=phase
            if d['preview_left'] or d['validating'] or not d['searched']:return None
            return d['gpu_time']*d['remaining']/d['searched']
        if not phase or d.get('validating'):
            self.phase=None
            return None
        left=d['preview_left'] if phase=='wave' else d['remaining']
        if self.phase!=phase:
            self.phase,self.baseline,self.started=phase,left,elapsed
        delta=self.baseline-left
        return left*(elapsed-self.started)/delta if delta>0 and elapsed>self.started else None

class Dashboard:
    def __init__(self,job,pause):
        import tkinter as tk
        root=self.root=tk.Tk()
        root.title('OASIS   /   Planète Prisme   ·   World50')
        root.configure(bg=BG)
        root.resizable(False,False)
        self.fields={}
        self.previous={}
        self.atlas=Atlas()
        self.timer=PassTimer()
        self.progress=(0,)*6
        self.total=0
        self.last=None
        self.eta=None
        self.last_stats=None
        self.pending=True
        self.canvas=c=tk.Canvas(root,width=914,height=600,bg=BG,highlightthickness=0)
        c.pack()
        self.photo=tk.PhotoImage(master=root,width=360,height=180)
        self.mini=tk.PhotoImage(master=root,width=80,height=80)
        self.mini_key=None
        self.draw()
        self.button=tk.Button(root,text='Mettre en pause',font=('Segoe UI',-15,'bold'),bg=MINT,
                              fg=BG,activebackground=WHITE,activeforeground=BG,cursor='hand2',
                              relief='flat',bd=0,highlightthickness=0,command=pause)
        self.button.place(x=676,y=533,width=209,height=43)
        root.protocol('WM_DELETE_WINDOW',root.iconify)
        root.bind('<Escape>',lambda e:root.iconify())
        root.bind('<Map>',lambda e:self.paint_map() if e.widget==root else None)
        saved=saved_state(job)
        if saved:
            mask,levels=saved
            self.atlas.load(mask,levels)
            self.total=mask.count(1)
            self.progress=counts(levels)
        self.paint()
    def draw(self):
        c=self.canvas
        def label(key,x,y,text,size=14,fg=LIGHT,bold=False,right=False):
            widget=c.create_text(x,y,text=text,anchor='e' if right else 'w',fill=fg,
                                 font=('Segoe UI',-size,'bold' if bold else 'normal'))
            if key:self.fields[key]=widget
        # A simple wireframe Earth. All other marks represent actual data.
        c.create_oval(28,22,70,64,outline=MINT,width=2)
        c.create_oval(40,22,58,64,outline=MINT)
        c.create_oval(28,35,70,51,outline=MINT)
        c.create_line(24,59,74,27,fill=WHITE,width=2)
        label(None,87,32,'P R I S M E',23,WHITE,True)
        label(None,88,58,'WORLD50    /    50 m    •    CONSTRUCTION LOCALE',12,MUTED,True)
        label('status',884,31,'Ouverture du journal',19,MINT,True,True)
        label('mode',884,58,'Priorité basse   •   Débit libre',13,LIGHT,False,True)
        for x,y,x2,y2 in ((25,87,469,472),(484,87,889,472)):
            c.create_rectangle(x,y,x2,y2,fill=CARD,outline=TRACK)
        label(None,45,111,'PROGRESSION PAR TECHNIQUE',12,MUTED,True)
        label('total',448,111,'',13,LIGHT,True,True)
        self.bars=[]
        for i,(name,color) in enumerate(zip(NAMES,COLORS)):
            y=148+i*53
            c.create_oval(45,y-4,53,y+4,fill=color,outline='')
            label('name'+str(i),63,y,name,16,WHITE,True)
            label('count'+str(i),352,y,'—',14,LIGHT,False,True)
            label('pct'+str(i),448,y,'—',15,color,True,True)
            c.create_rectangle(45,y+17,448,y+24,fill=TRACK,outline='')
            self.bars.append(c.create_rectangle(45,y+17,45,y+24,fill=color,outline='',state='hidden'))
        label(None,45,451,'Tuiles traitées ou déjà terminées',13,MUTED)
        label(None,506,111,'COUVERTURE MONDIALE',12,MUTED,True)
        label('loc',867,111,'',15,WHITE,True,True)
        c.create_image(506,133,image=self.photo,anchor='nw')
        # Longitude / latitude ticks are outside the map.
        for x in range(506,867,30):c.create_line(x,129,x,132,fill=MUTED)
        for y in range(133,314,30):c.create_line(502,y,505,y,fill=MUTED)
        self.pin=c.create_oval(0,0,0,0,width=2,outline=WHITE,state='hidden')
        label('active',506,344,'Lecture du journal',16,WHITE,True)
        label('blocks',867,344,'',14,LIGHT,False,True)
        c.create_rectangle(506,364,866,370,fill=TRACK,outline='')
        self.local=c.create_rectangle(506,364,506,370,fill=MINT,outline='',state='hidden')
        self.matrix=c.create_image(786,380,image=self.mini,anchor='nw',state='hidden')
        label('batch',506,396,'Les couleurs suivent les six passes.',14,LIGHT)
        label('gain',506,422,'',14,MINT,True)
        label('detail',506,449,'',13,MUTED)
        label('disk',28,500,'Source World50 en lecture seule',14,LIGHT)
        label('gpu',885,500,'',14,LIGHT,False,True)
        c.create_line(26,519,888,519,fill=TRACK)
        label('time',28,543,'',16,WHITE,True)
        label(None,28,570,'Échap ou fermer réduit la fenêtre. Les blocs terminés restent sur disque.',13,MUTED)
    def blocks(self,d,active):
        # Render a single small image, with one cell per native block and
        # its original north-up coordinates even after a destination change.
        view=d.get('view')
        if not view:
            self.canvas.itemconfigure(self.matrix,state='hidden')
            return
        self.canvas.itemconfigure(self.matrix,state='normal')
        cols=d['cols']
        token=view,cols,active
        if token==self.mini_key:return
        self.mini_key=token
        palette=[bytes.fromhex(s[1:]) for s in (TRACK,'#57788d',WHITE,COLORS[active])]
        ground=bytes.fromhex(CARD[1:])
        raster=bytearray(ground*(80*80))
        for i,state in enumerate(view):
            y,x=divmod(i,cols)
            x=x*5+(16-cols)*5//2
            for row in range(4):
                start=3*((y*5+row)*80+x)
                raster[start:start+12]=palette[state]*4
        self.mini.configure(data=b'P6\n80 80\n255\n'+raster,format='PPM')
    def field(self,key,text,color=None):
        pair=text,color
        if self.previous.get(key)==pair:return
        self.previous[key]=pair
        opts=dict(text=text)
        if color:opts['fill']=color
        self.canvas.itemconfigure(self.fields[key],**opts)
    def paint_map(self):
        if self.atlas.dirty and self.root.state()=='normal':
            self.photo.configure(data=self.atlas.ppm(),format='PPM')
            self.atlas.dirty=False
    def update(self,m,elapsed):
        self.pending=True
        self.last=m
        d=m['details']
        if 'initial' in d:
            self.atlas.load(*d['initial'])
        for k,rank in d.get('changes',()):self.atlas.set(k,rank)
        if 'counts' in d:
            self.progress=d['counts']
            self.total=m['total']
        if d.get('result'):self.last_stats=d['result']
        self.eta=self.timer.estimate(d,elapsed)
        self.updated=elapsed
    def paint(self):
        p=self.progress
        total=self.total
        m=self.last
        ready=total and p[0]==total
        self.field('status','Planète jouable' if ready else 'Couverture en cours' if total else 'Ouverture de World50')
        self.field('total',number(total)+' tuiles' if total else '')
        c=self.canvas
        self.paint_map()
        d=m['details'] if m else {}
        active=IDS.index(d['pass_id']) if 'pass_id' in d else None
        for i,n in enumerate(p):
            self.field('name'+str(i),NAMES[i],COLORS[i] if i==active else WHITE)
            self.field('pct'+str(i),percent(n,total))
            self.field('count'+str(i),number(n) if total else '—')
            if not n: c.itemconfigure(self.bars[i],state='hidden');continue
            y=148+i*53
            c.coords(self.bars[i],45,y+17,45+403*n/total,y+24)
            c.itemconfigure(self.bars[i],state='normal')
        if not m:return
        self.field('gpu',d.get('gpu','Contrôle du disque'))
        storage=f'World50   {m["original"]/1e9:.3f} Go    •    {m["free"]/1e9:.1f} Go libres'
        if m['stage']=='PACK':storage+=f'    •    Prisme   {m["spatial"]/1e9:.3f} Go'
        self.field('disk',storage.replace('.',','))
        if active is None:
            title='Contrôle final' if m['stage']=='CHECK' else 'Vérification de la reprise'
            self.field('active',title,WHITE)
            self.field('blocks',number(m['done'])+' / '+number(m['total']))
            self.field('batch','Lecture des tuiles conservées')
            c.itemconfigure(self.pin,state='hidden')
            c.itemconfigure(self.local,state='hidden')
            self.field('loc','')
            self.blocks({},0)
            return
        self.blocks(d if active else {},active)
        self.field('active','Contrôle du laboratoire' if d['validating'] else NAMES[active],COLORS[active])
        self.field('blocks',f"{d['block']} / {d['blocks']} blocs")
        y,x=divmod(d['at'],360)
        x+=506
        y=312-y
        c.coords(self.pin,x-5,y-5,x+6,y+6)
        c.itemconfigure(self.pin,state='normal')
        self.field('loc',d['location'])
        c.coords(self.local,506,364,506+360*d['block']/d['blocks'],370)
        c.itemconfigure(self.local,fill=COLORS[active],state='normal' if d['block'] else 'hidden')
        focus='Proximité du joueur' if d['near'] else 'Couverture mondiale' if not active else 'Rendement par tuile'
        self.field('batch',focus+(f"   •   {d['batch']} sur GPU" if d['batch'] else ''))
        r=self.last_stats
        if r and r['pixels']:
            mean=lambda k:f"{r[k]/r['pixels']:.3f}".replace('.',',')
            self.field('gain',f"Écart   {mean('before')} → {mean('after')} m")
            self.field('detail',f"{r['location']}    •    {r['won']} / {r['tested']} améliorés")
        else:
            self.field('gain','Meilleur résultat conservé par bloc')
            self.field('detail','Comparaison avec World50')
    def tick(self,elapsed,waiting,paused,changed):
        if self.root.state()!='normal':return
        if changed or self.pending or self.atlas.dirty:
            self.paint()
            self.pending=False
        note='Estimation en cours'
        if self.eta is not None:note='Reste pour cette passe   ≈   '+clock(max(0,self.eta-elapsed+self.updated))
        if self.last and self.last['stage']!='PACK':note='Contrôle du disque'
        if paused:note='En pause' if waiting else 'Fin du lot en cours…'
        self.field('time',f'Session   {clock(elapsed)}     •     {note}')
