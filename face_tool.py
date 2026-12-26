"""Face reconstruction workspace; first stage: isolated bootstrap and source discovery."""
import os
from pathlib import Path
import queue
import subprocess
import sys
import threading
if __name__ != '__main__':
    import tkinter as tk
    from tkinter import filedialog


def preview(source):
    """Read the original neutral facial triangles, without runtime groom or edits."""
    import struct
    import numpy as np
    parts = []
    for filename, magic in [('Lara20.bin',0x4130324c),('Lara20.face',0x41303246)]:
        with (source / filename).open('rb') as f:
            def read(n):
                b = f.read(n)
                if len(b) != n:
                    raise ValueError(filename+' tronqué')
                return b
            if struct.unpack('<I',read(4))[0] != magic:
                raise ValueError('Signature invalide : '+filename)
            while True:
                tag = read(1)[0]
                if tag in (254,255):
                    break
                kit, group = tag >> 2, tag & 3
                color = tuple(read(4)[:3])
                nv, ni = struct.unpack('<II',read(8))
                if not (0 < nv <= 65535 and 0 < ni <= 600000 and ni % 3 == 0 and kit <= 9):
                    raise ValueError('Bloc invalide : '+filename)
                idx = np.frombuffer(read(ni*2),dtype='<u2').reshape(-1,3)
                if idx.max() >= nv:
                    raise ValueError('Indice invalide')
                raw = read(nv*9)
                f.seek(nv*9*({1:9,2:21}.get(group,1)-1),1)
                if kit or not (color == (0xb8,0x79,0x56) or group == 2):
                    continue
                vertices = np.ndarray((nv,3),dtype='<i2',buffer=raw,strides=(9,2)).astype(float)/16000
                # Existing engine neckline cutoff from LaraReview.h.
                idx = idx[np.all(vertices[idx,1] > 1.565,axis=1)]
                if len(idx):
                    used, inverse = np.unique(idx,return_inverse=True)
                    parts.append((vertices[used],inverse.reshape(-1,3),color))
                    print(f'{filename}: groupe={group} couleur={color} triangles={len(idx)}',flush=True)
    if not parts:
        raise ValueError('Aucun groupe facial')
    return parts

def render_mica(path, output, angle, width, height, flame=False):
    import numpy as np
    from PIL import Image, ImageDraw
    vertices, faces = [], []
    for line in path.read_text(encoding='utf-8').splitlines():
        fields = line.split()
        if not fields: continue
        if fields[0]=='v': vertices.append([float(x) for x in fields[1:4]])
        elif fields[0]=='f': faces.append([int(x.split('/')[0])-1 for x in fields[1:4]])
    p=np.asarray(vertices)
    idx=np.asarray(faces)
    if not len(p) or not len(idx): raise ValueError('Mesh MICA vide')
    p -= (p.min(0)+p.max(0))/2
    a=np.deg2rad(angle)
    p=p @ np.array([[np.cos(a),0,-np.sin(a)],[0,1,0],[np.sin(a),0,np.cos(a)]])
    scale=min(width,height)/np.linalg.norm(np.ptp(p,axis=0))
    screen=p[:,:2]*[scale,-scale]+[width/2,height/2]
    q=p[idx]
    n=np.cross(q[:,1]-q[:,0],q[:,2]-q[:,0])
    lengths=np.linalg.norm(n,axis=1)
    image=Image.new('RGB',(width,height),'#203f40')
    draw=ImageDraw.Draw(image)
    for k in np.argsort(q[:,:,2].mean(1)):
        if lengths[k]:
            shade=abs(n[k,2])/lengths[k]
            draw.polygon([tuple(x) for x in screen[idx[k]]],fill=tuple(round(c*shade) for c in ((184,121,86) if flame else (220,200,185))))
    image.save(output)
    print(f'{"FLAME" if flame else "MICA"} : {len(p)} sommets, {len(idx)} triangles',flush=True)

def render_mesh(source, output, angle, width, height):
    import numpy as np
    from PIL import Image, ImageDraw
    parts = preview(source)
    points = np.concatenate([p for p, _, _ in parts])
    center = (points.min(0) + points.max(0)) / 2
    a = np.deg2rad(angle)
    rotation = np.array([[np.cos(a),0,np.sin(a)],[0,1,0],[-np.sin(a),0,np.cos(a)]])
    scale = min(width,height) / np.linalg.norm(np.ptp(points,axis=0))
    triangles = []
    for p, idx, color in parts:
        p = (p-center) @ rotation.T
        q = p[idx]
        n = np.cross(q[:,1]-q[:,0],q[:,2]-q[:,0])
        lengths = np.linalg.norm(n,axis=1)
        screen = p[:,:2]*[-scale,-scale]+[width/2,height/2]
        for k in np.flatnonzero(lengths):
            shade = abs(n[k,2])/lengths[k]
            triangles.append((q[k,:,2].mean(),screen[idx[k]],tuple(round(c*shade) for c in color)))
    image = Image.new('RGB',(width,height),'#203f40')
    draw = ImageDraw.Draw(image)
    for _,coords,rgb in sorted(triangles,key=lambda t:-t[0]):
        draw.polygon([tuple(x) for x in coords],fill=rgb)
    image.save(output)
    print(f'Mesh facial original : {len(triangles)} triangles rendus',flush=True)

def detect_photo(input_path, output_path):
    from PIL import Image, ImageOps, ImageDraw
    import json
    path = Path(input_path)
    cache = path.with_suffix('.landmarks.json')
    if cache.is_file() and cache.stat().st_mtime_ns >= path.stat().st_mtime_ns:
        try:
            data = json.loads(cache.read_text(encoding='utf-8'))
            with Image.open(path) as original:
                image = ImageOps.exif_transpose(original).convert('RGB')
            if data['model']=='face_landmarker/float16/1' and (data['width'],data['height'])==image.size:
                image.thumbnail((400,240))
                draw = ImageDraw.Draw(image)
                for face in data['faces']:
                    for p in face:
                        x,y=p['x']*image.width,p['y']*image.height
                        draw.ellipse((x-1,y-1,x+1,y+1),fill='#00ffcc')
                image.save(output_path)
                print(f'{path.name}: repères réutilisés (cache)',flush=True)
                return
        except (ValueError,KeyError,TypeError,OSError):
            pass
    import numpy as np
    import mediapipe as mp
    from mediapipe.tasks import python
    from mediapipe.tasks.python import vision
    import urllib.request
    root = Path(os.environ.get('LOCALAPPDATA',str(Path.home())))/'OASIS'/'faces'
    model = root/'face_landmarker.task'
    if not model.is_file():
        url = 'https://storage.googleapis.com/mediapipe-models/face_landmarker/face_landmarker/float16/1/face_landmarker.task'
        print('Téléchargement modèle : '+url,flush=True)
        temp = model.with_suffix('.download')
        urllib.request.urlretrieve(url,temp)
        temp.replace(model)
    with Image.open(input_path) as original:
        image = ImageOps.exif_transpose(original).convert('RGB')
    options = vision.FaceLandmarkerOptions(base_options=python.BaseOptions(model_asset_path=str(model)),running_mode=vision.RunningMode.IMAGE)
    with vision.FaceLandmarker.create_from_options(options) as detector:
        result = detector.detect(mp.Image(image_format=mp.ImageFormat.SRGB,data=np.array(image)))
    import json
    path = Path(input_path)
    landmarks = [[{'x':p.x,'y':p.y,'z':p.z} for p in face] for face in result.face_landmarks]
    path.with_suffix('.landmarks.json').write_text(json.dumps({'image':path.name,'width':image.width,'height':image.height,'model':'face_landmarker/float16/1','faces':landmarks}),encoding='utf-8')
    image.thumbnail((400,240))
    draw = ImageDraw.Draw(image)
    for face in result.face_landmarks:
        for p in face:
            x,y = p.x*image.width,p.y*image.height
            draw.ellipse((x-1,y-1,x+1,y+1),fill='#00ffcc')
    print(f'{path.name}: {len(result.face_landmarks)} visage(s), {sum(map(len,result.face_landmarks))} repères détectés',flush=True)
    image.save(output_path)


def analyze_all(source, refs, output):
    import json
    import tempfile
    from PIL import Image
    import numpy as np
    output.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        for path in sorted(refs.iterdir()):
            if path.suffix.lower() not in ('.jpg','.jpeg','.png','.webp','.jfif'):
                continue
            try:
                detect_photo(path,tmp/'photo.png')
            except Exception as exc:
                print(f'ERREUR {path.name}: {exc}',flush=True)
        # Render at the native reference image dimensions, using the same
        # projection as the existing preview, then detect the same landmarks.
        photos = sorted(refs.glob('*.landmarks.json'))
        dimensions = [json.loads(p.read_text(encoding='utf-8')) for p in photos]
        if not dimensions:
            raise ValueError('Aucune référence détectée')
        width = max(p['width'] for p in dimensions)
        height = max(p['height'] for p in dimensions)
        for yaw in (0,-45,45):
            path = output/f'Lara-{yaw}.png'
            render_mesh(source,path,yaw,width,height)
            detect_photo(path,output/f'Lara-{yaw}-repères.png')
            data = json.loads(path.with_suffix('.landmarks.json').read_text(encoding='utf-8'))
            if not data['faces']:
                print(f'Lara {yaw}: aucune détection, correspondance impossible sur cette vue',flush=True)
                continue
            parts = preview(source)
            points = np.concatenate([p for p,_,_ in parts])
            center = (points.min(0)+points.max(0))/2
            a = np.deg2rad(yaw)
            rotation = np.array([[np.cos(a),0,np.sin(a)],[0,1,0],[-np.sin(a),0,np.cos(a)]])
            scale = min(width,height)/np.linalg.norm(np.ptp(points,axis=0))
            rotated = (points-center)@rotation.T
            screen = rotated[:,:2]*[-scale,-scale]+[width/2,height/2]
            matches=[]
            for i,p in enumerate(data['faces'][0]):
                pixel=np.array([p['x']*width,p['y']*height])
                # Candidate only: nearest projected vertex, not a verified
                # anatomical match or visibility-tested surface intersection.
                d=np.linalg.norm(screen-pixel,axis=1)
                j=int(np.argmin(d))
                matches.append({'landmark':i,'candidate_xyz':points[j].tolist(),'pixel_error':float(d[j])})
            (output/f'Lara-{yaw}-candidates.json').write_text(json.dumps(matches),encoding='utf-8')
            print(f'Lara {yaw}: {len(matches)} candidats projetés (non validés)',flush=True)

def sculpt_preview(source, refs, analysis, output, angle, width, height, amount):
    """Experimental landmark-driven deformation, not a metric reconstruction."""
    import numpy as np
    import json
    from PIL import Image, ImageDraw
    parts = preview(source)
    base = json.loads((analysis/'Lara-0.landmarks.json').read_text(encoding='utf-8'))
    candidates = json.loads((analysis/'Lara-0-candidates.json').read_text(encoding='utf-8'))
    target = json.loads((refs/'2001-frontale-studio.landmarks.json').read_text(encoding='utf-8'))
    if not base['faces'] or not target['faces']:
        raise ValueError('Détection frontale manquante')
    def coords(data):
        return np.array([[p['x']*data['width'],-p['y']*data['height'],-p['z']*data['width']] for p in data['faces'][0]])
    x,y = coords(base),coords(target)
    # Similarity registration: remove translation, rotation and global scale.
    xc,yc=x-x.mean(0),y-y.mean(0)
    u,d,vt=np.linalg.svd(yc.T@xc)
    sign=np.ones(3)
    sign[-1]=np.linalg.det(u@vt)
    rot=u@np.diag(sign)@vt
    aligned=yc@rot*(d@sign/np.sum(yc*yc))+x.mean(0)
    anchors=np.array([p['candidate_xyz'] for p in candidates])
    points=np.concatenate([p for p,_,_ in parts])
    scale=min(base['width'],base['height'])/np.linalg.norm(np.ptp(points,axis=0))
    # Only observed image-plane displacement; depth is not metric.
    delta=(aligned-x)/scale
    delta[:,0]*=-1
    delta[:,2]=0
    unique,inv=np.unique(anchors,axis=0,return_inverse=True)
    sums=np.zeros_like(unique)
    np.add.at(sums,inv,delta)
    delta=sums/np.bincount(inv)[:,None]
    # Thin plate spline in 3D: radial kernel r and affine polynomial.
    distance=np.linalg.norm(unique[:,None]-unique[None,:],axis=2)
    poly=np.column_stack([np.ones(len(unique)),unique])
    system=np.block([[distance,poly],[poly.T,np.zeros((4,4))]])
    weights=np.linalg.lstsq(system,np.vstack([delta,np.zeros((4,3))]),rcond=None)[0]
    center=(points.min(0)+points.max(0))/2
    a=np.deg2rad(angle)
    rotation=np.array([[np.cos(a),0,np.sin(a)],[0,1,0],[-np.sin(a),0,np.cos(a)]])
    scale=min(width,height)/np.linalg.norm(np.ptp(points,axis=0))
    triangles=[]
    for p,idx,color in parts:
        # Preserve source assets; only deform preview coordinates.
        field=np.empty_like(p)
        for i in range(0,len(p),len(unique)):
            q=p[i:i+len(unique)]
            field[i:i+len(q)]=np.linalg.norm(q[:,None]-unique[None,:],axis=2)@weights[:-4]+np.column_stack([np.ones(len(q)),q])@weights[-4:]
        p=(p+amount*field-center)@rotation.T
        q=p[idx]
        n=np.cross(q[:,1]-q[:,0],q[:,2]-q[:,0])
        lengths=np.linalg.norm(n,axis=1)
        screen=p[:,:2]*[-scale,-scale]+[width/2,height/2]
        for k in np.flatnonzero(lengths):
            shade=abs(n[k,2])/lengths[k]
            triangles.append((q[k,:,2].mean(),screen[idx[k]],tuple(round(c*shade) for c in color)))
    image=Image.new('RGB',(width,height),'#203f40')
    draw=ImageDraw.Draw(image)
    for _,coords,rgb in sorted(triangles,key=lambda t:-t[0]):
        draw.polygon([tuple(x) for x in coords],fill=rgb)
    image.save(output)
    print(f'Aperçu expérimental : {len(unique)} ancres, interpolation {amount:.0%}, déplacement frontal uniquement',flush=True)

def open_window(parent, social):
    win = tk.Toplevel(parent)
    win.title('OASIS / VISAGE')
    win.geometry('1200x900')
    root = Path(os.environ.get('LOCALAPPDATA', str(Path.home()))) / 'OASIS' / 'faces'
    root.mkdir(parents=True, exist_ok=True)
    refs = root / 'references-2001'
    refs.mkdir(exist_ok=True)
    win.minsize(900, 800)
    panels = tk.Frame(win)
    panels.pack(fill='both', expand=True, side='top')
    left = tk.LabelFrame(panels, text='Angelina Jolie / références')
    right = tk.LabelFrame(panels, text='Lara / source réelle')
    for panel in (left, right):
        panel.pack(side='left', fill='both', expand=True, padx=8, pady=8)
    listing = tk.Listbox(left,height=5,exportselection=False)
    listing.pack(fill='x')
    photo_view = tk.Label(left)

    files = []
    def refresh():
        listing.delete(0,'end')
        files[:] = [refs/n for n in ('ffface.jfif','ppprofil.jfif') if (refs/n).is_file()]
        for p in files:
            listing.insert('end',p.name)
        if files:
            index = next((i for i,p in enumerate(files) if p.name == '2001-frontale-studio.jpg'),0)
            listing.selection_set(index)
            listing.see(index)
            show_reference()
    def show_reference(*_):
        selected = listing.curselection()
        if not selected:
            return
        path = files[selected[0]]
        def worker():
            try:
                import tempfile, base64
                with tempfile.TemporaryDirectory(dir=root) as folder:
                    output = Path(folder)/'reference.png'
                    run([str(root/'runtime'/'Scripts'/'python.exe'),str(Path(__file__).resolve()),'--photo',str(path),str(output)])
                    events.put(('reference',base64.b64encode(output.read_bytes()).decode('ascii')))
            except Exception as exc:
                events.put('ERREUR référence : '+str(exc))
        threading.Thread(target=worker,daemon=True).start()
    listing.bind('<<ListboxSelect>>',show_reference)
    def add():
        import shutil
        for name in filedialog.askopenfilenames(parent=win, filetypes=[('Images','*.jpg *.jpeg *.png *.webp *.jfif')]):
            p = Path(name)
            target = refs / p.name
            if not target.exists(): shutil.copy2(p, target)
        refresh()
    tk.Button(left, text='Ajouter les photographies', command=add).pack(fill='x')
    photo_view.pack(fill='both',expand=True)
    source = social.path / 'art/social' if social else None
    if source is None:
        candidate = Path(__file__).resolve().parent.parent / 'OASIS-SOCIAL' / 'art/social'
        if (candidate/'Lara20.bin').is_file():
            source = candidate
    tk.Label(right, text=str(source or 'Atelier social non installé'), wraplength=430).pack()
    for suffix in ('bin','face','rig'):
        p = source / ('Lara20.' + suffix) if source else None
        tk.Label(right, text=(p.name + ' : ' + str(p.stat().st_size) + ' octets') if p and p.is_file() else 'Lara20.' + suffix + ' absent').pack(anchor='w')
    log = tk.Text(win, height=6, wrap='word')
    log.pack(side='bottom', fill='x', padx=8, pady=8, before=panels)
    def copy_log():
        win.clipboard_clear()
        win.clipboard_append(log.get('1.0','end-1c'))
    tk.Button(win,text='Copier le journal complet',command=copy_log).pack(side='bottom',fill='x',before=log)
    events = queue.Queue()
    def run(args):
        events.put('> ' + subprocess.list2cmdline(args))
        with subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)) as proc:
            for line in proc.stdout: events.put(line.rstrip())
            if proc.wait(): raise RuntimeError('Commande échouée')
    def bootstrap():
        try:
            env = root / 'runtime'
            python = env / 'Scripts' / 'python.exe'
            if not python.exists(): run([sys.executable, '-m', 'venv', str(env)])
            run([str(python), '-m', 'pip', 'install', 'numpy', 'pillow', 'opencv-python', 'mediapipe'])
            events.put('Dépendances de base installées. Reconstruction et aperçu 3D non encore intégrés.')
        except Exception as exc: events.put('ERREUR : ' + str(exc))
    view = tk.Label(right)

    angle = tk.DoubleVar(value=0)
    busy = False
    mode = tk.StringVar(value='Lara')
    morph = tk.DoubleVar(value=0)
    import tempfile
    def request():
        nonlocal busy
        if busy:
            return
        busy = True
        yaw = angle.get()
        selected_mode = mode.get()
        amount = morph.get() / 100
        win.update_idletasks()
        width = max(1, view.winfo_width())
        height = max(1, view.winfo_height())
        def worker():
            try:
                python = root / 'runtime' / 'Scripts' / 'python.exe'
                if not python.is_file():
                    bootstrap()
                if source is None and selected_mode=='Lara':
                    raise RuntimeError('Atelier social non installé')
                with tempfile.TemporaryDirectory(dir=root) as folder:
                    output = Path(folder) / 'preview.png'
                    if selected_mode in ('FLAME','FLAME512'):
                        mesh=Path(folder)/'canonical.obj'
                        from pathlib import PureWindowsPath
                        wp=PureWindowsPath(mesh)
                        linux='/mnt/'+wp.drive[0].lower()+'/'+ '/'.join(wp.parts[1:])
                        code='from pathlib import Path; import sys,trimesh,numpy as np; p=Path.home()/".local/share/oasis-pixel3dmm/tracking/input_nV1_noPho_noMICA_uv2000.0_n2000.0/mesh/canonical.ply"; m=trimesh.load(p,process=False); assert len(m.vertices) and len(m.faces) and np.isfinite(m.vertices).all(); m.export(sys.argv[1]); print("FLAME canonical:",len(m.vertices),len(m.faces))'
                        if selected_mode=='FLAME512':
                            code=code.replace('/tracking/','/tracking-512/')
                        import shlex
                        cmd='exec "$HOME/.local/share/oasis-pixel3dmm/runtime/bin/python" -c '+shlex.quote(code)+' '+shlex.quote(linux)
                        run(['wsl.exe','-d','Ubuntu','--','bash','-lc',cmd])
                        run([str(python),'-u',str(Path(__file__).resolve()),'--flame-mesh',str(mesh),str(output),str(yaw),str(width),str(height)])
                    elif selected_mode=='MICA':
                        mesh=root/'mica/MICA/demo/oasis-output/2001-frontale-studio/mesh.obj'
                        run([str(python),'-u',str(Path(__file__).resolve()),'--mica-mesh',str(mesh),str(output),str(yaw),str(width),str(height)])
                    elif amount:
                        run([str(python),'-u',str(Path(__file__).resolve()),'--sculpt',str(source),str(refs),str(root/'analysis'),str(output),str(yaw),str(width),str(height),str(amount)])
                    else:
                        run([str(python), '-u', str(Path(__file__).resolve()), '--mesh', str(source), str(output), str(yaw), str(width), str(height)])
                    import base64
                    events.put(('image', base64.b64encode(output.read_bytes()).decode('ascii')))
            except Exception as exc:
                events.put('ERREUR aperçu : ' + str(exc))
            finally:
                events.put(('done', yaw))
        threading.Thread(target=worker,daemon=True).start()
    tk.Radiobutton(right,text='FLAME multivue — mesh canonique',variable=mode,value='FLAME',command=request).pack(anchor='w')
    tk.Radiobutton(right,text='FLAME multivue — 512 × 512',variable=mode,value='FLAME512',command=request).pack(anchor='w')
    tk.Radiobutton(right,text='Mesh Lara original / expérimental',variable=mode,value='Lara',command=request).pack(anchor='w')
    tk.Scale(right,from_=-180,to=180,orient='horizontal',variable=angle,label='Rotation (degrés)').pack(fill='x')
    tk.Scale(right,from_=0,to=100,orient='horizontal',variable=morph,label='Morphologie expérimentale (%)').pack(fill='x')
    tk.Button(right,text='Afficher / actualiser',command=request).pack(fill='x')
    def analyze():
        def worker():
            try:
                run([str(root/'runtime'/'Scripts'/'python.exe'),'-u',str(Path(__file__).resolve()),'--analyze',str(source),str(refs),str(root/'analysis')])
                events.put('Analyse terminée : '+str(root/'analysis'))
            except Exception as exc:
                events.put('ERREUR analyse : '+str(exc))
        threading.Thread(target=worker,daemon=True).start()
    tk.Button(right,text='Analyser toutes les vues',command=analyze).pack(fill='x')
    def prepare_mica():
        mica_button.configure(state='disabled')
        def worker():
            try:
                import shutil
                folder = root/'mica'
                checkout = folder/'MICA'
                folder.mkdir(exist_ok=True)
                if not checkout.exists():
                    run(['git','clone','https://github.com/Zielon/MICA.git',str(checkout)])
                if not (checkout/'environment.yml').is_file():
                    raise RuntimeError('Dépôt MICA incomplet')
                events.put('MICA source : '+str(checkout))
                conda = shutil.which('conda') or shutil.which('conda.exe')
                events.put('Conda : '+str(conda or 'absent du PATH'))
                events.put('Runtime MediaPipe conservé : '+str(root/'runtime'))
                import zipfile
                import webbrowser
                import winreg
                downloads = Path.home()/'Downloads'
                try:
                    with winreg.OpenKey(winreg.HKEY_CURRENT_USER,r'Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders') as key:
                        downloads = Path(os.path.expandvars(winreg.QueryValueEx(key,'{374DE290-123F-4565-9164-39C4925E467B}')[0]))
                except OSError:
                    pass
                target = checkout/'data/pretrained/FLAME2020/generic_model.pkl'
                if not target.is_file():
                    for archive in downloads.glob('*.zip'):
                        if 'flame' not in archive.name.lower():
                            continue
                        try:
                            with zipfile.ZipFile(archive) as z:
                                matches = [n for n in z.namelist() if Path(n).name=='generic_model.pkl']
                                if not matches:
                                    continue
                                if '2020' not in archive.name and not any('2020' in n for n in matches):
                                    events.put('Archive ignorée (version 2020 non confirmée) : '+str(archive))
                                    continue
                                target.parent.mkdir(parents=True,exist_ok=True)
                                with z.open(matches[0]) as src, target.open('wb') as dst:
                                    shutil.copyfileobj(src,dst)
                                events.put('FLAME2020 importé : '+str(archive))
                                break
                        except Exception as exc:
                            events.put('ERREUR archive : '+str(exc))
                    if not target.is_file():
                        events.put('Télécharger FLAME 2020 (154 MB) dans '+str(downloads)+' puis relancer Préparer MICA.')
                        webbrowser.open('https://flame.is.tue.mpg.de/')
                checkpoint = checkout/'data/pretrained/mica.tar'
                if not checkpoint.is_file() and (downloads/'mica.tar').is_file():
                    checkpoint.parent.mkdir(parents=True,exist_ok=True)
                    shutil.copy2(downloads/'mica.tar',checkpoint)
                    events.put('Checkpoint MICA importé.')
                if not checkpoint.is_file():
                    events.put('Checkpoint officiel MICA : https://drive.google.com/file/d/1bYsI_spptzyuFmfLYqYkcJA6GZWZViNt/view')
                for asset in ('data/pretrained/mica.tar','data/pretrained/FLAME2020/generic_model.pkl'):
                    path=checkout/asset
                    events.put(('Présent : ' if path.is_file() else 'Manquant : ')+str(path))
                events.put('FLAME2020 : https://flame.is.tue.mpg.de/ (compte requis par le fournisseur)')
                events.put('Instructions officielles : '+str(checkout/'README.md'))
                if not target.is_file() or not checkpoint.is_file():
                    raise RuntimeError('FLAME2020 ou mica.tar manquant')
                script = r'''set -eu
base="$HOME/.local/share/oasis-mica"
mkdir -p "$base"
cd "$base"
if [ ! -x "$base/conda/bin/conda" ]; then
    curl -fL https://repo.anaconda.com/miniconda/Miniconda3-latest-Linux-x86_64.sh -o miniconda.sh
    bash miniconda.sh -b -p "$base/conda"
fi
conda="$base/conda/bin/conda"
export CONDA_PLUGINS_AUTO_ACCEPT_TOS=yes
if [ ! -x "$base/runtime/bin/python" ]; then
    "$conda" create -y -p "$base/runtime" --override-channels -c conda-forge python=3.10 pip
fi
python="$base/runtime/bin/python"
if ! "$python" -c 'import torch; assert torch.cuda.is_available(); print(torch.cuda.get_device_name(0)); print(torch.ones(1,device="cuda"))'; then
    "$python" -m pip install torch torchvision --index-url https://download.pytorch.org/whl/cu128
fi
"$python" -c 'import torch; print(torch.__version__,torch.cuda.get_device_name(0)); print(torch.ones(1,device="cuda"))'
'''
                events.put('Installation du runtime MICA isolé dans Ubuntu WSL2')
                import shlex
                def linux_path(path):
                    # Forward slashes survive WSL's Windows argument translation.
                    from pathlib import PureWindowsPath
                    p = PureWindowsPath(path)
                    if not p.drive or not p.is_absolute():
                        raise ValueError('Chemin Windows absolu requis : '+str(path))
                    return '/mnt/'+p.drive[0].lower()+'/'+ '/'.join(p.parts[1:])
                script += '\ncheckout='+shlex.quote(linux_path(checkout))+'\nrefs='+shlex.quote(linux_path(refs))+'\n'
                script += r'''
test -d "$checkout" || { echo "Dossier MICA inaccessible : $checkout"; exit 1; }
test -d "$refs" || { echo "Références inaccessibles : $refs"; exit 1; }
cd "$checkout"
mkdir -p data/FLAME2020
cp -n data/pretrained/FLAME2020/generic_model.pkl data/FLAME2020/generic_model.pkl
if [ ! -f "$base/mica-deps-ready" ]; then
    "$python" -m pip install 'numpy<2' 'opencv-python-headless<4.12' scipy scikit-image trimesh loguru tqdm yacs easydict face-alignment onnxruntime insightface gdown matplotlib albumentations prettytable tensorboard chumpy --no-build-isolation
    touch "$base/mica-deps-ready"
fi
models="$HOME/.insightface/models"
mkdir -p "$models/antelopev2"
if ! find "$models/antelopev2" -name '*.onnx' | grep -q .; then
    if [ ! -s "$base/antelopev2.zip" ]; then
        "$base/runtime/bin/gdown" 16PWKI_RjjbE4_kqpElG-YFqe8FpXjads -O "$base/antelopev2.zip"
    fi
    "$python" -m zipfile -e "$base/antelopev2.zip" "$models/antelopev2"
fi
"$python" - <<'PY'
from pathlib import Path
import shutil
root=Path.home()/'.insightface/models/antelopev2'
for p in list(root.rglob('*.onnx')):
    if p.parent != root and not (root/p.name).exists():
        shutil.move(str(p),str(root/p.name))
print('ONNX:', [p.name for p in root.glob('*.onnx')],flush=True)
PY
# Restore exact upstream bytes, bypassing Windows Git autocrlf.
git show HEAD:data/FLAME2020/FLAME_masks/FLAME_masks.pkl > data/FLAME2020/FLAME_masks/FLAME_masks.pkl
"$python" - <<'PY'
import pickle
from pathlib import Path
import numpy as np
# Chumpy 0.70 uses aliases removed in NumPy 1.24.
for name, value in dict(bool=bool,int=int,float=float,complex=complex,object=object,str=str,unicode=str).items():
    if name not in np.__dict__:
        setattr(np,name,value)
p=Path('data/FLAME2020/FLAME_masks/FLAME_masks.pkl')
with p.open('rb') as f:
    masks=pickle.load(f,encoding='latin1')
print('FLAME masks validated:',list(masks),flush=True)
PY
mkdir -p "$base/input"
cp "$refs/2001-frontale-studio.jpg" "$base/input/"
# Official demo, CPU ONNX detector with CUDA PyTorch reconstruction.
"$python" -u - "$base/input" "$checkout/demo/oasis-output" "$base/arcface" <<'PY'
import sys
import runpy
import numpy as np
for name, value in dict(bool=bool,int=int,float=float,complex=complex,object=object,str=str,unicode=str).items():
    if name not in np.__dict__:
        setattr(np,name,value)
import chumpy
import torch
# MICA's original checkpoint loader predates the weights_only default.
# Limit legacy loading to the official local checkpoint in this process.
original_load = torch.load
from pathlib import Path
checkpoint = Path('data/pretrained/mica.tar').resolve()
def load_local(file, *args, **kwargs):
    if isinstance(file,(str,Path)) and Path(file).resolve()==checkpoint:
        kwargs.setdefault('weights_only',False)
    return original_load(file,*args,**kwargs)
torch.load=load_local
sys.argv=['demo.py','-i',sys.argv[1],'-o',sys.argv[2],'-a',sys.argv[3]]
runpy.run_path('demo.py',run_name='__main__')
PY
test -s "$checkout/demo/oasis-output/2001-frontale-studio/mesh.ply"
echo "MICA mesh exported"
'''
                # Pass shell source over stdin, not through Windows command-line quoting.
                args = ['wsl.exe','-d','Ubuntu','--','bash','-s']
                events.put('> '+subprocess.list2cmdline(args)+' (script via stdin)')
                with subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)) as proc:
                    proc.stdin.write(script.encode('utf-8'))
                    proc.stdin.close()
                    for line in proc.stdout:
                        events.put(line.decode('utf-8',errors='replace').rstrip())
                    if proc.wait():
                        raise RuntimeError(f'WSL exit {proc.returncode}')
                events.put('MICA : commande officielle terminée, mesh PLY présent.')
                events.put('MICA : résultat dans demo/oasis-output.')
            except Exception as exc:
                events.put('ERREUR MICA : '+str(exc))
            finally:
                events.put(('mica-ready',None))
        threading.Thread(target=worker,daemon=True).start()
    mica_button = tk.Button(right,text='Préparer MICA (runtime séparé)',command=prepare_mica)
    mica_button.pack(fill='x')
    def prepare_pixel():
        pixel_button.configure(state='disabled')
        def worker():
            try:
                python=root/'runtime/Scripts/python.exe'
                inputs=root/'pixel3dmm/input'
                inputs.mkdir(parents=True,exist_ok=True)
                for name in ('ffface','ppprofil'):
                    photo=refs/(name+'.jfif')
                    if not photo.is_file(): raise FileNotFoundError(photo)
                    run([str(python),'-c','from PIL import Image,ImageOps; import sys; ImageOps.exif_transpose(Image.open(sys.argv[1])).convert("RGB").save(sys.argv[2])',str(photo),str(inputs/(name+'.png'))])
                import shutil
                archives=root/'pixel3dmm'
                for name in ('FLAME2020.zip','FLAME2023.zip'):
                    src=Path.home()/'Downloads'/name
                    dst=archives/name
                    if src.is_file() and not dst.is_file(): shutil.copy2(src,dst)
                    if not dst.is_file(): raise FileNotFoundError(src)
                import shlex
                from pathlib import PureWindowsPath
                wp=PureWindowsPath(archives)
                linux='/mnt/'+wp.drive[0].lower()+'/'+ '/'.join(wp.parts[1:])
                script = "archives="+shlex.quote(linux)+"\n"+"""set -eu
base="$HOME/.local/share/oasis-pixel3dmm"
mkdir -p "$base"
if [ ! -d "$base/source/.git" ]; then
    git clone https://github.com/SimonGiebenhain/pixel3dmm.git "$base/source"
fi
cd "$base/source"
git rev-parse HEAD
test -f scripts/track.py
test -f scripts/run_preprocessing.py
test -f scripts/network_inference.py
echo 'Pixel3DMM source ready'
conda="$HOME/.local/share/oasis-mica/conda/bin/conda"
if [ ! -x "$base/runtime/bin/python" ]; then
    "$conda" create -y -p "$base/runtime" --override-channels -c conda-forge python=3.10 pip
fi
python="$base/runtime/bin/python"
if ! "$python" -c 'import torch; assert torch.cuda.is_available(); print(torch.ones(1,device="cuda"))'; then
    "$python" -m pip install torch torchvision torchaudio --index-url https://download.pytorch.org/whl/cu128
fi
"$python" -c 'import torch; print(torch.__version__,torch.cuda.get_device_name(0)); print(torch.ones(1,device="cuda"))'
if [ ! -x "$base/runtime/bin/nvcc" ]; then
    "$conda" install -y -p "$base/runtime" --override-channels -c nvidia/label/cuda-12.8.1 -c conda-forge cuda-toolkit
fi
export CUDA_HOME="$base/runtime"
export PATH="$CUDA_HOME/bin:$PATH"
export TORCH_CUDA_ARCH_LIST="12.0"
nvcc --version
for version in FLAME2020 FLAME2023; do
    dest="$base/source/src/pixel3dmm/preprocessing/MICA/data/$version"
    mkdir -p "$dest"
    "$python" -m zipfile -e "$archives/$version.zip" "$dest"
done
mask="$base/source/src/pixel3dmm/preprocessing/MICA/data/FLAME2020/FLAME_masks/FLAME_masks.pkl"
mkdir -p "$(dirname "$mask")"
if [ ! -s "$mask" ]; then
    git -C "$archives/../mica/MICA" show HEAD:data/FLAME2020/FLAME_masks/FLAME_masks.pkl > "$mask.tmp"
    mv "$mask.tmp" "$mask"
fi
"$python" -c 'import numpy as np,sys; print("FLAME masks validated:",list(np.load(sys.argv[1],allow_pickle=True,encoding="latin1")))' "$mask"
"$python" - "$base/source/src/pixel3dmm/preprocessing/MICA/data/FLAME2023" "$archives/FLAME2023.zip" <<'FLAME_ASSET_PY'
from pathlib import Path
import sys, shutil, zipfile
root = Path(sys.argv[1])
target = root / "flame2023_no_jaw.pkl"
if not target.is_file():
    matches = list(root.rglob(target.name))
    if len(matches) == 1:
        shutil.copy2(matches[0], target)
    else:
        with zipfile.ZipFile(sys.argv[2]) as archive:
            print("FLAME2023 archive contents:", archive.namelist(), flush=True)
        raise RuntimeError("Expected official flame2023_no_jaw.pkl missing or ambiguous")
print("FLAME2023 model located:", target, flush=True)
FLAME_ASSET_PY
"$python" - "$base/source/src/pixel3dmm/preprocessing/MICA/data/FLAME2020" "$archives/../mica/MICA/data/FLAME2020" <<'FLAME2020_ASSETS_PY'
from pathlib import Path
import sys, shutil
import numpy as np
root, previous = map(Path, sys.argv[1:])
for name in ("landmark_embedding.npy", "head_template.obj", "generic_model.pkl"):
    target = root / name
    if not target.is_file():
        matches = list(root.rglob(name))
        if len(matches) == 1:
            shutil.copy2(matches[0], target)
        elif not matches and (previous / name).is_file():
            shutil.copy2(previous / name, target)
        else:
            raise RuntimeError("Missing or ambiguous FLAME asset: " + name)
    if name.endswith(".npy"):
        np.load(target, allow_pickle=True, encoding="latin1")
    print("FLAME asset verified:", target, flush=True)
FLAME2020_ASSETS_PY
echo 'FLAME archives extracted'
cd "$base/source"
if ! "$base/runtime/bin/x86_64-conda-linux-gnu-g++" -dumpversion | grep -q '^13'; then
    "$conda" install -y -p "$base/runtime" --override-channels -c nvidia/label/cuda-12.8.1 -c conda-forge 'gcc_linux-64=13' 'gxx_linux-64=13'
fi
export FORCE_CUDA=1
export CC="$base/runtime/bin/x86_64-conda-linux-gnu-gcc"
export CXX="$base/runtime/bin/x86_64-conda-linux-gnu-g++"
export CUDAHOSTCXX="$CXX"
cuda_header=$(find "$CUDA_HOME/targets" -name cuda_runtime_api.h -print -quit)
test -n "$cuda_header"
cuda_inc=$(dirname "$cuda_header")
cuda_lib=$(dirname "$cuda_inc")/lib
export CPATH="$cuda_inc:$CUDA_HOME/include${CPATH:+:$CPATH}"
export LIBRARY_PATH="$cuda_lib${LIBRARY_PATH:+:$LIBRARY_PATH}"
torch_lib=$("$python" -c 'import torch; from pathlib import Path; print(Path(torch.__file__).parent / "lib")')
export LD_LIBRARY_PATH="$torch_lib:$cuda_lib:$CUDA_HOME/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
printf '#include <cuda_runtime_api.h>\\n#include <cublas_v2.h>\\n#include <cusparse.h>\\n' | "$CXX" -x c++ -E - >/dev/null
echo "CUDA headers verified: $cuda_inc"

"$CXX" --version
"$python" -m pip install ninja wheel packaging 'numpy==1.23.5' 'opencv-python<4.12' 'opencv-python-headless<4.12'
if ! "$python" -c 'import torch; from pytorch3d import _C'; then
    "$python" -m pip install --no-build-isolation 'git+https://github.com/facebookresearch/pytorch3d.git@stable'
fi
if ! "$python" -c 'import nvdiffrast.torch'; then
    "$python" -m pip install --no-build-isolation 'git+https://github.com/NVlabs/nvdiffrast.git'
fi
"$python" -c 'import torch; from pytorch3d import _C; import nvdiffrast.torch as dr; print("Extensions imported"); dr.RasterizeCudaContext(); print("CUDA rasterizer ready")'
export PIP_CONSTRAINT="$base/constraints.txt"
printf 'numpy==1.23.5\\nopencv-python<4.12\\nopencv-python-headless<4.12\\n' > "$PIP_CONSTRAINT"
sed 's/^numpy==1.23$/numpy==1.23.5/; /^chumpy$/d' requirements.txt > "$base/requirements.txt"
"$python" -m pip install -r "$base/requirements.txt" gdown
"$python" -m pip install --no-build-isolation chumpy
"$python" -m pip install --no-deps -e .
pre="$base/source/src/pixel3dmm/preprocessing"
cd "$pre"
if [ ! -d facer/.git ]; then git clone https://github.com/FacePerceiver/facer.git; fi
cp replacement_code/farl.py facer/facer/face_parsing/farl.py
cp replacement_code/facer_transform.py facer/facer/transform.py
"$python" -m pip install -e facer
if [ ! -d PIPNet/.git ]; then git clone https://github.com/jhb86253817/PIPNet.git; fi
cd PIPNet/FaceBoxesV2/utils
"$python" -m pip install "Cython<3"
PATH="$base/runtime/bin:$PATH" sh make.sh
cd ../..
weights="snapshots/WFLW/pip_32_16_60_r18_l2_l1_10_1_nb10"
mkdir -p "$weights"
if [ ! -s "$weights/epoch59.pth" ]; then "$python" -m gdown 1nVkaSbxy3NeqblwMTGvLg4nF49cI_99C -O "$weights/epoch59.pth"; fi
cd "$base/source"
mkdir -p pretrained_weights
if [ ! -s pretrained_weights/uv.ckpt ]; then "$python" -m gdown 1SDV_8_qWTe__rX_8e4Fi-BE3aES0YzJY -O pretrained_weights/uv.ckpt; fi
if [ ! -s pretrained_weights/normals.ckpt ]; then "$python" -m gdown 1KYYlpN-KGrYMVcAOT22NkVQC0UAfycMD -O pretrained_weights/normals.ckpt; fi
echo 'Pixel3DMM preprocessing dependencies and weights ready'
export PIXEL3DMM_CODE_BASE="$base/source"
export PIXEL3DMM_PREPROCESSED_DATA="$base/preprocessed"
export PIXEL3DMM_TRACKING_OUTPUT="$base/tracking"
export WANDB_MODE=disabled
export MPLBACKEND=Agg
mkdir -p "$base/preprocessed" "$base/tracking"
cd "$base/source"
"$python" -m pip install "scipy==1.13.1"
"$python" -c "from scipy.integrate import simps; print('PIPNet scipy API ready')"
"$python" scripts/run_cropping.py --video-or-images-path "$archives/input"
"$python" scripts/run_facer_segmentation.py --video-name input
for folder in cropped seg_og; do
    test "$(find "$base/preprocessed/input/$folder" -maxdepth 1 -type f | wc -l)" -eq 2
done
for prediction in normals uv_map; do
    "$python" - "$prediction" <<'PIXEL_INFERENCE_PY'
import sys, runpy
from pathlib import Path
from pixel3dmm.lightning.p3dmm_system import system
original = system.load_from_checkpoint
allowed = {Path("pretrained_weights/uv.ckpt").resolve(), Path("pretrained_weights/normals.ckpt").resolve()}
def load(checkpoint_path, *args, **kwargs):
    if Path(checkpoint_path).resolve() in allowed:
        kwargs["weights_only"] = False
    return original(checkpoint_path, *args, **kwargs)
system.load_from_checkpoint = staticmethod(load)
sys.argv = ["scripts/network_inference.py", "model.prediction_type=" + sys.argv[1], "video_name=input"]
runpy.run_path(sys.argv[0], run_name="__main__")
PIXEL_INFERENCE_PY
    test "$(find "$base/preprocessed/input/p3dmm/$prediction" -maxdepth 1 -name '*.png' | wc -l)" -eq 2
done
echo 'Both photographs have segmentation, UV and normal predictions'
"$python" - <<'PIXEL_NO_MICA_PY'
from pathlib import Path
p = Path("src/pixel3dmm/tracking/tracker.py")
s = p.read_text()
marker = "        if self.config.ignore_mica:\\n            mica_shape = np.zeros(self.config.num_shape_params, dtype=np.float32)"
if marker not in s:
    start = s.index("        mica_folder = f'{DATA_FOLDER}/mica'")
    end = s.index("        seg = ", start)
    block = s[start:end].rstrip()
    s = s[:start] + marker + "\\n        else:\\n" + "\\n".join("    " + line for line in block.splitlines()) + "\\n\\n" + s[end:]
    compile(s, str(p), "exec")
    p.write_text(s)
print("Official ignore_mica neutral initialization enabled without MICA files")
PIXEL_NO_MICA_PY
if ! command -v ffmpeg >/dev/null 2>&1; then
    "$python" -m pip install imageio-ffmpeg
    ffmpeg_bin=$("$python" -c 'import imageio_ffmpeg; print(imageio_ffmpeg.get_ffmpeg_exe())')
    ln -sf "$ffmpeg_bin" "$base/runtime/bin/ffmpeg"
fi
ffmpeg -version | head -n 1
find "$base/tracking" -type f | tail -40
"$python" scripts/track.py video_name=input batch_size=2 iters=100 global_iters=1500 include_neck=False w_exp=0.1 use_mouth_lmk=False w_shape=0.01 w_shape_general=0.001 normal_super=2000.0 sil_super=1000.0 use_flame2023=True ignore_mica=True is_discontinuous=True
find "$base/tracking" -type f | tail -40
echo 'Pixel3DMM multiview tracking returned successfully'





"""
                with subprocess.Popen(['wsl.exe','-d','Ubuntu','--','bash','-s'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)) as proc:
                    proc.stdin.write(script.encode('utf-8'))
                    proc.stdin.close()
                    for line in proc.stdout: events.put(line.decode('utf-8',errors='replace').rstrip())
                    if proc.wait(): raise RuntimeError('WSL exit '+str(proc.returncode))
                events.put('Pixel3DMM : optimisation multivue exécutée ; vérifier les meshes exportés dans le journal.')
            except Exception as exc:
                events.put('ERREUR Pixel3DMM : '+str(exc))
            finally:
                events.put(('pixel-ready',None))
        threading.Thread(target=worker,daemon=True).start()
    pixel_button=tk.Button(right,text='Préparer FLAME multivue (Pixel3DMM)',command=prepare_pixel)
    pixel_button.pack(fill='x')
    def track_512():
        track512_button.configure(state='disabled')
        def worker():
            try:
                script = """set -eu
base="$HOME/.local/share/oasis-pixel3dmm"
export PIXEL3DMM_CODE_BASE="$base/source"
export PIXEL3DMM_PREPROCESSED_DATA="$base/preprocessed"
export PIXEL3DMM_TRACKING_OUTPUT="$base/tracking-512"
export WANDB_MODE=disabled
export MPLBACKEND=Agg
export PATH="$base/runtime/bin:$PATH"
mkdir -p "$PIXEL3DMM_TRACKING_OUTPUT"
cd "$base/source"
"$base/runtime/bin/python" scripts/track.py video_name=input batch_size=2 iters=100 global_iters=1500 include_neck=False w_exp=0.1 use_mouth_lmk=False w_shape=0.01 w_shape_general=0.001 normal_super=2000.0 sil_super=1000.0 use_flame2023=True ignore_mica=True is_discontinuous=True size=512 'image_size=[512,512]' output_folder="$PIXEL3DMM_TRACKING_OUTPUT"
test -s "$PIXEL3DMM_TRACKING_OUTPUT/input_nV1_noPho_noMICA_uv2000.0_n2000.0/mesh/canonical.ply"
"""
                import shlex
                with subprocess.Popen(['wsl.exe','-d','Ubuntu','--','bash','-s'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)) as proc:
                    proc.stdin.write(script.encode('utf-8'))
                    proc.stdin.close()
                    for line in proc.stdout:
                        events.put(line.decode('utf-8',errors='replace').rstrip())
                    if proc.wait(): raise RuntimeError('WSL exit '+str(proc.returncode))
                events.put(('track512-done',True))
            except Exception as exc:
                events.put('ERREUR FLAME 512 : '+str(exc))
                events.put(('track512-done',False))
        threading.Thread(target=worker,daemon=True).start()
    track512_button=tk.Button(right,text='Reconstruire FLAME 512 (cache)',command=track_512)
    track512_button.pack(fill='x')
    def inspect_pixel():
        import base64
        dialog = tk.Toplevel(win)
        dialog.title('Pixel3DMM — prédictions existantes')
        dialog.geometry(win.geometry())
        from tkinter import ttk
        tabs = ttk.Notebook(dialog)
        tabs.pack(fill='both', expand=True)
        status = tk.Label(dialog, text='Lecture des fichiers existants…')
        status.pack(fill='x')
        def worker():
            try:
                code = """from pathlib import Path
import base64, json, io
from PIL import Image
root = Path.home()/'.local/share/oasis-pixel3dmm/preprocessed/input'
result = []
for name in ('cropped','seg_og','p3dmm/normals','p3dmm/uv_map'):
    for p in sorted((root/name).glob('*')):
        if not p.is_file(): continue
        try:
            with Image.open(p) as im:
                buf = io.BytesIO()
                im.convert('RGB').save(buf,format='PNG')
                result.append([name,p.name,im.size,base64.b64encode(buf.getvalue()).decode('ascii')])
        except OSError: continue
print(json.dumps(result))
"""
                import json
                result = subprocess.check_output(['wsl.exe','-d','Ubuntu','--','bash','-lc','exec "$HOME/.local/share/oasis-pixel3dmm/runtime/bin/python" -c '+__import__('shlex').quote(code)], creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
                events.put(('inspection', (dialog,tabs,status,json.loads(result))))
            except Exception as exc:
                events.put(('inspection-error',(dialog,status,str(exc))))
        threading.Thread(target=worker,daemon=True).start()
    tk.Button(right,text='Inspecter Pixel3DMM (cache)',command=inspect_pixel).pack(fill='x')
    view.pack(fill='both',expand=True)
    def tick():
        nonlocal busy
        while not events.empty():
            event = events.get()
            if isinstance(event,tuple):
                if event[0]=='track512-done':
                    track512_button.configure(state='normal')
                    if event[1]:
                        mode.set('FLAME512')
                        request()
                elif event[0]=='inspection':
                    dialog,tabs,status,items = event[1]
                    if dialog.winfo_exists():
                        for kind in ('cropped','seg_og','p3dmm/normals','p3dmm/uv_map'):
                            tab = tk.Frame(tabs)
                            tabs.add(tab,text=kind)
                            for _,name,size,data in (item for item in items if item[0]==kind):
                                panel = tk.Frame(tab)
                                panel.pack(side='left',fill='both',expand=True)
                                tk.Label(panel,text=f'{name} — {size[0]} × {size[1]}').pack()
                                image = tk.PhotoImage(data=data,format='png')
                                canvas = tk.Canvas(panel)
                                canvas.pack(fill='both',expand=True)
                                canvas.image = image
                                def fit(e,c=canvas,im=image):
                                    import math
                                    factor=max(1,math.ceil(max(im.width()/max(1,e.width),im.height()/max(1,e.height))))
                                    c.scaled=im.subsample(factor,factor)
                                    c.delete('all')
                                    c.create_image(e.width//2,e.height//2,image=c.scaled)
                                canvas.bind('<Configure>',fit)
                        status.configure(text=f'{len(items)} images lues — aucun recalcul')
                elif event[0]=='inspection-error':
                    dialog,status,message=event[1]
                    if dialog.winfo_exists(): status.configure(text=message)
                    log.insert('end','ERREUR inspection : '+message+'\n')
                elif event[0]=='pixel-ready':
                    pixel_button.configure(state='normal')
                elif event[0]=='mica-ready':
                    mica_button.configure(state='normal')
                elif event[0]=='references':
                    refresh()
                elif event[0]=='reference':
                    photo_view.image = tk.PhotoImage(data=event[1],format='png')
                    photo_view.configure(image=photo_view.image)
                elif event[0]=='image':
                    try:
                        view.image = tk.PhotoImage(data=event[1],format='png')
                        view.configure(image=view.image)
                    except Exception as exc:
                        log.insert('end','ERREUR image : '+str(exc)+'\n')
                elif event[0]=='done':
                    busy=False
            else:
                log.insert('end',event+'\n')
            log.see('end')
        win.after(100,tick)
    def preload():
        import urllib.request, urllib.parse, json
        entries = [
            ('2001-frontale-studio.jpg','https://www.tombraiderchronicles.com/images/lara-croft-tomb-raider-motion-picture-angelina-jolie-lara-croft-photo-shoot/lara-croft-tomb-raider-motion-picture-angelina-jolie-lara-croft-photo-shoot-10.jpg','https://www.tombraiderchronicles.com/trmovie/aj_tr1_01.html'),
            ('2001-face.jpg','https://celebmafia.com/wp-content/uploads/2021/02/angelina-jolie-lara-croft-tomb-raider-promoshoot-2001-9.jpg','https://celebmafia.com/angelina-jolie-lara-croft-tomb-raider-promoshoot-2001-2704420/'),
            ('2001-profil.jpg','https://images3.alphacoders.com/566/thumb-1920-566773.jpg','https://wall.alphacoders.com/big.php?i=566773'),
            ('2001-trois-quarts.jpg','https://www.slashfilm.com/img/gallery/why-angelina-jolie-nearly-passed-on-tomb-raider/l-intro-1649797391.jpg','https://www.slashfilm.com/830363/why-angelina-jolie-nearly-passed-on-tomb-raider/'),
            ('2001-autre-angle.jpg','https://fr.web.img4.acsta.net/pictures/14/02/12/10/54/333382.jpg','https://www.allocine.fr/film/fichefilm-27429/photos/detail/?cmediafile=21079689')]
        for name,url,page in entries:
            try:
                target = refs/name
                if not target.exists():
                    request = urllib.request.Request(url,headers={'User-Agent':'Mozilla/5.0','Referer':page})
                    with urllib.request.urlopen(request,timeout=30) as response:
                        data = response.read()
                    target.with_suffix('.source.json').write_text(json.dumps({'page':page,'url':url,'rights':'Not verified; local reference only'},indent=2),encoding='utf-8')
                    target.write_bytes(data)
                events.put('Référence : '+page)
            except Exception as exc:
                events.put('ERREUR téléchargement '+name+' : '+str(exc))
        events.put(('references',None))
    # Populate once after preload; cached landmarks avoid repeated inference.

    refresh()
    win.after(100,request)
    tick()

if __name__ == '__main__':
    if len(sys.argv)==7 and sys.argv[1]=='--flame-mesh':
        render_mica(Path(sys.argv[2]),Path(sys.argv[3]),float(sys.argv[4]),int(sys.argv[5]),int(sys.argv[6]),flame=True)
        raise SystemExit(0)
    if len(sys.argv)==7 and sys.argv[1]=='--mica-mesh':
        render_mica(Path(sys.argv[2]),Path(sys.argv[3]),float(sys.argv[4]),int(sys.argv[5]),int(sys.argv[6]))
        raise SystemExit(0)
    if len(sys.argv)==10 and sys.argv[1]=='--sculpt':
        sculpt_preview(Path(sys.argv[2]),Path(sys.argv[3]),Path(sys.argv[4]),Path(sys.argv[5]),float(sys.argv[6]),int(sys.argv[7]),int(sys.argv[8]),float(sys.argv[9]))
        raise SystemExit(0)
    if len(sys.argv)==5 and sys.argv[1]=='--analyze':
        analyze_all(Path(sys.argv[2]),Path(sys.argv[3]),Path(sys.argv[4]))
        raise SystemExit(0)
    if len(sys.argv)==4 and sys.argv[1]=='--photo':
        detect_photo(sys.argv[2],sys.argv[3])
        raise SystemExit(0)
    if len(sys.argv) != 7 or sys.argv[1] != '--mesh':
        raise SystemExit('Usage: face_tool.py --mesh source output angle width height')
    render_mesh(Path(sys.argv[2]),Path(sys.argv[3]),float(sys.argv[4]),int(sys.argv[5]),int(sys.argv[6]))
