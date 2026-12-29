"""Cinematic launcher. All input methods share the same targets and actions."""
from functools import lru_cache
from pathlib import Path
import os
import tempfile
import time
import tkinter as tk
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageOps, ImageTk
import workshops as ws

ART = ws.ROOT / 'dashboard_art'
LOCAL = ws.ROOT / '.oasis-local' / 'images'
# Share the existing press feedback duration with one carousel transition.
FEEDBACK_MS = 140
STEP_SECONDS = FEEDBACK_MS / 1000
RAIL = {'rail-left':-1, 'rail-right':1}
TABS = ('VR SOLO', 'QUEST 3S', 'ATELIER')
QUEST = ('quest', 'rubin', 'museum', 'voxel')
TOOLS = ('audio', 'face', 'solo', 'split', 'packaging')
LABEL = dict(zip(QUEST+TOOLS, ('Musée Vulkan', 'Rubin', 'Rapport Musée', 'Rapport Voxel',
                               'Audio', 'Visage', 'Flat Solo', 'Flat Split', 'Jaquettes DVD')))
SHEETS = {key:(sheet, index) for sheet, keys in [
    ('teams', ('team/planete','team/faune','team/moteur','world')),
    ('quest', QUEST), ('atelier', TOOLS[1:])] for index,key in enumerate(keys)}
MINT, WHITE, GOLD, RED = '#54ffc2', '#f9fcff', '#ffcc49', '#ff9288'
INK, DARK = '#031714', '#041b1f'
FONT = 'seguibl.ttf' if os.name == 'nt' else 'DejaVuSans-Bold.ttf'
SYMBOL = 'seguisym.ttf' if os.name == 'nt' else 'DejaVuSans.ttf'
MATERIALS = ('Boue','Neige','Eau','Mousse')
PROFILES = ('Complet','Sans immeuble','Sans arbres','Sans végétation','Terrain et véhicules')


def destination(key, role):
    return LOCAL / (key.replace('/', '_') + '-' + role + '.png')


def import_png(source, key, role):
    if Path(source).suffix.lower() != '.png':
        raise ValueError('Dépose une image PNG.')
    with Image.open(source, formats=['PNG']) as original:
        image = ImageOps.exif_transpose(original).convert('RGBA')
        unit = max(1, min(image.width//16, image.height//9))
        cropped = ImageOps.fit(image, (16*unit, 9*unit), Image.Resampling.LANCZOS,
                               centering=(0.5, 0.5))
    cropped.info.clear()
    dest = destination(key, role)
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as f:
        tmp = Path(f.name)
    try:
        cropped.save(tmp, format='PNG')
        tmp.replace(dest)
    finally:
        tmp.unlink(missing_ok=True)


@lru_cache(maxsize=6)
def sheet(name):
    with Image.open(ART / (name+'.jpg')) as src:
        return src.convert('RGB')


@lru_cache(maxsize=18)
def picture(key, role, size):
    path = destination(key, role)
    if path.is_file():
        try:
            with Image.open(path) as src:
                img = ImageOps.fit(src.convert('RGBA'), size, Image.Resampling.BILINEAR)
                bg = Image.new('RGB', size, DARK)
                bg.paste(img, mask=img.getchannel('A'))
                return bg
        except OSError:
            pass
    if key == 'audio' or (role == 'fond' and key in ('rubin', 'team/planete')):
        img = sheet(key.removeprefix('team/'))
    else:
        name, i = SHEETS.get(key, SHEETS['world'])
        atlas = sheet(name)
        w, h = atlas.width//2, atlas.height//2
        x, y = i%2*w, i//2*h
        img = atlas.crop((x+2, y+2, x+w-2, y+h-2))
    return ImageOps.fit(img, size, Image.Resampling.BILINEAR)


@lru_cache(maxsize=4)
def backdrop(key, size, system):
    image = picture(key, 'fond', size)
    if system:
        image = image.filter(ImageFilter.GaussianBlur(8))
    shade = Image.new('L', (3, 3))
    shade.putdata([180,155,125, 170,65,0, 220,130,50] if not system else [170]*9)
    return Image.composite(Image.new('RGB', size, '#001318'), image, shade.resize(size))


@lru_cache(maxsize=96)
def font(size, symbol=False):
    try:
        return ImageFont.truetype(SYMBOL if symbol else FONT, size)
    except OSError:
        return ImageFont.truetype('arialbd.ttf', size)


def branch(key):
    return ws.FLAT if key in ('solo','split') else key


def hit(box, x, y):
    return box[0] <= x < box[2] and box[1] <= y < box[3]


class Dashboard:
    def __init__(self, app, team):
        from tkinterdnd2 import DND_FILES
        self.app, self.team = app, team
        self.reset()
        c = self.canvas = tk.Canvas(app.root, bg=INK, highlightthickness=0)
        c.pack(fill='both', expand=True)
        self.item = c.create_image(0, 0, anchor='nw')
        c.bind('<Configure>', lambda e:self.invalidate())
        c.bind('<Motion>', self.motion)
        c.bind('<Leave>', lambda e:self.set_hover(None))
        c.bind('<ButtonPress-1>', self.press)
        c.bind('<ButtonRelease-1>', self.release)
        c.bind('<MouseWheel>', self.wheel)
        c.bind('<KeyPress>', self.keyboard)
        c.bind('<KeyRelease>', lambda e:self.keys.discard(e.keysym))
        c.bind('<FocusIn>', lambda e:self.invalidate())
        c.bind('<FocusOut>', lambda e:self.keys.clear())
        c.drop_target_register(DND_FILES)
        c.dnd_bind('<<DropEnter>>', self.drag)
        c.dnd_bind('<<DropPosition>>', self.drag)
        c.dnd_bind('<<DropLeave>>', self.leave)
        c.dnd_bind('<<Drop>>', self.drop)
        c.focus_set()
        app.root.after(250, self.clock)

    def reset(self):
        self.tab = 0
        self.selected = [None, 'rubin', 'audio']
        self.panel = None
        self.filter = 0
        self.slide = None
        self.hold = None
        self.featured = set()
        self.scroll = 0
        self.focus = self.hover = self.pressed = self.dragging = None
        self.boxes, self.rows, self.keys = {}, [], set()
        self.pending = False
        self.message, self.until = '', 0
        self.started = {}
        self.flash = None
        self.click_left = False
        self.size = (1440,810)

    def config(self, text):
        self.message, self.until = text, time.monotonic()+5
        self.invalidate()

    def invalidate(self):
        if not self.pending and not self.app.closing:
            self.pending = True
            self.app.root.after_idle(self.draw)

    def clock(self):
        if self.message and time.monotonic() >= self.until:
            self.message = ''
            self.invalidate()
        if (self.app.busy or self.app.scanning) and self.canvas.winfo_viewable() and self.app.root.focus_displayof() is self.canvas:
            self.invalidate()
        self.app.root.after(250, self.clock)

    def draw(self):
        self.pending = False
        w, h = self.canvas.winfo_width(), self.canvas.winfo_height()
        if min(w,h) <= 1:
            return
        frame = self.render(w,h)
        self.photo = ImageTk.PhotoImage(frame)
        self.canvas.itemconfigure(self.item, image=self.photo)

    def name(self, key):
        return LABEL[key] if key in LABEL else self.team(key)

    def teams(self):
        a = self.app
        return sorted((k for k in a.states if k != ws.FLAT),
                      key=lambda k: (-a.plays.get(k,0), {'team/planete':0,'team/faune':1,'team/moteur':2}.get(k,3), k))

    def entries(self):
        if self.tab:
            return QUEST if self.tab == 1 else TOOLS
        a = self.app
        active = [k for k in self.teams() if not a.reserved(k)]
        self.featured = set(active[:3]) | a.this_week | a.enabled | a.busy.keys()
        if a.weekly:
            active.sort(key=lambda k: k not in self.featured)
        return active

    def toc(self, pressed=False):
        if self.app.sound and os.name == 'nt':
            import winsound
            try:
                winsound.PlaySound(str(ART / ('press.wav' if pressed else 'focus.wav')),
                                   winsound.SND_FILENAME | winsound.SND_ASYNC | winsound.SND_NODEFAULT)
            except RuntimeError:
                pass

    def target(self, event):
        return next((key for key, box in self.boxes.items() if hit(box,event.x,event.y)), None)

    def set_hover(self, key):
        if self.hover == key:
            return
        self.hover = key
        self.canvas.config(cursor='hand2' if key else 'arrow')
        if key:
            self.toc()
        self.invalidate()

    def motion(self, event):
        self.set_hover(self.target(event))

    def press(self, event):
        self.canvas.focus_set()
        self.pressed = self.target(event)
        if self.pressed in RAIL:
            self.toc(True)
            self.select_step(RAIL[self.pressed])
            self.begin_hold(None, RAIL[self.pressed])
            self.invalidate()
            return
        if self.pressed:
            box = self.boxes[self.pressed]
            self.click_left = event.x < (box[0]+box[2])/2
            self.focus = self.pressed
            self.toc(True)
            self.invalidate()

    def release(self, event):
        key, self.pressed = self.pressed, None
        if key in RAIL:
            self.hold = None
        elif key and self.target(event) == key:
            self.activate(key, mouse=True)
        self.invalidate()

    def drop_zone(self, event):
        if self.panel or not self.current:
            return None
        x = int(event.x_root)-self.canvas.winfo_rootx()
        y = int(event.y_root)-self.canvas.winfo_rooty()
        for key, box in self.boxes.items():
            if key.startswith('tile:') and hit(box,x,y):
                return key[5:], 'vignette'
        if 0 <= x < self.size[0] and 0 <= y < self.shelf:
            return self.current, 'fond'
        return None

    def drag(self, event):
        zone = self.drop_zone(event)
        if self.dragging != zone:
            self.dragging = zone
            self.invalidate()
        return 'copy' if zone else 'refuse_drop'

    def leave(self, event):
        self.dragging = None
        self.invalidate()

    def drop(self, event):
        zone = self.drop_zone(event)
        self.leave(event)
        files = self.canvas.tk.splitlist(event.data)
        if not zone or len(files) != 1:
            self.config('Dépose un PNG à la fois sur le fond ou une vignette.')
            return 'refuse_drop'
        key, role = zone
        def finish(f):
            if f.exception():
                self.config('PNG non enregistré · ' + str(f.exception()))
            else:
                self.clear_art()
                self.config(f'{self.name(key)} · Image enregistrée')
        self.config('Recadrage du PNG…')
        self.app.submit(lambda: import_png(files[0], key, role), finish)
        return 'copy'

    def clear_art(self):
        picture.cache_clear()
        backdrop.cache_clear()
        self.invalidate()

    def keyboard(self, event):
        key = event.keysym
        arrows = {'Left':(-1,0), 'Right':(1,0), 'Up':(0,-1), 'Down':(0,1)}
        if key in arrows:
            self.move(*arrows[key])
        elif key not in self.keys:
            self.keys.add(key)
            if key in ('Return','space'): self.activate(self.focus)
            elif key == 'Escape': self.back()
            elif key == 'F5': self.activate('refresh')
            elif key == 'F2': self.activate('edit')
            elif key in ('Prior','Next'): self.cycle(-1 if key=='Prior' else 1)
            elif key in ('x','y'): self.flat_setting(key)

    def begin_hold(self, port, direction):
        self.hold = (port, direction, time.monotonic()+2*STEP_SECONDS)

    def advance_ribbon(self, held):
        # Called from the XInput tick, including frames without a new button edge.
        if self.panel or self.tab or self.app.closing:
            self.hold = self.slide = None
            return
        if self.slide:
            self.invalidate()
        if not self.hold:
            return
        port, direction, due = self.hold
        if port is None:
            down = self.pressed == self.hover and RAIL.get(self.pressed) == direction
        else:
            down = port < len(held) and ((held[port] or 0) & 15) == (8 if direction>0 else 4)
        if not down or not (self.focus or '').startswith('tile:'):
            self.hold = None
        elif time.monotonic() >= due:
            self.select_step(direction)
            self.hold = port, direction, time.monotonic()+STEP_SECONDS
            self.toc()
            self.invalidate()

    def pad(self, port, edges):
        self.hold = None
        for mask, x, y in ((1,0,-1),(2,0,1),(4,-1,0),(8,1,0)):
            if edges & mask:
                self.move(x,y)
                if x and not self.tab and not self.panel and (self.focus or '').startswith('tile:'):
                    self.begin_hold(port,x)
                return
        if edges & 0x1000: self.activate(self.focus, port)
        elif edges & 0x2000: self.back()
        elif edges & 0x10: self.activate('system')
        elif edges & 0x300: self.cycle(-1 if edges & 0x100 else 1)
        elif edges & 0xc000: self.flat_setting('x' if edges & 0x4000 else 'y')

    def flat_setting(self, key):
        if not self.panel and self.current in ('solo','split'):
            if key == 'x': self.app.material = (self.app.material+1)%len(MATERIALS)
            else: self.app.profile = (self.app.profile+1)%len(PROFILES)
            self.toc(True)
            self.invalidate()

    def back(self):
        if self.panel:
            self.panel, self.focus = None, None
        elif self.focus and self.focus.startswith('tile:'):
            self.focus = None
        elif self.current:
            self.focus = 'tile:'+self.current
        else:
            self.focus = 'system'
        self.hover = None
        self.toc()
        self.invalidate()

    def cycle(self, direction):
        if self.panel:
            if self.panel == 'teams':
                self.change_filter(direction)
            return
        self.tab = (self.tab+direction)%len(TABS)
        self.focus = self.hover = None
        self.toc()
        self.invalidate()

    def change_filter(self, step):
        self.filter = (self.filter+step)%3
        self.scroll = 0
        self.focus = 'filter'
        self.invalidate()

    def wheel(self, event):
        step = 1 if event.delta < 0 else -1
        if self.panel == 'teams':
            self.scroll += step
        elif not self.panel and self.current:
            self.hover = None
            self.select_step(step)
            self.toc()
        self.invalidate()

    def select_step(self, step):
        entries = self.entries()
        current = self.selected[self.tab]
        if current in entries:
            key = entries[(entries.index(current)+step)%len(entries)]
            if self.tab == 0 and len(entries) >= 3:
                self.slide = (key, step, time.monotonic())
            self.selected[self.tab] = key
            self.focus = 'tile:'+key

    def move(self, x, y):
        self.hover = None
        if self.focus not in self.boxes:
            return
        if self.panel:
            self.move_system(x,y)
        elif x and self.focus.startswith('tile:'):
            self.select_step(x)
        else:
            row = next(i for i,r in enumerate(self.rows) if self.focus in r)
            keys = self.rows[row]
            if x:
                self.focus = keys[(keys.index(self.focus)+x)%len(keys)]
            elif 0 <= row+y < len(self.rows):
                dest = self.rows[row+y]
                if dest[0].startswith('tile:'):
                    self.focus = 'tile:'+self.current
                else:
                    self.focus = dest[min(keys.index(self.focus),len(dest)-1)] if row == 1 else dest[0]
        self.toc()
        self.invalidate()

    def move_system(self, x, y):
        left, right = self.rows
        if self.focus in left:
            if x > 0 and right:
                if self.focus.startswith('menu:'):
                    self.panel = self.focus[5:]
                    self.focus = {'teams':'filter','interface':'sound','images':'reset:fond'}[self.panel]
                else:
                    self.focus = right[0]
            elif y:
                self.focus = left[(left.index(self.focus)+y)%len(left)]
                if self.focus.startswith('menu:'):
                    self.panel = self.focus[5:]
        elif self.focus == 'filter' and x:
            self.change_filter(x)
        elif x < 0:
            self.focus = 'menu:'+self.panel
        elif self.focus in right and y:
            i = right.index(self.focus)+y
            if self.focus.startswith('mandate:') and ((i == 0 and self.scroll) or
                    (i == len(right) and self.scroll+4 < len(self.filtered))):
                self.scroll += y
                self.focus = 'mandate:'+self.filtered[self.scroll+(3 if y > 0 else 0)]
            elif 0 <= i < len(right):
                self.focus = right[i]
            elif i < 0:
                self.focus = 'menu:'+self.panel

    def activate(self, key, port=None, mouse=False):
        if not key:
            return
        if not mouse:
            self.hover = None
            self.toc(True)
        self.flash = key
        self.app.root.after(FEEDBACK_MS, lambda:self.unflash(key))
        a = self.app
        if key in ('prev','next'):
            self.cycle(-1 if key == 'prev' else 1)
        elif key == 'system':
            self.panel = None if self.panel else 'teams'
            self.focus = 'menu:teams' if self.panel else None
        elif key.startswith('tile:'):
            self.selected[self.tab] = key[5:]
            self.focus = None
        elif key.startswith('menu:'):
            self.panel = key[5:]
            self.focus = {'teams':'filter','interface':'sound','images':'reset:fond'}[self.panel]
        elif key == 'filter':
            self.change_filter(-1 if mouse and self.click_left else 1)
        elif key.startswith('mandate:'):
            a.toggle(key[8:])
            self.focus = 'filter'
        elif key in ('sound','weekly'):
            setattr(a,key,not getattr(a,key))
            a.save(a.titles,a.parked)
        elif key.startswith('reset:'):
            if self.current:
                try:
                    destination(self.current,key[6:]).unlink(missing_ok=True)
                    self.clear_art()
                except OSError as exc:
                    self.config(str(exc))
        elif key in ('material','profile'):
            self.flat_setting('x' if key=='material' else 'y')
        elif a.available(key):
            a.invoke(key, port)
        else:
            self.config('Opération déjà en cours' if a.busy else 'Synchronisation en cours')
        self.invalidate()

    def unflash(self, key):
        if self.flash == key:
            self.flash = None
            self.invalidate()

    # Logical layout in 1440 × 810 coordinates, native-resolution text.
    def box(self, x,y,w,h):
        return (round(x*self.sx),round(y*self.sy),round((x+w)*self.sx),round((y+h)*self.sy))

    def text(self,x,y,label,size,width,color=WHITE,center=False,symbol=False):
        label = ' '.join(str(label).split())
        if not label or width <= 0:
            return
        px = max(1,round(size*self.scale))
        face = font(px,symbol)
        length = face.getlength(label)
        if length > width*self.sx:
            face = font(max(12,int(px*width*self.sx/length)),symbol)
        if face.getlength(label) > width*self.sx:
            while len(label)>1 and face.getlength(label+'…') > width*self.sx:
                label = label[:-1]
            label += '…'
        self.d.text((x*self.sx,y*self.sy),label,font=face,anchor='mm' if center else 'lm',
                    fill=color,stroke_width=0 if color == INK else int(size>=30),
                    stroke_fill=color)

    def rect(self,box,fill=None,outline=None,thick=2,radius=16):
        if fill is None and outline is None:
            return
        self.d.rounded_rectangle(box,round(radius*self.scale),fill,outline,max(1,round(thick*self.scale)))

    def control(self,key,x,y,w,h,label='',size=28,sub='',icon='',plain=False,primary=False,enabled=True):
        box = self.box(x,y,w,h)
        self.boxes[key] = box
        focus = key == (self.hover or self.focus)
        down = key in (self.flash,self.pressed)
        fill = MINT if primary else None if plain else '#031a20da'
        color = INK if primary else WHITE
        if down:
            fill, color = (INK,MINT) if primary else (MINT,INK)
        elif not enabled:
            color, fill = '#c9d7db','#0c2935e0'
        elif focus and not primary:
            fill = '#104842e8'
        if focus:
            for pad,alpha in ((9,35),(6,65),(3,220)):
                self.rect(self.box(x-pad,y-pad,w+2*pad,h+2*pad),None,(84,255,194,alpha),3,16+pad)
        self.rect(box,fill,WHITE if focus else None if plain else MINT if primary else '#e1edee',3)
        left = 0
        if icon:
            left = w*.88 if not label else min(w*.25,h*.86)
            self.text(x+left*.57,y+h/2,icon,min(55,h*(.85 if not label else .58)),left*.85,color,True,True)
        cx = x+(w+left)/2
        self.text(cx,y+h*(.34 if sub else .5),label,size,w-left-16,color,True)
        if sub:
            self.text(cx,y+h*.74,sub,29,w-left-16,color,True)
        return color

    def header(self):
        # Wireframe globe and orbit
        for width in (64,39,14):
            self.d.ellipse(self.box(61-width/2,13,width,50),outline=WHITE,width=max(1,round(1.7*self.scale)))
        self.d.ellipse(self.box(29,26,64,24),outline=WHITE,width=max(1,round(self.scale)))
        self.d.arc(self.box(10,24,102,29),-30,203,fill=WHITE,width=max(2,round(3*self.scale)))
        self.text(118,38,self.app.titles[0],36,307)
        self.text(720,38,TABS[self.tab],40,285,WHITE,True)
        for x,label in ((476,'L1'),(964,'R1')):
            self.rect(self.box(x-30,20,60,36),None,WHITE,2,8)
            self.text(x,38,label,23,50,WHITE,True)
        if not self.panel:
            self.control('prev',517,9,55,58,'‹',47,plain=True)
            self.control('next',868,9,55,58,'›',47,plain=True)
            self.control('refresh',1118,9,74,58,'',icon='↻',plain=True)
        else:
            self.text(545,38,'‹',47,55,WHITE,True)
            self.text(895,38,'›',47,55,WHITE,True)
        self.control('system',1215,9,210,58,'Système',29,icon='⚙',plain=True,primary=bool(self.panel))

    def render(self,w,h):
        self.size = (w,h)
        self.sx,self.sy = w/1440,h/810
        self.scale = min(self.sx,self.sy)
        a = self.app
        now = time.monotonic()
        self.started = {k:self.started.get(k,now) for k in a.busy}
        cards = self.entries()
        if self.selected[self.tab] not in cards:
            self.selected[self.tab] = cards[0] if cards else None
        self.current = self.selected[self.tab]
        self.boxes = {}
        frame = backdrop(self.current or 'team/planete',self.size,bool(self.panel)).copy()
        self.frame = frame
        self.d = ImageDraw.Draw(frame,'RGBA')
        if self.panel:
            self.settings()
        else:
            self.home(cards)
        self.header()
        if self.focus not in self.boxes:
            self.focus = self.rows[0][0] if self.panel else self.rows[1][0]
            self.invalidate()
        if self.hover and self.hover not in self.boxes:
            self.hover = None
            self.invalidate()
        if self.dragging:
            key,role = self.dragging
            if role=='vignette' and 'tile:'+key in self.boxes:
                self.rect(self.boxes['tile:'+key],'#06201ccc',MINT,5)
            self.rect(self.box(848,99,540,65),'#042022ee',MINT,3)
            self.text(1118,132,'Déposer le PNG · '+self.name(key)+' / '+role,23,508,MINT,True)
        elif self.message:
            self.rect(self.box(320,82,800,52),'#00191bfa',MINT,1)
            self.text(720,108,self.message,21,766,WHITE,True)
        elif a.scanning or 'échouée' in a.sync_note:
            label = f'{a.sync_note} · {now-a.sync_start:.1f} s' if a.scanning else a.sync_note
            self.rect(self.box(907,85,500,43),'#00181ddd')
            self.text(1157,106,label,20,470,GOLD,True)
        return frame

    def elapsed(self,key):
        return f'{int(time.monotonic()-self.started[key])} s'

    def home(self,cards):
        a, key = self.app,self.current
        top = (480,538,580)[self.tab]
        self.shelf = round(top*self.sy)
        self.d.rectangle((0,self.shelf,*self.size),fill='#00171bf6')
        title = 'Cette semaine' if a.weekly and key in self.featured else 'Équipes'
        self.text(36,top+32,(title,'Quest 3S','Atelier')[self.tab],41,610)
        self.rows = [['prev','next','refresh','system']]
        if not key:
            self.text(52,225,'VR Solo',86,800)
            self.text(52,310,'Lecture des équipes…' if a.scanning else 'Aucune équipe active',34,760)
            self.control('menu:teams',52,369,420,92,'Gérer les équipes',34,primary=True)
            self.rows.append(['menu:teams'])
            return
        self.text(44,208,self.name(key),106,870)
        owner = branch(key)
        state = a.states.get(owner)
        detail, color = '',WHITE
        actions = []
        if state:
            detail = ('À jour' if state.behind == 0 else 'À installer' if state.behind is None
                      else f'{state.behind} commit{"s" if state.behind>1 else ""} en attente')
            revision = state.built or state.head or state.target
            actions.append((key,state.action,'#'+revision[:7],'▶' if state.action=='Jouer' else '↓'))
            resume = owner == 'team/planete-visites' and a.planet_paused and state.built
            if state.needs_compile or resume:
                actions.append(('compile:'+key,'Reprendre' if resume else 'Compiler','#'+state.head[:7],'⚙'))
                if state.behind == 0:
                    detail = 'Tuiles conservées · En pause' if resume else 'Sources à jour · Compilation disponible'
            if state.next_commit:
                actions.append(('pull:'+key,'Pull','#'+state.next_commit[:7],'↓'))
            if state.error or a.failures.get(owner):
                detail,color = a.failures.get(owner) or state.error,RED
        elif self.tab == 1:
            owner = 'rubin' if key=='rubin' else 'quest'
            if key in ('rubin','quest'):
                detail = 'USB · '+('Rubin' if key=='rubin' else 'Quest 3S '+a.quest_version)
                actions = [(key,'Déployer par USB','','⇩'),
                           ('race-report' if key=='rubin' else 'museum',
                            'Rapport Rubin' if key=='rubin' else 'Rapport Musée','','▥')]
            else:
                actions = [(key,'Lire par USB','','⇩')]
        elif owner == ws.FLAT:
            detail = 'En attente de la branche multijoueur'
            actions = [('refresh','Actualiser','','↻')]
        else:
            actions = [(key,'Ouvrir','','♫' if key=='audio' else '↗')]
        if a.game is not None and owner == a.active:
            actions[0] = ('stop','Forcer l’arrêt',f'PID {a.game.pid}','■')
        if owner in a.busy:
            detail,color = a.busy[owner]+' · '+self.elapsed(owner),GOLD
        self.text(48,294,detail,39,870,color)
        self.rows.append([entry[0] for entry in actions])
        if not self.focus or (self.focus not in self.rows[0]+self.rows[1] and
                              not self.focus.startswith('tile:') and self.focus not in ('material','profile','usb-log')):
            self.focus = actions[0][0]
        for i,(action,label,sub,icon) in enumerate(actions):
            width = 332 if sub else 396
            self.control(action,48+i*(width+22),338,width,120,label,54 if sub else 42,sub,icon,
                         primary=i==0,enabled=a.available(action))
        if owner == ws.FLAT:
            self.control('material',48,490,217,57,'X   '+MATERIALS[a.material],24)
            self.control('profile',280,490,377,57,'Y   '+PROFILES[a.profile],24)
            self.rows.append(['material','profile'])
        if self.tab == 1:
            self.control('usb-log',1110,top+4,300,53,'Journal USB  ↗',29,plain=True)
            self.rows.append(['usb-log'])
        count = (3,4,5)[self.tab]
        idx = cards.index(key)
        if self.tab == 0 and len(cards)>1:
            self.control('rail-left',1152,top+6,74,51,'‹',43)
            self.text(1280,top+32,f'{idx+1} / {len(cards)}',23,102,WHITE,True)
            self.control('rail-right',1334,top+6,74,51,'›',43)
        width = (1440-64-16*(count-1))/count
        height = min(width*9/16*self.sx/self.sy,810-top-76)
        width = min(width,height*16/9*self.sy/self.sx)
        origin = (1440-count*width-(count-1)*16)/2
        # The selected team anchors the left edge. Move the outgoing image
        # through the viewport as the next one enters from the opposite side.
        ring = self.tab == 0 and len(cards) >= count
        visible = [cards[(idx+i)%len(cards)] for i in range(count)] if ring else cards
        self.rows.append(['tile:'+entry for entry in visible])
        shift = 0
        if self.slide and ring and self.slide[0] == key:
            _, direction, began = self.slide
            remaining = max(0, 1-(time.monotonic()-began)/STEP_SECONDS)
            shift = direction*remaining**2
        if not shift:
            self.slide = None
        slots = list(range(len(visible)))
        if shift:
            slots.append(-1 if shift>0 else count)
        for i in slots:
            entry = cards[(idx+i)%len(cards)] if ring else visible[i]
            self.tile(entry,origin+(width+16)*(i+shift),top+64,width,height)

    def tile(self,key,x,y,w,h):
        target = 'tile:'+key
        box = self.box(x,y,w,h)
        if target in self.boxes:
            # Retain the larger fragment as the focus and drop target.
            def coverage(b):
                return min(self.size[0],b[2])-max(0,b[0])
            self.boxes[target] = max(self.boxes[target], box, key=coverage)
        else:
            self.boxes[target] = box
        size = (box[2]-box[0],box[3]-box[1])
        image = picture(key,'vignette',size)
        mask = Image.new('L',size,0)
        ImageDraw.Draw(mask).rounded_rectangle((0,0,size[0]-1,size[1]-1),round(15*self.scale),255)
        tile = image.copy()
        shade = Image.new('L',(1,4))
        shade.putdata([0,0,85,225])
        tile.paste(INK,(0,0,*size),shade.resize(size))
        self.frame.paste(tile,box[:2],mask)
        focused = (self.hover or self.focus)==target
        selected = self.current == key
        if focused:
            self.rect(self.box(x-5,y-5,w+10,h+10),None,WHITE,3,19)
        self.rect(box,'#54ffc286' if target in (self.flash,self.pressed) else None,
                  MINT if selected or focused else '#b6c3c3',5 if selected or focused else 1)
        owner = branch(key)
        if key in ('museum','voxel'): owner = 'quest'
        busy = self.app.busy.get(owner)
        self.text(x+18,y+h-(68 if busy else 36),self.name(key),42 if not self.tab else 31,w-36)
        if busy:
            self.text(x+18,y+h-27,busy+' · '+self.elapsed(owner),25,w-36,GOLD)

    def settings(self):
        a = self.app
        self.text(42,150,'Système',77,600)
        menus = [('teams','Équipes','☷'), ('interface','Interface','⚙'), ('images','Images','▧')]
        left = []
        for i,(panel,title,icon) in enumerate(menus):
            key = 'menu:'+panel
            self.control(key,36,230+i*115,373,94,title,35,icon=icon,primary=self.panel==panel)
            left.append(key)
        lag = f'  +{a.lag}' if a.lag else ''
        if a.game is not None:
            self.control('stop',36,575,373,96,'Forcer l’arrêt',32,
                         self.name(a.active),'■',enabled=a.available('stop'))
            left.append('stop')
        else:
            self.control('update',36,575,373,96,a.busy.get('update','Mettre à jour'),32,
                         'le lanceur'+lag,'↓',enabled=a.available('update'))
            left.append('update')
        self.control('quit',36,690,373,71,'Quitter',29,plain=True)
        left.append('quit')
        self.rect(self.box(445,195,952,485),'#001619ce','#829693')
        self.text(478,245,dict((k,t) for k,t,_ in menus)[self.panel],48,850)
        right = []
        if self.panel == 'teams':
            label = ('Sans mandat','Actives','Toutes')[self.filter]
            self.filtered = [k for k in self.teams() if self.filter==2 or a.reserved(k)==(self.filter==0)]
            self.scroll = min(max(0,self.scroll), max(0,len(self.filtered)-4))
            self.control('filter',475,288,890,68,'‹       '+label+f'  ({len(self.filtered)})       ›',34)
            right.append('filter')
            for i,key in enumerate(self.filtered[self.scroll:self.scroll+4]):
                state = a.states[key]
                status = 'Jamais installée' if state.action=='Installer' else 'En réserve' if a.reserved(key) else state.action
                target = 'mandate:'+key
                self.switch(target,371+i*74,self.name(key),not a.reserved(key),status)
                right.append(target)
            if not self.filtered:
                self.text(500,428,'Aucune équipe dans ce filtre',30,835)
        elif self.panel == 'interface':
            self.switch('sound',299,'Sons de navigation',a.sound)
            self.switch('weekly',381,'Favoris en premier',a.weekly)
            self.control('edit',480,475,875,75,'Modifier les titres',32)
            self.text(485,586,a.titles[1],25,860)
            self.text(485,633,a.sync_note,23,860,MINT)
            right = ['sound','weekly','edit']
        else:
            self.text(480,320,self.name(self.current) if self.current else 'Aucune sélection',37,860,MINT)
            self.text(480,390,'Dépose un PNG sur le fond ou une vignette.',28,865)
            self.text(480,433,'Copie locale · Recadrage centré 16:9',25,865)
            for i,role in enumerate(('fond','vignette')):
                key = 'reset:'+role
                label = 'Rétablir le fond' if i==0 else 'Rétablir la vignette'
                self.control(key,480,486+i*89,880,72,label,30)
                right.append(key)
        self.rows = [left,right]
        if self.focus not in left+right:
            self.focus = 'menu:'+self.panel
        self.text(510,737,'A   Choisir      B   Retour',27,600)
        self.text(1140,737,'L1 / R1   Filtre' if self.panel=='teams' else '',23,250,MINT)

    def switch(self,key,y,title,active,detail=''):
        self.control(key,473,y,890,66,plain=True)
        color = INK if key in (self.flash, self.pressed) else WHITE
        self.text(491,y+33,title,29,385 if detail else 710,color)
        self.text(904,y+33,detail,24,315,color)
        self.rect(self.box(1240,y+10,100,46),MINT if active else '#607174',radius=23)
        self.d.ellipse(self.box(1298 if active else 1245,y+15,36,36),fill=INK if active else WHITE)
