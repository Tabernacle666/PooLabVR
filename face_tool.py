"""OASIS VISAGE · independent reconstruction and read-only MakeHuman reference."""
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


"""OASIS face laboratory: independent views, reproducible Pixel3DMM experiments."""
from pathlib import Path, PureWindowsPath
import base64
import hashlib
import json
import math
import os
import queue
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request

UPSTREAM = 'https://github.com/SimonGiebenhain/pixel3dmm/blob/fcd1fa973c7715b02a8948dfc679dff53cf85924/configs/tracking.yaml'
GALLERY = 'https://www.tombraiderchronicles.com/trmovie/aj_tr1_01.html'
STEM = 'https://www.tombraiderchronicles.com/images/lara-croft-tomb-raider-motion-picture-angelina-jolie-lara-croft-photo-shoot/lara-croft-tomb-raider-motion-picture-angelina-jolie-lara-croft-photo-shoot-'
CELEB = 'https://celebmafia.com/angelina-jolie-lara-croft-tomb-raider-promoshoot-2001-2704420/'
CELEB_STEM = 'https://celebmafia.com/wp-content/uploads/2021/02/angelina-jolie-lara-croft-tomb-raider-promoshoot-2001-'
# Same published 2001 promotional gallery; two studio setups, not a calibrated scan.
# Alternate URLs are the same pose, checked against the published gallery.
PACK = [
    ('02-oblique.jpg', 'Léger oblique — tenue grise', STEM+'9.jpg', GALLERY, None),
    ('03-profil.jpg', 'Profil — tenue noire', CELEB_STEM+'4.jpg', CELEB, STEM+'6.jpg'),
    ('04-oblique-noir.jpg', 'Oblique — tenue noire', CELEB_STEM+'9.jpg', CELEB, STEM+'5.jpg'),
    ('06-epaule.jpg', 'Trois-quarts par-dessus épaule', 'https://p2.trrsf.com/image/fget/cf/1200/1600/middle/images.terra.com/2023/04/20/1508299228-c3173d737766bd255fbacac73d2ae876.jpg', 'https://www.terra.com.br/diversao/entre-telas/filmes/angelina-jolie-nao-ficou-satisfeita-com-o-primeiro-tomb-raider-entenda%2C1b0d9f446320fe16ada8f4962d4a3d1beeugtzbw.html', STEM+'2.jpg'),
    ('07-face-distance.jpg', 'Face à distance — tenue noire', CELEB_STEM+'3.jpg', CELEB, STEM+'7.jpg'),
]
# User review: retire the plunging close-up that FaceBoxes rejected and the
# downward-tilted front portrait. Keep the old originals and run manifests
# intact for historical comparisons, but never silently put them back in PACK.
RETIRED_REFERENCES = frozenset(('01-face.jpg','05-plongee.jpg'))
# Existing OASIS settings and the upstream YAML; no newly invented numerical fitting values.
DEFAULTS = dict(size=512, iters=100, global_iters=1500, batch_size=2,
                uv_map_super=2000.0, normal_super=2000.0, sil_super=1000.0,
                w_shape=0.01, w_shape_general=0.001, w_exp=0.1,
                delta_n=0.33, normal_mask_ksize=13, early_stopping_delta=5.0,
                global_camera=True, extra_cam_steps=False, big_normal_mask=False,
                no_lm=False, use_mouth_lmk=False, occ_filter=True,
                draw_uv_corresp=False)
PRESETS = {
    'OASIS 512 (actuel)': {},
    'OASIS 256': {'size':256},
    '512 — convergence amont': {'iters':500, 'global_iters':5000},
    '512 — caméras indépendantes': {'global_camera':False},
    '512 — poids amont': {'uv_map_super':2000.0, 'normal_super':1000.0,
                         'sil_super':500.0, 'w_shape':0.2,'w_shape_general':0.05,
                         'w_exp':0.05,'iters':200,'global_iters':5000},
}
NUMBERS = [
    ('size','Résolution du rendu'), ('iters','Itérations par vue'),
    ('global_iters','Itérations globales'), ('batch_size','Vues par lot GPU'),
    ('normal_super','Poids des normales (relief)'), ('uv_map_super','Poids UV'),
    ('sil_super','Poids de silhouette'), ('w_shape','Régularisation de forme'),
    ('w_shape_general','Régularisation générale'), ('w_exp','Régularisation expression'),
    ('delta_n','Seuil de rejet normales'), ('normal_mask_ksize','Noyau du masque normales'),
    ('early_stopping_delta','Seuil arrêt anticipé'),
]
FLAGS = [
    ('global_camera','Caméra commune aux photos'),
    ('extra_cam_steps','Étapes caméra supplémentaires'),
    ('big_normal_mask','Normales : inclure oreilles et cou'),
    ('no_lm','Désactiver les repères 2D'),
    ('use_mouth_lmk','Utiliser les repères de bouche'),
    ('occ_filter','Filtrer les occultations'),
    ('draw_uv_corresp','Exporter les cartes d’erreur dans la vidéo'),
]

def linux_path(path):
    p = PureWindowsPath(path)
    if not p.is_absolute() or not p.drive or len(p.drive)!=2:
        raise ValueError('Chemin Windows absolu requis : '+str(path))
    return '/mnt/'+p.drive[0].lower()+'/'+'/'.join(p.parts[1:])

def settings_from(raw, count):
    result = {}
    for key, default in DEFAULTS.items():
        value = raw[key]
        if isinstance(default,bool):
            result[key] = bool(value)
        elif isinstance(default,int):
            result[key] = int(value)
        else:
            result[key] = float(value)
            if not math.isfinite(result[key]):
                raise ValueError(key+' : valeur non finie')
        if not isinstance(default,bool) and result[key] < 0:
            raise ValueError(key+' : valeur négative')
    if result['size'] not in (256,512):
        raise ValueError('Résolution : 256 ou 512')
    for key in ('iters','global_iters','batch_size','normal_mask_ksize'):
        if result[key] < 1: raise ValueError(key+' doit être positif')
    if result['normal_mask_ksize'] % 2 != 1:
        raise ValueError('Le noyau de masque doit être impair')
    if count < 2:
        raise ValueError('Sélectionner au moins deux photographies distinctes')
    if result['batch_size'] > count:
        raise ValueError('Le lot GPU ne peut dépasser le nombre de vues incluses')
    return result

def tracking_args(settings):
    fixed = dict(video_name='input', num_views=1, include_neck=False,
                 use_flame2023=True, ignore_mica=True, is_discontinuous=True,
                 save_meshes=True, delete_preprocessing=False)
    args = {**fixed, **settings}
    args['image_size'] = '[{0},{0}]'.format(settings['size'])
    return ' '.join(shlex.quote(f'{k}={v}') for k,v in args.items())

def json_write(path,data):
    path.parent.mkdir(parents=True,exist_ok=True)
    tmp = path.with_suffix(path.suffix+'.tmp')
    tmp.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8')
    tmp.replace(path)

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def make_dataset(files):
    records = [{'name':p.name,'sha256':sha(p)} for p in files]
    if len({i['sha256'] for i in records}) != len(records):
        raise ValueError('Photographies identiques dans la sélection')
    # Crop algorithm/cache schema, not a fitting constant.
    key = hashlib.sha256(json.dumps(['individual-crop-v1',records],sort_keys=True).encode()).hexdigest()
    return key,records


def tracking_command(settings):
    wrapper = """import runpy, sys
from pixel3dmm.utils import drawing
original_plot = drawing.plot_points
original_render = drawing.get_img_from_fig
def plot_at_input_resolution(image, pts, pts2):
    h,w = image.shape[:2]
    def render(fig, *args, **kwargs):
        kwargs.update(w=w,h=h)
        return original_render(fig, *args, **kwargs)
    drawing.get_img_from_fig = render
    try:
        result = original_plot(image, pts, pts2)
        if result.shape[:2] != (h,w):
            raise RuntimeError('Dimensions du diagnostic UV incompatibles')
        return result
    finally:
        drawing.get_img_from_fig = original_render
drawing.plot_points = plot_at_input_resolution
sys.argv = ['scripts/track.py'] + sys.argv[1:]
runpy.run_path(sys.argv[0], run_name='__main__')
"""
    return '"$python" -c '+shlex.quote(wrapper)+' '+tracking_args(settings)


WSL = ['wsl.exe','-d','Ubuntu','--','bash','-s']
BASE = r'''set -eu
base="$HOME/.local/share/oasis-pixel3dmm"
python="$base/runtime/bin/python"
export PIXEL3DMM_CODE_BASE="$base/source"
export WANDB_MODE=disabled MPLBACKEND=Agg PYTHONUNBUFFERED=1
export PATH="$base/runtime/bin:$PATH"
test -x "$python" || { echo "Runtime Pixel3DMM absent dans Ubuntu."; exit 1; }
cd "$base/source"
git rev-parse HEAD
'''
# The upstream runner uses static_crop=True, i.e. one shared bbox for all frames.
# Run the exact single-image crop independently, merge files by index afterward.
PIPELINE = r'''
export PIXEL3DMM_PREPROCESSED_DATA="$base/preprocessed-experiments/$dataset"
export PIXEL3DMM_TRACKING_OUTPUT="$base/tracking-experiments/$run_id"
mkdir -p "$PIXEL3DMM_PREPROCESSED_DATA" "$PIXEL3DMM_TRACKING_OUTPUT"
echo "OASIS_STAGE|Vérification du cache et des composants"
"$python" - "$input_dir" "$export_dir" "$count" <<'OASIS_PREP'
import os, sys, subprocess, shutil, hashlib
from pathlib import Path
from PIL import Image
import numpy as np
source, export = map(Path,sys.argv[1:3])
n = int(sys.argv[3])
pre = Path(os.environ['PIXEL3DMM_PREPROCESSED_DATA'])
data = pre/'input'
# Different runtime/source code must not silently reuse stale predictions.
fingerprint = hashlib.sha256()
for p in ('scripts/run_cropping.py','scripts/run_facer_segmentation.py','scripts/network_inference.py',
          'src/pixel3dmm/preprocessing/pipnet_utils.py'):
    fingerprint.update(Path(p).read_bytes())
stamp = fingerprint.hexdigest()
files = sorted(source.glob('*.png'))
assert len(files)==n, f'Entrée incomplète : {len(files)}/{n}'
expected = [f'{i:05d}' for i in range(n)]
def valid_image(p):
    if not p.is_file() or not p.stat().st_size: return False
    try:
        with Image.open(p) as im: im.verify()
        return True
    except Exception: return False
def complete(folder,ext):
    return all(valid_image(data/folder/(f+ext)) for f in expected)
def stage(msg): print('OASIS_STAGE|'+msg,flush=True)
def call(*args): subprocess.run([sys.executable,'-u',*args],check=True)
marker=pre/'ready.txt'
crop_stamp=pre/'crop-source.txt'
if not (marker.is_file() and marker.read_text()==stamp and all(complete(f,e) for f,e in
        [('cropped','.jpg'),('seg_og','.png'),('p3dmm/normals','.png'),('p3dmm/uv_map','.png')])):
    # Reassemble the dataset, but keep valid individual crops after an interrupted run.
    # The previous version did not create a crop stamp; allow migration only for
    # the pinned upstream checkout and matching original/crop artifacts.
    old_stamp=crop_stamp.read_text() if crop_stamp.is_file() else (
        marker.read_text() if marker.is_file() else None)
    migrate=old_stamp is None and subprocess.check_output(
        ['git','rev-parse','HEAD'],text=True).strip()=='fcd1fa973c7715b02a8948dfc679dff53cf85924'
    reuse=(old_stamp==stamp or migrate)
    marker.unlink(missing_ok=True)
    if data.exists(): shutil.rmtree(data)
    if not reuse:
        for path in [pre/'single',*[pre/f'view{i:05d}' for i in range(n)]]:
            if path.exists(): shutil.rmtree(path)
    crop_stamp.write_text(stamp)
    single=pre/'single'
    for i, src in enumerate(files):
        stage(f'Recadrage individuel : vue {i+1}/{n}')
        inp=single/'originals'/f'view{i:05d}'
        view=pre/inp.name
        original_photo=inp/'photo.png'
        cached=(reuse and original_photo.is_file() and
                hashlib.sha256(original_photo.read_bytes()).digest()==hashlib.sha256(src.read_bytes()).digest() and
                valid_image(view/'rgb/00000.jpg') and valid_image(view/'cropped/00000.jpg') and
                (view/'crop_ymin_ymax_xmin_xmax.npy').is_file())
        if cached:
            print(f'OASIS : recadrage {i+1}/{n} validé, repris du cache',flush=True)
        else:
            if view.exists(): shutil.rmtree(view)
            inp.mkdir(parents=True,exist_ok=True)
            shutil.copy2(src,original_photo)
            # Missing landmarks are permitted by the tracker. When FaceBoxes
            # cannot detect a face at all, try the same RetinaFace detector
            # already used for segmentation; do not fabricate landmarks.
            wrapper = """import runpy,sys,traceback
from pathlib import Path
from pixel3dmm import env_paths
p=Path(sys.argv[1])
view=Path(env_paths.PREPROCESSED_DATA)/p.name
crop=view/'cropped/00000.jpg'
sys.argv=['scripts/run_cropping.py','--video-or-images-path',str(p)]
try:
    runpy.run_path(sys.argv[0],run_name='__main__')
except (IndexError,ValueError) as e:
    if isinstance(e,ValueError) and str(e)=='need at least one array to stack' and crop.is_file():
        print('OASIS : aucun repère PIPNet pour cette vue; le tracker prévoit ce cas.')
    else:
        frame=traceback.extract_tb(e.__traceback__)[-1]
        no_face=(frame.name=='demo_image' and frame.filename.endswith('pipnet_utils.py') and
                 ((isinstance(e,IndexError) and 'detections[0]' in (frame.line or '')) or
                  (isinstance(e,ValueError) and 'too low detections confidence' in str(e))))
        if not no_face or crop.exists(): raise
        print('OASIS : FaceBoxes sans détection utilisable; tentative RetinaFace (FACER).',flush=True)
        import math, torch, facer, numpy as np
        from PIL import Image
        with Image.open(p/'photo.png') as im: image=im.convert('RGB')
        device='cuda' if torch.cuda.is_available() else 'cpu'
        detector=facer.face_detector('retinaface/mobilenet',device=device)
        tensor=facer.hwc2bchw(torch.from_numpy(np.array(image))).to(device=device)
        with torch.inference_mode(): faces=detector(tensor)
        if not len(faces['rects']):
            raise RuntimeError('Aucun visage détecté par FaceBoxes ni RetinaFace. Exclure cette vue ou importer une autre photographie.') from e
        # Match FACER's own highest-score convention. Use the upstream
        # Pixel3DMM crop expansion (1.42) and resolution (512), not a
        # tuned threshold. PIL pads only pixels outside the source image.
        best=int(faces['scores'].argmax().item())
        x1,y1,x2,y2=map(float,faces['rects'][best].detach().cpu().tolist())
        if not all(map(math.isfinite,(x1,y1,x2,y2))) or x2<=x1 or y2<=y1:
            raise RuntimeError('Boîte RetinaFace invalide')
        side=math.ceil(max(x2-x1,y2-y1)*1.42)
        left=math.floor((x1+x2-side)/2); top=math.floor((y1+y2-side)/2)
        box=(left,top,left+side,top+side)
        image_crop=image.crop(box).resize((512,512),Image.Resampling.BILINEAR)
        crop.parent.mkdir(parents=True,exist_ok=True)
        image_crop.save(crop,quality=95)
        np.save(view/'crop_ymin_ymax_xmin_xmax.npy',np.array([top,top+side,left,left+side]))
        print('OASIS : recadrage RetinaFace, score',float(faces['scores'][best]),'boîte',box,'— sans repères PIPNet.',flush=True)
"""
            try: call('-c',wrapper,str(inp))
            except subprocess.CalledProcessError as err:
                print(f'OASIS_ERROR|Recadrage impossible : vue {i+1}/{n}. Exclure la vue ou importer une autre photo.',flush=True)
                raise RuntimeError(f'Recadrage impossible : vue {i+1}/{n}') from err
        for folder,ext,required in [('rgb','.jpg',True),('cropped','.jpg',True),
                                     ('PIPnet_landmarks','.npy',False),('PIPnet_annotated_images','.jpg',False)]:
            original=view/folder/('00000'+ext)
            if original.is_file():
                dest=data/folder/(expected[i]+ext)
                dest.parent.mkdir(parents=True,exist_ok=True)
                shutil.copy2(original,dest)
            elif required: raise RuntimeError('Recadrage absent : '+src.name)
    if not complete('cropped','.jpg'): raise RuntimeError('Recadrages invalides')
    stage('Segmentation des visages')
    call('scripts/run_facer_segmentation.py','--video-name','input')
    if not complete('seg_og','.png'):
        missing=', '.join(str(i+1) for i,k in enumerate(expected) if not valid_image(data/'seg_og'/(k+'.png')))
        print(f'OASIS_ERROR|Segmentation impossible pour les vues {missing}. Exclure ces vues ou changer leurs photos.',flush=True)
        raise RuntimeError('Segmentation incomplète : '+missing)
    for prediction,label in [('normals','Normales — estimation du relief'),('uv_map','Correspondances UV')]:
        stage(label)
        wrapper="""import sys, runpy
from pathlib import Path
from pixel3dmm.lightning.p3dmm_system import system
original=system.load_from_checkpoint
allowed={Path('pretrained_weights/uv.ckpt').resolve(),Path('pretrained_weights/normals.ckpt').resolve()}
def load(checkpoint_path,*args,**kwargs):
    if Path(checkpoint_path).resolve() in allowed: kwargs['weights_only']=False
    return original(checkpoint_path,*args,**kwargs)
system.load_from_checkpoint=staticmethod(load)
sys.argv=['scripts/network_inference.py','model.prediction_type='+sys.argv[1],'video_name=input']
runpy.run_path(sys.argv[0],run_name='__main__')
"""
        call('-c',wrapper,prediction)
        if not complete('p3dmm/'+prediction,'.png'): raise RuntimeError('Prédictions incomplètes : '+prediction)
    marker.write_text(stamp)
else:
    print('OASIS : réutilisation du cache de prédictions vérifié',flush=True)
stage('Export des diagnostics')
diag=export/'diagnostics'
diag.mkdir(parents=True,exist_ok=True)
for i in expected:
    for folder,label,ext in [('cropped','crop','.jpg'),('seg_non_crop_annotations','seg','.png'),
                            ('p3dmm/normals','normals','.png'),('p3dmm/uv_map','uv','.png'),
                            ('PIPnet_annotated_images','landmarks','.jpg')]:
        name=('color_' if label=='seg' else '')+i+ext
        p=data/folder/name
        if p.is_file():
            with Image.open(p) as im: im.convert('RGB').save(diag/(i+'-'+label+'.png'))
    print('OASIS : vue',i,'repères PIPNet', (data/'PIPnet_landmarks'/(i+'.npy')).is_file(),flush=True)
OASIS_PREP
# Validate the neutral initialization patch from the existing installer.
grep -q 'mica_shape = np.zeros(self.config.num_shape_params' src/pixel3dmm/tracking/tracker.py || {
    echo "Patch d’initialisation neutre absent; voir Réglages > Maintenance."; exit 1;
}
echo "OASIS_STAGE|Optimisation locale et conjointe"
'''
EXPORT = r'''
echo "OASIS_STAGE|Validation et export du mesh final"
"$python" - "$PIXEL3DMM_TRACKING_OUTPUT" "$result_dir" <<'OASIS_EXPORT'
from pathlib import Path
import sys, shutil, trimesh, numpy as np
src,dst=map(Path,sys.argv[1:])
meshes=list(src.glob('*/mesh/canonical.ply'))
assert len(meshes)==1, f'Mesh canonique absent ou ambigu : {meshes}'
m=trimesh.load(meshes[0],process=False)
assert len(m.vertices) and len(m.faces) and np.isfinite(m.vertices).all()
dst.mkdir(parents=True,exist_ok=True)
m.export(dst/'canonical.obj')
video=meshes[0].parent.parent/'result.mp4'
if video.is_file(): shutil.copy2(video,dst/'result.mp4')
print('OASIS : mesh final vérifié',len(m.vertices),'sommets',len(m.faces),'triangles',flush=True)
OASIS_EXPORT
'''

# Published multi-image control, isolated from every OASIS experiment.
RESEARCH_COMMIT = 'fcd1fa973c7715b02a8948dfc679dff53cf85924'
RESEARCH_ARGS = 'video_name=example_multi_images iters=100 iters=1500 include_neck=False w_exp=0.1 use_mouth_lmk=False w_shape=0.01 w_shape_general=0.001 normal_super=2000.0 sil_super=1000.0 use_flame2023=True ignore_mica=True is_discontinuous=True'
RESEARCH_PIPELINE = r'''
test "$(git rev-parse HEAD)" = "$research_commit" || {
    echo "OASIS_ERROR|Version Pixel3DMM différente de celle du contrôle publié."; exit 1;
}
git diff --exit-code HEAD -- configs/tracking.yaml scripts/run_cropping.py scripts/run_facer_segmentation.py scripts/network_inference.py scripts/track.py media/example_multi_images media/multi_image_result.jpg
export PIXEL3DMM_PREPROCESSED_DATA="$base/preprocessed-research/$run_id"
export PIXEL3DMM_TRACKING_OUTPUT="$base/tracking-research/$run_id"
mkdir -p "$PIXEL3DMM_PREPROCESSED_DATA" "$PIXEL3DMM_TRACKING_OUTPUT"
sample="$PIXEL3DMM_CODE_BASE/media/example_multi_images"
echo "OASIS_STAGE|Contrôle des sources officielles"
"$python" - "$sample" "$result_dir" <<'RESEARCH_INPUT'
from pathlib import Path
import sys, json, hashlib, shutil, subprocess
from PIL import Image
sample,dst=map(Path,sys.argv[1:])
tracked=subprocess.check_output(['git','ls-files','--','media/example_multi_images'],text=True).splitlines()
files=sorted(sample.iterdir())
assert files and all(p.is_file() and p.suffix.lower() in ('.jpg','.jpeg','.png') for p in files), 'Example directory missing or contains non-images'
assert {p.name for p in files}=={Path(p).name for p in tracked}, 'Example images differ from tracked files'
refs=dst/'references'; refs.mkdir(exist_ok=True)
records=[]
for p in files:
    with Image.open(p) as im: im.verify()
    shutil.copy2(p,refs/p.name)
    records.append({'name':p.name,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()})
(dst/'research-inputs.json').write_text(json.dumps(records,indent=2))
with Image.open('media/multi_image_result.jpg') as im: im.convert('RGB').save(dst/'expected.png')
shutil.copy2('media/multi_image_result.jpg',dst/'expected.jpg')
(dst/'source-diff.txt').write_text(subprocess.check_output(['git','diff','HEAD'],text=True))
print('Official example:',len(records),'images',flush=True)
RESEARCH_INPUT
echo "OASIS_STAGE|Recadrage officiel de toutes les vues"
"$python" scripts/run_cropping.py --video-or-images-path "$sample"
echo "OASIS_STAGE|Segmentation officielle"
"$python" scripts/run_facer_segmentation.py --video-name example_multi_images
for prediction in normals uv_map; do
    echo "OASIS_STAGE|Prédiction officielle : $prediction"
    "$python" - "$prediction" <<'RESEARCH_PREDICT'
import runpy, sys
from pathlib import Path
from pixel3dmm.lightning.p3dmm_system import system
original=system.load_from_checkpoint
allowed={Path('pretrained_weights/uv.ckpt').resolve(),Path('pretrained_weights/normals.ckpt').resolve()}
def load(checkpoint_path,*args,**kwargs):
    if Path(checkpoint_path).resolve() in allowed: kwargs['weights_only']=False
    return original(checkpoint_path,*args,**kwargs)
system.load_from_checkpoint=staticmethod(load)
sys.argv=['scripts/network_inference.py','model.prediction_type='+sys.argv[1],'video_name=example_multi_images']
runpy.run_path(sys.argv[0],run_name='__main__')
RESEARCH_PREDICT
done
"$python" - "$result_dir" <<'RESEARCH_DIAGNOSTICS'
from pathlib import Path
import os,sys,json,shutil
dst=Path(sys.argv[1]); data=Path(os.environ['PIXEL3DMM_PREPROCESSED_DATA'])/'example_multi_images'
records=json.loads((dst/'research-inputs.json').read_text())
for folder,ext in [('cropped','.jpg'),('seg_og','.png'),('p3dmm/normals','.png'),('p3dmm/uv_map','.png')]:
    for i in range(len(records)):
        p=data/folder/(f'{i:05d}'+ext)
        assert p.is_file() and p.stat().st_size, f'Missing official preprocessing output: {p}'
        target=dst/'diagnostics'/folder/p.name
        target.parent.mkdir(parents=True,exist_ok=True); shutil.copy2(p,target)
RESEARCH_DIAGNOSTICS
grep -q 'mica_shape = np.zeros(self.config.num_shape_params' src/pixel3dmm/tracking/tracker.py || {
    echo "OASIS_ERROR|Adaptation existante ignore_mica absente; contrôle arrêté."; exit 1;
}
echo "OASIS_STAGE|Optimisation exacte du README"
# The README repeats iters; preserve it literally, including OmegaConf's last-value behavior.
# FLAME2023 uses ignore_mica=True, so the unused FLAME2020 MICA stage is not run.
'''
RESEARCH_FINISH = r'''
echo "OASIS_STAGE|Production des preuves de comparaison"
"$python" - "$result_dir" "$PIXEL3DMM_TRACKING_OUTPUT" <<'RESEARCH_RESULT'
from pathlib import Path
import sys, shutil, subprocess, tempfile, json
from PIL import Image
dst,tracking=map(Path,sys.argv[1:])
if not (dst/'canonical.ply').is_file():
    mesh=list(tracking.glob('*/mesh/canonical.ply'))
    assert len(mesh)==1
    shutil.copy2(mesh[0],dst/'canonical.ply')
# FFmpeg 9 removed -vsync, still passed by mediapy.read_video.
# Decode the already written MP4 without calling mediapy's reader.
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(['ffmpeg','-hide_banner','-loglevel','error','-i',str(dst/'result.mp4'),
                    '-fps_mode','passthrough',str(Path(tmp)/'%05d.png')],check=True)
    files=sorted(Path(tmp).glob('*.png'))
    rows=[]
    for p in files:
        with Image.open(p) as im: rows.append(im.convert('RGB'))
    count=len(json.loads((dst/'research-inputs.json').read_text()))
    assert len(rows)==count, f'Expected {count} rendered frames, got {len(rows)}'
    w,h=rows[0].size
    assert all(im.size==(w,h) for im in rows)
    with Image.open(dst/'expected.png') as expected:
        cols=expected.width//w
        assert cols and expected.width%w==0, 'Unexpected published montage dimensions'
    sheet=Image.new('RGB',(cols*w,((len(rows)+cols-1)//cols)*h))
    for i,im in enumerate(rows): sheet.paste(im,((i%cols)*w,(i//cols)*h))
    sheet.save(dst/'reproduced.png')
print('Official rendering:',len(rows),'frames',flush=True)
RESEARCH_RESULT
'''

def research_recovery_script(run_id,dst):
    assign=lambda k,v:k+'='+shlex.quote(str(v))+'\n'
    return (BASE+assign('run_id',run_id)+assign('result_dir',linux_path(dst))+
            'export PIXEL3DMM_TRACKING_OUTPUT="$base/tracking-research/$run_id"\n'+RESEARCH_FINISH)

def recoverable_research(runs):
    required=('canonical.obj','canonical.ply','expected.png','result.mp4','config-effective.yaml','research-inputs.json')
    for p in sorted(runs.glob('research-*/manifest.json'),reverse=True):
        try:
            m=json.loads(p.read_text(encoding='utf-8'))
            if m.get('experiment_type')=='research' and m.get('status')=='failed' and all((p.parent/f).is_file() and (p.parent/f).stat().st_size for f in required):
                return p.parent,m
        except (OSError,ValueError): continue
    return None

def research_finalize_manifest(dst,manifest):
    for file in ('canonical.obj','canonical.ply','expected.png','reproduced.png','result.mp4','config-effective.yaml'):
        if not (dst/file).is_file(): raise RuntimeError('Preuve manquante : '+file)
    manifest['records']=json.loads((dst/'research-inputs.json').read_text())
    manifest['status']='done'
    json_write(dst/'manifest.json',manifest)

def published_tracking(video_name):
    args=shlex.split(RESEARCH_ARGS)
    args[0]='video_name='+video_name
    config_code="""from omegaconf import OmegaConf
from pathlib import Path
import sys
cfg=OmegaConf.merge(OmegaConf.load('configs/tracking.yaml'),OmegaConf.from_cli(sys.argv[2:]))
OmegaConf.save(cfg,Path(sys.argv[1])/'config-effective.yaml')
print('Configuration effective:', 'iters=',cfg.iters,'global_iters=',cfg.global_iters,'batch_size=',cfg.batch_size,'size=',cfg.size,flush=True)
"""
    return ('"$python" -c '+shlex.quote(config_code)+' "$result_dir" '+shlex.join(args)+'\n'+
            '"$python" scripts/track.py '+shlex.join(args)+'\n'+EXPORT)

def research_script(run_id,dst):
    assign=lambda k,v:k+'='+shlex.quote(str(v))+'\n'
    return (BASE+assign('research_commit',RESEARCH_COMMIT)+assign('run_id',run_id)+
            assign('result_dir',linux_path(dst))+RESEARCH_PIPELINE+
            published_tracking('example_multi_images')+RESEARCH_FINISH)

PORTRAIT_BANK = [('01-face.jpg', 'https://angelinajoliebrasil.com.br/gallery/albums/userpics/10001/Photoshoots-2003-MartinSchoeller-005.jpg', 'b779eb9357944d9ac96627e06294a08f1714c99bb16e989f1160fc449638a092'), ('02-agius.jpg', 'https://angelinajoliebrasil.com.br/gallery/albums/userpics/10001/Photoshoots-2003-LorenzoAgius-Set4-009.jpg', 'd33c691bf0274a8b55ef1e194a400b555a6ec91012797b05523800f7dc024b1d'), ('03-gauche.jpg', 'https://angelinajoliebrasil.com.br/gallery/albums/userpics/10001/Photoshoots-2003-FiroozZahedi-Set1-006.jpg', '3c2dca75473676098317099245fcd49c5c5ef32d0f0b0c8810e9037905db2ef4'), ('04-droite.jpg', 'https://angelinajoliebrasil.com.br/gallery/albums/userpics/10001/Photoshoots-2003-GautierDeblonde-002.jpg', '9ada787ac9b0251f6a43da3b2ebf654c8c0a8356b18af78a9a39e2dfcd55f822')]

def prepare_portrait_bank(bank,dst):
    bank.mkdir(exist_ok=True,parents=True)
    sample=dst/'references'/'example_multi_images'
    sample.mkdir(parents=True)
    records=[]
    for name,url,digest in PORTRAIT_BANK:
        src=bank/name
        if not src.exists():
            req=urllib.request.Request(url,headers={'User-Agent':'Mozilla/5.0'})
            for attempt in range(2):
                try:
                    with urllib.request.urlopen(req,timeout=30) as r: data=r.read()
                    if hashlib.sha256(data).hexdigest()==digest: break
                except OSError:
                    if attempt: raise
            if hashlib.sha256(data).hexdigest()!=digest: raise ValueError('Source modifiée : '+name)
            tmp=src.with_suffix('.part');tmp.write_bytes(data);tmp.replace(src)
        if sha(src)!=digest: raise ValueError('Photo locale différente : '+name)
        records.append(dict(name=name,url=url,sha256=digest))
    json_write(dst/'research-inputs.json',records)
    return sample

# Manual image annotations on these specific originals. Match vertical
# eye-to-chin distances by an isotropic resize and crop, never warp a face.
BANK_FRAME = """from PIL import Image
from pathlib import Path
import sys,json
bank,out=map(Path,sys.argv[1:])
# Preserve the existing input resolution.
w,h=1041,1293
with Image.open(bank/'01-face.jpg') as front:
    scale=w/front.width
    front.convert('RGB').resize((w,h),Image.Resampling.LANCZOS).save(out/'01-face.png')
# Agius 009: match eye and chin heights, extending only above the photograph.
profile_box=(145,-90,935,891)
with Image.open(bank/'02-agius.jpg') as im:
    assert im.size==(935,1200)
    x,y,right,bottom=profile_box
    source=im.convert('RGB').crop((x,0,right,bottom))
    frame=Image.new('RGB',(right-x,bottom-y))
    frame.paste(source.crop((0,0,right-x,1)).resize((right-x,-y)),(0,0))
    frame.paste(source,(0,-y))
    frame.resize((w,h),Image.Resampling.LANCZOS).save(out/'02-agius.png')
# Crop boxes measured on the two approved studio files. Retain aspect ratio.
boxes={'03-gauche.jpg':(192,0,992,994),'04-droite.jpg':(0,78,700,948)}
for name,box in boxes.items():
    with Image.open(bank/name) as im:
        assert box[2]<=im.width and box[3]<=im.height
        im.convert('RGB').crop(box).resize((w,h),Image.Resampling.LANCZOS).save(out/(Path(name).stem+'.png'))
(out.parent/'framing.json').write_text(json.dumps(dict(front_scale=scale,profile_crop=profile_box,obliques=boxes)))
assert len(list(out.glob('*.png')))==4
"""

PORTRAIT_CROP = r'''
"$python" - "$sample" "$result_dir" <<'CROP4'
from pathlib import Path
import sys,runpy,json,os
import numpy as np
# Only for the pre-aligned portraits. Keep the upstream acceptance threshold.
sample,dst=map(Path,sys.argv[1:])
names=sorted(p.name for p in sample.glob('*.png'))
assert len(names)==4
src=Path('src/pixel3dmm/preprocessing/pipnet_utils.py')
code=src.read_text()
start=code.index('                if detections[0][1] < 0.75:')
end=code.index('                all_images.append(image)',start)
code=code[:start]+"""                valid=bool(detections) and bool(detections[0][1]>=0.75)
                score=float(detections[0][1]) if detections else None
                _reports.append(dict(file=_names[int(file_name.split('.')[0])],score=score,accepted=valid))
                print('FaceBoxes',_reports[-1],flush=True)
                all_detections.append(detections[0] if valid else None)
"""+code[end:]
anchor="        assert static_crop,"
assert code.count(anchor)==1
code=code.replace(anchor,"""        _save()
        _good=[x for x in all_detections if x is not None]
        if not _good: raise RuntimeError('Aucune détection utilisable pour le cadrage commun')
        if len(_good)!=len(files):
            # Compute shared statistics from accepted boxes only, then apply to every image.
            all_detections=_good
"""+anchor)
anchor="            for i, det in enumerate(all_detections):"
assert anchor in code
code=code.replace(anchor,"            for i, det in enumerate([_good[0]]*len(files)):",1)
from pixel3dmm import env_paths
sys.path.append(str(Path(env_paths.CODE_BASE)/'src/pixel3dmm/preprocessing/PIPNet/FaceBoxesV2'))
from pixel3dmm.preprocessing import pipnet_utils as mod
reports=[]
def save(): (dst/'detections.json').write_text(json.dumps(reports,indent=2))
mod.__dict__.update(_reports=reports,_names=names,_save=save)
exec(compile(code,str(src),'exec'),mod.__dict__)
sys.argv=['scripts/run_cropping.py','--video-or-images-path',str(sample)]
runpy.run_path(sys.argv[0],run_name='__main__')
data=Path(env_paths.PREPROCESSED_DATA)/sample.name
assert len(reports)==4
for i,item in enumerate(reports):
    assert (data/'cropped'/f'{i:05d}.jpg').is_file()
    item['landmarks']=(data/'PIPnet_landmarks'/f'{i:05d}.npy').is_file()
save()
profile=next(r for r in reports if r['file']=='02-agius.png')
if not profile['accepted'] or not profile['landmarks']:
    raise RuntimeError('Profil Agius refusé avant reconstruction — FaceBoxes %s, repères PIPNet %s' % (profile['score'],profile['landmarks']))
print('Profil Agius accepté avec repères PIPNet',flush=True)
CROP4
'''

PORTRAIT_VIEW = r'''
"$python" - "$result_dir" "$PIXEL3DMM_TRACKING_OUTPUT" "$originals" <<'VIEW4'
from pathlib import Path
import json,sys,numpy as np,subprocess,tempfile,hashlib,base64
dst,tracking,bank=map(Path,sys.argv[1:])
obj=(dst/'canonical.obj').read_bytes()
v=np.array([l.split()[1:4] for l in obj.splitlines() if l.startswith(b'v ')],float)
f=np.array([l.split()[1:4] for l in obj.splitlines() if l.startswith(b'f ')],int)-1
v-=(v.max(0)+v.min(0))/2
a,b,c=v[f].transpose(1,0,2)
n=np.zeros_like(v)
for i in range(3):np.add.at(n,f[:,i],np.cross(b-a,c-a))
n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),np.finfo(float).eps)
def enc(b):return base64.b64encode(b).decode()
def jpg(p):return 'data:image/jpeg;base64,'+enc(p.read_bytes())
imgs=[]
reports=json.loads((dst/'detections.json').read_text())
records=json.loads((dst/'research-inputs.json').read_text())
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(['ffmpeg','-loglevel','error','-i',str(dst/'result.mp4'),'-fps_mode','passthrough',tmp+'/%05d.png'],check=True)
    frames=sorted(Path(tmp).glob('*.png'))
    assert len(frames)==len(records)==len(reports)==4
    for i,r in enumerate(records):
        assert Path(r['name']).stem==Path(reports[i]['file']).stem
        reports[i]['checkpoint']=bool(list(tracking.glob(f'*/checkpoint/{i:05d}.frame')))
        reports[i]['video_frame']=i
        imgs.append([jpg(bank/r['name']),jpg(dst/'diagnostics/cropped'/f'{i:05d}.jpg'),'data:image/png;base64,'+enc(frames[i].read_bytes())])
(dst/'detections.json').write_text(json.dumps(reports,indent=2))
html='<!doctype html><html lang=fr><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>VISAGE · Contrôle 3D</title>\n<style>body{margin:auto;max-width:1160px;background:#101619;color:#f0f6f4;font:16px system-ui;padding:1.5vw}h1{font-size:25px;margin:8px 0}p,small{color:#b6c7ca}section,nav{display:flex;gap:10px;align-items:center;flex-wrap:wrap}section{align-items:start}article{flex:1;min-width:min(330px,100%)}canvas,#photo{width:100%;height:min(57vh,580px);object-fit:contain;background:#1b272c;display:block}canvas{touch-action:none;cursor:grab}button,a{background:#25383e;color:white;border:0;padding:10px;border-radius:6px;cursor:pointer;font:inherit}button.active,a{background:#89e0cc;color:#102524}nav{margin:12px 0}button img{width:60px;display:block}h2{font-size:17px}#video{width:100%;max-width:768px}details{margin:18px 0;overflow-wrap:anywhere}summary{cursor:pointer}input{max-width:100px}</style>\n<h1>VISAGE · Contrôle Pixel3DMM</h1>\n<small>RUNNAME · MESHCOUNT</small>\n<section><article><h2 id="label">Photographie originale</h2><img id="photo"><nav id="photos"></nav><nav><button id="crop">Voir le recadrage</button><a id="orig">Ouvrir la photo</a></nav></article>\n<article><h2>Mesh canonique sans texture · glisser pour tourner</h2><canvas width="730" height="730"></canvas>\n<nav id="poses"></nav><nav><label>Zoom <input type=range min=60 max=185 value=100 id="zoom"></label><label><input type=checkbox id="flat"> Facettes</label><a download="canonical.obj" href="data:application/octet-stream;base64,OBJDATA">OBJ original</a></nav></article></section>\n<p>La pose et l’expression de chaque photo sont différentes. La tête canonique reste au repos. Les angles proposés servent à l’inspection et ne reproduisent pas les caméras estimées.</p>\n<details open><summary>Sortie du solveur pour la photo choisie · result.mp4</summary><p>Recadrage, superposition et rendu en couleurs de normales. Ces images viennent de la vidéo de cet essai.</p><img id="video"></details>\n<details><summary>Provenance et limites</summary><p>RUNNAME · essai/canonical.obj · SHA-256 OBJHASH</p><p>La géométrie affichée est centrée pour la rotation. Le lissage interpole seulement l’éclairage. Les originaux proviennent de la banque locale. Les images publiées expected.jpg et expected.png ne sont jamais chargées. Le ZIP ne fournit ni scan de référence ni coefficients de caméra permettant de mesurer l’erreur anatomique.</p></details>\n<script>\nconst V=VERTICES,N=NORMALS,F=FACES,images=IMAGES;\nconst el=id=>document.getElementById(id),C=document.querySelector(\'canvas\'),ctx=C.getContext(\'2d\'),W=C.width,D=ctx.createImageData(W,W),Z=new Float32Array(W*W);\nlet yaw=0,pitch=0,index=0,cropped=false;\nfunction view(i){index=i;el(\'photo\').src=images[i][+cropped];el(\'video\').src=images[i][2];el(\'label\').textContent=(cropped?\'Recadrage\':\'Photographie originale\')+\' · \'+(i+1)+\'/\'+images.length;el(\'crop\').textContent=cropped?\'Voir l’original\':\'Voir le recadrage\';el(\'orig\').href=images[i][0];el(\'orig\').download=\'0000\'+i+\'.jpg\';Array.from(el(\'photos\').children).forEach((b,j)=>b.className=i===j?\'active\':\'\')}\nimages.forEach((a,i)=>{let b=document.createElement(\'button\');b.innerHTML=\'<img src="\'+a[1]+\'">\';b.onclick=()=>view(i);el(\'photos\').append(b)});el(\'crop\').onclick=()=>{cropped=!cropped;view(index)};view(0)\nfunction draw(){\nlet a=yaw*Math.PI/180,b=pitch*Math.PI/180,c=Math.cos(a),s=Math.sin(a),u=Math.cos(b),t=Math.sin(b),k=W/.33*el(\'zoom\').value/100;\nfunction rot([x,y,z]){let h=c*z-s*x;return [c*x+s*z,u*y+t*h,u*h-t*y]}\nlet P=V.map(v=>{let [x,y,z]=rot(v);return [W/2+k*x,W/2-k*y,z]}),L=N.map(n=>{let [x,y,z]=rot(n);return 62+175*Math.max(0,-.37*x+.42*y+.82*z)});\nZ.fill(-Infinity);D.data.fill(0);\nfor(let [i,j,l] of F){let [x,y,z]=P[i],[X,Y,B]=P[j],[U,T,H]=P[l],m=X-x,n=Y-y,r=U-x,q=T-y,d=m*q-r*n;if(!d)continue;\nlet xmax=Math.min(W-1,Math.floor(Math.max(x,X,U))),xmin=Math.max(0,Math.ceil(Math.min(x,X,U))),ymax=Math.min(W-1,Math.floor(Math.max(y,Y,T))),flat=el(\'flat\').checked;\nfor(let h=Math.max(0,Math.ceil(Math.min(y,Y,T)));h<=ymax;h++)for(let w=xmin;w<=xmax;w++){let e=((w-x)*q-(h-y)*r)/d,f=((h-y)*m-(w-x)*n)/d,g=1-e-f;if(e<0||f<0||g<0)continue;let o=h*W+w,dep=g*z+e*B+f*H;if(dep<=Z[o])continue;Z[o]=dep;let val=flat?(L[i]+L[j]+L[l])/3:g*L[i]+e*L[j]+f*L[l];o*=4;D.data[o]=val;D.data[o+1]=val*.96;D.data[o+2]=val*.9;D.data[o+3]=255}}\nctx.putImageData(D,0,0)}\nfor(let [name,y,p] of [[\'Face\',0,0],[\'−90°\',-90,0],[\'−45°\',-45,0],[\'+45°\',45,0],[\'+90°\',90,0],[\'Menton levé\',0,25],[\'Dos\',180,0]]){let b=document.createElement(\'button\');b.textContent=name;b.onclick=()=>{yaw=y;pitch=p;draw()};el(\'poses\').append(b)}\nlet last;C.onpointerdown=e=>{C.setPointerCapture(e.pointerId);last=[e.clientX,e.clientY]};C.onpointermove=e=>{if(!C.hasPointerCapture(e.pointerId))return;yaw+=(e.clientX-last[0])*.6;pitch=Math.max(-90,Math.min(90,pitch-(e.clientY-last[1])*.6));last=[e.clientX,e.clientY];draw()};el(\'flat\').onchange=el(\'zoom\').oninput=draw;draw()\n</script></html>\n'
html=html.replace('VERTICES',json.dumps(v.tolist())).replace('NORMALS',json.dumps(n.round(6).tolist())).replace('FACES',json.dumps(f.tolist())).replace('IMAGES',json.dumps(imgs)).replace('OBJHASH',hashlib.sha256(obj).hexdigest()).replace('OBJDATA',enc(obj)).replace('RUNNAME',dst.name).replace('MESHCOUNT',f'{len(v)} sommets · {len(f)} triangles')
(dst/'VISAGE-3D.html').write_text(html,encoding='utf8')
print('Visionneuse 3D prête',reports,flush=True)
VIEW4
'''

def portrait_pack_script(run_id,dst,sample):
    # Same pinned runtime, shared crop and tracker as the successful control.
    prefix,rest=RESEARCH_PIPELINE.split('sample="$PIXEL3DMM_CODE_BASE/media/example_multi_images"',1)
    common=rest.split('\nRESEARCH_INPUT\n',1)[1]
    crop_line='"$python" scripts/run_cropping.py --video-or-images-path "$sample"'
    assert common.count(crop_line)==1
    common=common.replace(crop_line,PORTRAIT_CROP)
    common=common.replace('Recadrage officiel de toutes les vues','Recadrage commun · détection par vue')
    assign=lambda k,v:k+'='+shlex.quote(str(v))+'\n'
    return (BASE+assign('research_commit',RESEARCH_COMMIT)+assign('run_id',run_id)+
            assign('result_dir',linux_path(dst))+prefix+assign('sample',linux_path(sample))+
            assign('originals',linux_path(dst.parent.parent/'portraits-valides'))+common+published_tracking('example_multi_images')+PORTRAIT_VIEW)

def make_report_zip(target, run_dir, capture, journal, extra_dir=None):
    import zipfile
    with zipfile.ZipFile(target,'w',compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr('journal.txt',journal)
        if capture.is_file(): z.write(capture,'capture.png')
        if run_dir and run_dir.is_dir():
            for p in sorted(run_dir.rglob('*')):
                if p.is_file(): z.write(p,'essai/'+p.relative_to(run_dir).as_posix())
        if extra_dir:
            for p in sorted(extra_dir.glob('mesh-*.png')):
                z.write(p,p.name)


def legacy_export(folder, target):
    code = r'''from pathlib import Path
import sys,trimesh,numpy as np
p=Path.home()/'.local/share/oasis-pixel3dmm'/sys.argv[1]/'input_nV1_noPho_noMICA_uv2000.0_n2000.0/mesh/canonical.ply'
m=trimesh.load(p,process=False)
assert len(m.vertices) and len(m.faces) and np.isfinite(m.vertices).all()
m.export(sys.argv[2])
'''
    return BASE+'\n"$python" -c '+shlex.quote(code)+' '+shlex.quote(folder)+' '+shlex.quote(linux_path(target))+'\n'

INSTALL_SCRIPT = 'set -eu\nbase="$HOME/.local/share/oasis-pixel3dmm"\nmkdir -p "$base"\nif [ ! -d "$base/source/.git" ]; then\n    git clone https://github.com/SimonGiebenhain/pixel3dmm.git "$base/source"\nfi\ncd "$base/source"\ngit rev-parse HEAD\ntest -f scripts/track.py\ntest -f scripts/run_preprocessing.py\ntest -f scripts/network_inference.py\necho \'Pixel3DMM source ready\'\nconda="$HOME/.local/share/oasis-mica/conda/bin/conda"\nif [ ! -x "$base/runtime/bin/python" ]; then\n    "$conda" create -y -p "$base/runtime" --override-channels -c conda-forge python=3.10 pip\nfi\npython="$base/runtime/bin/python"\nif ! "$python" -c \'import torch; assert torch.cuda.is_available(); print(torch.ones(1,device="cuda"))\'; then\n    "$python" -m pip install torch torchvision torchaudio --index-url https://download.pytorch.org/whl/cu128\nfi\n"$python" -c \'import torch; print(torch.__version__,torch.cuda.get_device_name(0)); print(torch.ones(1,device="cuda"))\'\nif [ ! -x "$base/runtime/bin/nvcc" ]; then\n    "$conda" install -y -p "$base/runtime" --override-channels -c nvidia/label/cuda-12.8.1 -c conda-forge cuda-toolkit\nfi\nexport CUDA_HOME="$base/runtime"\nexport PATH="$CUDA_HOME/bin:$PATH"\nexport TORCH_CUDA_ARCH_LIST="12.0"\nnvcc --version\nfor version in FLAME2020 FLAME2023; do\n    dest="$base/source/src/pixel3dmm/preprocessing/MICA/data/$version"\n    mkdir -p "$dest"\n    "$python" -m zipfile -e "$archives/$version.zip" "$dest"\ndone\nmask="$base/source/src/pixel3dmm/preprocessing/MICA/data/FLAME2020/FLAME_masks/FLAME_masks.pkl"\nmkdir -p "$(dirname "$mask")"\nif [ ! -s "$mask" ]; then\n    git -C "$archives/../mica/MICA" show HEAD:data/FLAME2020/FLAME_masks/FLAME_masks.pkl > "$mask.tmp"\n    mv "$mask.tmp" "$mask"\nfi\n"$python" -c \'import numpy as np,sys; print("FLAME masks validated:",list(np.load(sys.argv[1],allow_pickle=True,encoding="latin1")))\' "$mask"\n"$python" - "$base/source/src/pixel3dmm/preprocessing/MICA/data/FLAME2023" "$archives/FLAME2023.zip" <<\'FLAME_ASSET_PY\'\nfrom pathlib import Path\nimport sys, shutil, zipfile\nroot = Path(sys.argv[1])\ntarget = root / "flame2023_no_jaw.pkl"\nif not target.is_file():\n    matches = list(root.rglob(target.name))\n    if len(matches) == 1:\n        shutil.copy2(matches[0], target)\n    else:\n        with zipfile.ZipFile(sys.argv[2]) as archive:\n            print("FLAME2023 archive contents:", archive.namelist(), flush=True)\n        raise RuntimeError("Expected official flame2023_no_jaw.pkl missing or ambiguous")\nprint("FLAME2023 model located:", target, flush=True)\nFLAME_ASSET_PY\n"$python" - "$base/source/src/pixel3dmm/preprocessing/MICA/data/FLAME2020" "$archives/../mica/MICA/data/FLAME2020" <<\'FLAME2020_ASSETS_PY\'\nfrom pathlib import Path\nimport sys, shutil\nimport numpy as np\nroot, previous = map(Path, sys.argv[1:])\nfor name in ("landmark_embedding.npy", "head_template.obj", "generic_model.pkl"):\n    target = root / name\n    if not target.is_file():\n        matches = list(root.rglob(name))\n        if len(matches) == 1:\n            shutil.copy2(matches[0], target)\n        elif not matches and (previous / name).is_file():\n            shutil.copy2(previous / name, target)\n        else:\n            raise RuntimeError("Missing or ambiguous FLAME asset: " + name)\n    if name.endswith(".npy"):\n        np.load(target, allow_pickle=True, encoding="latin1")\n    print("FLAME asset verified:", target, flush=True)\nFLAME2020_ASSETS_PY\necho \'FLAME archives extracted\'\ncd "$base/source"\nif ! "$base/runtime/bin/x86_64-conda-linux-gnu-g++" -dumpversion | grep -q \'^13\'; then\n    "$conda" install -y -p "$base/runtime" --override-channels -c nvidia/label/cuda-12.8.1 -c conda-forge \'gcc_linux-64=13\' \'gxx_linux-64=13\'\nfi\nexport FORCE_CUDA=1\nexport CC="$base/runtime/bin/x86_64-conda-linux-gnu-gcc"\nexport CXX="$base/runtime/bin/x86_64-conda-linux-gnu-g++"\nexport CUDAHOSTCXX="$CXX"\ncuda_header=$(find "$CUDA_HOME/targets" -name cuda_runtime_api.h -print -quit)\ntest -n "$cuda_header"\ncuda_inc=$(dirname "$cuda_header")\ncuda_lib=$(dirname "$cuda_inc")/lib\nexport CPATH="$cuda_inc:$CUDA_HOME/include${CPATH:+:$CPATH}"\nexport LIBRARY_PATH="$cuda_lib${LIBRARY_PATH:+:$LIBRARY_PATH}"\ntorch_lib=$("$python" -c \'import torch; from pathlib import Path; print(Path(torch.__file__).parent / "lib")\')\nexport LD_LIBRARY_PATH="$torch_lib:$cuda_lib:$CUDA_HOME/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\nprintf \'#include <cuda_runtime_api.h>\\n#include <cublas_v2.h>\\n#include <cusparse.h>\\n\' | "$CXX" -x c++ -E - >/dev/null\necho "CUDA headers verified: $cuda_inc"\n\n"$CXX" --version\n"$python" -m pip install ninja wheel packaging \'numpy==1.23.5\' \'opencv-python<4.12\' \'opencv-python-headless<4.12\'\nif ! "$python" -c \'import torch; from pytorch3d import _C\'; then\n    "$python" -m pip install --no-build-isolation \'git+https://github.com/facebookresearch/pytorch3d.git@stable\'\nfi\nif ! "$python" -c \'import nvdiffrast.torch\'; then\n    "$python" -m pip install --no-build-isolation \'git+https://github.com/NVlabs/nvdiffrast.git\'\nfi\n"$python" -c \'import torch; from pytorch3d import _C; import nvdiffrast.torch as dr; print("Extensions imported"); dr.RasterizeCudaContext(); print("CUDA rasterizer ready")\'\nexport PIP_CONSTRAINT="$base/constraints.txt"\nprintf \'numpy==1.23.5\\nopencv-python<4.12\\nopencv-python-headless<4.12\\n\' > "$PIP_CONSTRAINT"\nsed \'s/^numpy==1.23$/numpy==1.23.5/; /^chumpy$/d\' requirements.txt > "$base/requirements.txt"\n"$python" -m pip install -r "$base/requirements.txt" gdown\n"$python" -m pip install --no-build-isolation chumpy\n"$python" -m pip install --no-deps -e .\npre="$base/source/src/pixel3dmm/preprocessing"\ncd "$pre"\nif [ ! -d facer/.git ]; then git clone https://github.com/FacePerceiver/facer.git; fi\ncp replacement_code/farl.py facer/facer/face_parsing/farl.py\ncp replacement_code/facer_transform.py facer/facer/transform.py\n"$python" -m pip install -e facer\nif [ ! -d PIPNet/.git ]; then git clone https://github.com/jhb86253817/PIPNet.git; fi\ncd PIPNet/FaceBoxesV2/utils\n"$python" -m pip install "Cython<3"\nPATH="$base/runtime/bin:$PATH" sh make.sh\ncd ../..\nweights="snapshots/WFLW/pip_32_16_60_r18_l2_l1_10_1_nb10"\nmkdir -p "$weights"\nif [ ! -s "$weights/epoch59.pth" ]; then "$python" -m gdown 1nVkaSbxy3NeqblwMTGvLg4nF49cI_99C -O "$weights/epoch59.pth"; fi\ncd "$base/source"\nmkdir -p pretrained_weights\nif [ ! -s pretrained_weights/uv.ckpt ]; then "$python" -m gdown 1SDV_8_qWTe__rX_8e4Fi-BE3aES0YzJY -O pretrained_weights/uv.ckpt; fi\nif [ ! -s pretrained_weights/normals.ckpt ]; then "$python" -m gdown 1KYYlpN-KGrYMVcAOT22NkVQC0UAfycMD -O pretrained_weights/normals.ckpt; fi\necho \'Pixel3DMM preprocessing dependencies and weights ready\'\nexport PIXEL3DMM_CODE_BASE="$base/source"\nexport PIXEL3DMM_PREPROCESSED_DATA="$base/preprocessed"\nexport PIXEL3DMM_TRACKING_OUTPUT="$base/tracking"\nexport WANDB_MODE=disabled\nexport MPLBACKEND=Agg\nmkdir -p "$base/preprocessed" "$base/tracking"\ncd "$base/source"\n"$python" -m pip install "scipy==1.13.1"\n"$python" -c "from scipy.integrate import simps; print(\'PIPNet scipy API ready\')"\n"$python" - <<\'PIXEL_NO_MICA_PY\'\nfrom pathlib import Path\np = Path("src/pixel3dmm/tracking/tracker.py")\ns = p.read_text()\nmarker = "        if self.config.ignore_mica:\\n            mica_shape = np.zeros(self.config.num_shape_params, dtype=np.float32)"\nif marker not in s:\n    start = s.index("        mica_folder = f\'{DATA_FOLDER}/mica\'")\n    end = s.index("        seg = ", start)\n    block = s[start:end].rstrip()\n    s = s[:start] + marker + "\\n        else:\\n" + "\\n".join("    " + line for line in block.splitlines()) + "\\n\\n" + s[end:]\n    compile(s, str(p), "exec")\n    p.write_text(s)\nprint("Official ignore_mica neutral initialization enabled without MICA files")\nPIXEL_NO_MICA_PY\nif ! command -v ffmpeg >/dev/null 2>&1; then\n    "$python" -m pip install imageio-ffmpeg\n    ffmpeg_bin=$("$python" -c \'import imageio_ffmpeg; print(imageio_ffmpeg.get_ffmpeg_exe())\')\n    ln -sf "$ffmpeg_bin" "$base/runtime/bin/ffmpeg"\nfi\nffmpeg -version | head -n 1\n'

AUDIT = r'''
export PIXEL3DMM_PREPROCESSED_DATA="$base/preprocessed"
export PIXEL3DMM_TRACKING_OUTPUT="$base/tracking"
echo "OASIS_STAGE|Comparaison des essais enregistrés avec FLAME neutre"
"$python" - "$audit_dir" "$runs" "$base" <<'AUDIT_PY'
from pathlib import Path
import sys,json,hashlib,shutil
import numpy as np,trimesh
from omegaconf import OmegaConf
from pixel3dmm.tracking.flame.FLAME import FLAME
dst,runs,base=map(Path,sys.argv[1:])
cfg=OmegaConf.load('configs/tracking.yaml')
cfg.use_flame2023=True
model=FLAME(cfg)
neutral=model.v_template.detach().cpu().numpy().astype(float)
faces=model.faces.detach().cpu().numpy()
basis=model.shapedirs.detach().cpu().numpy()[:,:,:cfg.num_shape_params].reshape(-1,cfg.num_shape_params)
trimesh.Trimesh(neutral,faces,process=False).export(dst/'neutral.obj')
def topology(f):
    x=np.sort(f,axis=1)
    return x[np.lexsort(x.T)]
def stats(x):
    return dict(rms=float(np.sqrt(np.mean(x*x))),median=float(np.median(x)),maximum=float(x.max()))
def norm(x):return np.linalg.norm(x,axis=1)
report={'units':'native FLAME coordinates','model':'FLAME2023','runs':{},'errors':{},'pairs':[]}
data={}
def add(name,p):
    m=trimesh.load(p,process=False)
    v=np.asarray(m.vertices)
    if v.shape!=neutral.shape or not np.isfinite(v).all() or not np.array_equal(topology(m.faces),topology(faces)):
        raise ValueError('Topologie ou coordonnées incompatibles')
    data[name]=v
    report['runs'][name]=dict(source=p.name,sha256=hashlib.sha256(p.read_bytes()).hexdigest(),
        displacement=stats(norm(v-neutral)),depth=stats(abs(v[:,2]-neutral[:,2])))
for manifest in runs.glob('*/manifest.json'):
    name=manifest.parent.name
    try:
        rec=json.loads(manifest.read_text(encoding='utf-8'))
        folder=manifest.parent
        src=folder/'canonical.obj'
        if not src.is_file():continue
        add(name,src)
        out=dst/name;out.mkdir(exist_ok=True)
        for fn in ['manifest.json','config-effective.yaml','result.mp4','research-inputs.json']:
            if (folder/fn).is_file():shutil.copyfile(folder/fn,out/fn)
        ds=rec.get('dataset','')
        mode='tracking-research' if rec.get('experiment_type') in ('research','portraits-valides','portraits-2001') else 'tracking-experiments'
        raw=list((base/mode/name).glob('*/mesh/canonical.ply'))
        if len(raw)==1:
            w=np.asarray(trimesh.load(raw[0],process=False).vertices)
            report['runs'][name]['export_max_abs']=float(abs(w-data[name]).max())
        if len(ds)==64 and all(c in '0123456789abcdef' for c in ds):
            pre=base/'preprocessed-experiments'/ds/'input'
        else: pre=base/'preprocessed-research'/name/'example_multi_images'
        views=[]
        for photo in sorted((pre/'cropped').glob('*.jpg')):
            shutil.copyfile(photo,out/photo.name)
            lmk=pre/'PIPnet_landmarks'/(photo.stem+'.npy')
            info={'frame':photo.stem,'landmarks':lmk.exists()}
            if lmk.exists():
                pts=np.load(lmk,allow_pickle=False)
                info['points']=pts.tolist()
            views.append(info)
        report['runs'][name]['views']=views
    except Exception as e: report['errors'][name]=str(e)
for folder in ['tracking','tracking-512']:
    for p in (base/folder).glob('input_*/mesh/canonical.ply'):
        name=folder+'-'+p.parent.parent.name
        try:add(name,p)
        except Exception as e:report['errors'][name]=str(e)
if data:
    names=list(data)
    delta=np.stack([(data[n]-neutral).ravel() for n in names],axis=1)
    coef,_,rank,_=np.linalg.lstsq(basis,delta,rcond=None)
    residual=basis@coef-delta
    for i,name in enumerate(names):
        report['runs'][name]['identity_basis_residual']=stats(norm(residual[:,i].reshape(-1,3)))
        print(name,'RMS vs FLAME',report['runs'][name]['displacement']['rms'],flush=True)
        for other in names[:i]:
            report['pairs'].append(dict(a=name,b=other,delta=stats(norm(data[name]-data[other]))))
    np.savez_compressed(dst/'geometry.npz',names=np.array(names),delta=delta,coefficients=coef)
(dst/'audit.json').write_text(json.dumps(report,indent=2))
print('Meshes analysés :',len(data),'Erreurs :',report['errors'],flush=True)
AUDIT_PY
'''


# Fixed control from the successful export. Never select by folder ordering.
AGIUS_ID = 'portraits-20261226-115835-9aabf2'
AGIUS_SHA = '822439e071555513a1128bd743878d6de3c477899b048a672d867e521facf75a'
MICA_ARGS = RESEARCH_ARGS.replace('use_flame2023=True','use_flame2023=False').replace(
    'ignore_mica=True','ignore_mica=False')
MICA_KIND = 'agius-flame2020-mica'
PHOTO_NAMES = ('Face','Profil Agius','Trois quarts gauche','Trois quarts droit')


def agius_reference(root):
    """Pin the exact previous result, including when only the exported ZIP remains."""
    import zipfile
    experiment=root/'experiments'/AGIUS_ID
    cache=root/'comparison'/AGIUS_ID
    for folder in (experiment,cache):
        mesh=folder/'canonical.obj'
        if mesh.is_file() and sha(mesh)==AGIUS_SHA:
            return folder
    for path in (root/'exports').glob('VISAGE-'+AGIUS_ID+'-*.zip'):
        try:
            with zipfile.ZipFile(path) as z:
                mesh=z.read('essai/canonical.obj')
                if hashlib.sha256(mesh).hexdigest()!=AGIUS_SHA: continue
                cache.mkdir(exist_ok=True,parents=True)
                for item in ['config-effective.yaml','research-inputs.json','result.mp4']+[
                        f'diagnostics/cropped/{i:05d}.jpg' for i in range(len(PORTRAIT_BANK))]:
                    if 'essai/'+item in z.namelist():
                        (cache/item).parent.mkdir(exist_ok=True,parents=True)
                        (cache/item).write_bytes(z.read('essai/'+item))
                (cache/'canonical.obj').write_bytes(mesh)
                return cache
        except (OSError,KeyError,zipfile.BadZipFile):
            continue
    return None


def latest_lara(root):
    # Only a completed, verified MICA run can supersede the Agius baseline.
    for folder in sorted((root/'experiments').glob('mica20-*'),reverse=True):
        try:
            rec=json.loads((folder/'manifest.json').read_text(encoding='utf8'))
            if (rec.get('status')=='done' and rec.get('experiment_type')==MICA_KIND
                    and rec.get('control_sha256')==AGIUS_SHA
                    and [r['sha256'] for r in rec['records']]==[p[2] for p in PORTRAIT_BANK]
                    and (folder/'VISAGE-3D.html').is_file()
                    and sha(folder/'canonical.obj')==rec['mesh_sha256']):
                return folder
        except (ValueError,OSError,TypeError,KeyError):
            continue
    return agius_reference(root)


def preserve_control(root,dst):
    control=agius_reference(root)
    if not control: raise FileNotFoundError('Référence Agius absente du dossier experiments et des exports')
    target=dst/'reference-2023'
    target.mkdir()
    for name in ('canonical.obj','config-effective.yaml','research-inputs.json','result.mp4'):
        if (control/name).is_file(): shutil.copyfile(control/name,target/name)
    if sha(target/'canonical.obj')!=AGIUS_SHA: raise ValueError('Référence Agius modifiée')
    frames=control/'diagnostics'/'cropped'
    for i in range(len(PORTRAIT_BANK)):
        p=frames/f'{i:05d}.jpg'
        if p.is_file(): shutil.copyfile(p,target/p.name)


# Use the existing Zielon/MICA installation under its own interpreter, so neither
# the Pixel3DMM checkout nor its dependencies have to be modified.
MICA_SETUP = r"""
mica_python="$HOME/.local/share/oasis-mica/runtime/bin/python"
data="$PIXEL3DMM_PREPROCESSED_DATA/example_multi_images"
for asset in "$mica_python" "$checkout/demo.py" "$checkout/data/pretrained/mica.tar" \
    "$checkout/data/FLAME2020/generic_model.pkl" \
    "$PIXEL3DMM_CODE_BASE/src/pixel3dmm/preprocessing/MICA/data/FLAME2020/generic_model.pkl"; do
    test -s "$asset" || { echo "OASIS_ERROR|Fichier MICA / FLAME 2020 absent : $asset"; exit 1; }
done
echo "MICA $(git -C "$checkout" rev-parse HEAD || echo local)"
"""

MICA_PREDICT = r"""
echo "OASIS_STAGE|MICA · estimation de l’identité sur les portraits recadrés"
(
cd "$checkout"
"$mica_python" -u - "$data" "$result_dir" <<'MICA_RUN'
from pathlib import Path
import numpy as np
import sys,runpy,json,hashlib
for name,value in dict(bool=bool,int=int,float=float,complex=complex,object=object,str=str,unicode=str).items():
    if name not in np.__dict__: setattr(np,name,value)
import chumpy,torch
from PIL import Image
data,dst=map(Path,sys.argv[1:])
reports=json.loads((dst/'detections.json').read_text())
if not all(r['accepted'] and r['landmarks'] for r in reports):
    raise ValueError('Détection ou repères manquants sur le jeu Agius')
names=[f'{i:05d}' for i in range(len(reports))]
if sorted(p.name for p in (data/'cropped').glob('*.*'))!=[n+'.jpg' for n in names]:
    raise ValueError('Recadrages inattendus')
for item,name in zip(reports,names):
    crop=data/'cropped'/(name+'.jpg')
    old=dst/'reference-2023'/crop.name
    item['crop_sha256']=hashlib.sha256(crop.read_bytes()).hexdigest()
    if old.is_file() and not np.array_equal(np.asarray(Image.open(old)),np.asarray(Image.open(crop))):
        raise ValueError('Cadrage différent de la référence : '+item['file'])
checkpoint=Path('data/pretrained/mica.tar').resolve()
original=torch.load
def local_load(path,*args,**kwargs):
    if isinstance(path,(str,Path)) and Path(path).resolve()==checkpoint:
        kwargs.setdefault('weights_only',False)
        weights=original(path,*args,**kwargs)
        if not {'arcface','flameModel'}<=weights.keys(): raise ValueError('Poids MICA incomplets')
        return weights
    return original(path,*args,**kwargs)
torch.load=local_load
sys.argv=['demo.py','-i',str(data/'cropped'),'-o',str(data/'mica'),'-a',str(data/'arcface')]
runpy.run_path('demo.py',run_name='__main__')
for item,name in zip(reports,names):
    p=data/'mica'/name/'identity.npy'
    item['mica']=p.is_file()
    if p.is_file():
        item['mica_sha256']=hashlib.sha256(p.read_bytes()).hexdigest()
    print('MICA',item['file'],item['mica'],flush=True)
(dst/'detections.json').write_text(json.dumps(reports,indent=2))
if not any(r['mica'] for r in reports):
    raise RuntimeError('Aucune identité MICA détectée')
MICA_RUN
)
"""

# Observe the real Tracker input, without replacing the upstream averaging or losses.
MICA_TRACK = r"""
echo "OASIS_STAGE|Pixel3DMM · FLAME 2020 et identité MICA"
"$python" - "$result_dir" @TRACK_ARGS@ <<'TRACK20'
import json,sys,os,runpy,hashlib
from pathlib import Path
import numpy as np
from omegaconf import OmegaConf
from pixel3dmm.tracking.tracker import Tracker
dst=Path(sys.argv.pop(1))
sys.argv[0]='scripts/track.py'
cfg=OmegaConf.merge(OmegaConf.load('configs/tracking.yaml'),OmegaConf.from_cli(sys.argv[1:]))
OmegaConf.save(cfg,dst/'config-effective.yaml')
assert not cfg.ignore_mica and not cfg.use_flame2023 and not cfg.early_exit and cfg.is_discontinuous
reports=json.loads((dst/'detections.json').read_text())
folder=Path(os.environ['PIXEL3DMM_PREPROCESSED_DATA'])/cfg.video_name/'mica'
keys=os.listdir(folder)
assert sorted(keys)==[f'{i:05d}' for i,r in enumerate(reports) if r['mica']]
codes=np.stack([np.load(folder/k/'identity.npy',allow_pickle=False).squeeze() for k in keys])
assert codes.shape==(len(keys),cfg.num_shape_params) and np.isfinite(codes).all()
expected=codes.mean(axis=0)
assert np.any(expected)
create=Tracker.create_parameters
def verified(self,timestep,mica_shape):
    result=create(self,timestep,mica_shape)
    actual=self.mica_shape.detach().cpu().numpy().reshape(-1)
    np.testing.assert_allclose(actual,expected)
    np.testing.assert_array_equal(self.shape.detach().cpu().numpy().reshape(-1),actual)
    assert self.MAX_STEPS==len(reports) and self.BATCH_SIZE==len(reports)
    assert not self.config.ignore_mica and not self.config.use_flame2023
    proof=dict(mica_files=keys,mean_verified=True,parameters=int(actual.size),
               mica_sha256=hashlib.sha256(actual.tobytes()).hexdigest(),
               pixel_views=self.MAX_STEPS,batch=int(self.BATCH_SIZE),flame='2020',
               weight=float(cfg.w_shape),global_iters=int(cfg.global_iters))
    (dst/'mica.json').write_text(json.dumps(proof,indent=2))
    print('Identité MICA vérifiée dans Pixel3DMM',proof,flush=True)
    return result
Tracker.create_parameters=verified
runpy.run_path(sys.argv[0],run_name='__main__')
assert (dst/'mica.json').is_file()
TRACK20
"""

MICA_VERIFY = r"""
"$python" - "$result_dir" "$PIXEL3DMM_TRACKING_OUTPUT" <<'CHECK20'
import sys,subprocess,json
from pathlib import Path
dst,tracking=map(Path,sys.argv[1:])
items=json.loads((dst/'detections.json').read_text())
out=dst/'diagnostics'/'projection'
out.mkdir(exist_ok=True)
subprocess.run(['ffmpeg','-loglevel','error','-i',str(dst/'result.mp4'),'-fps_mode','passthrough',
                '-start_number','0',str(out/'%05d.png')],check=True)
for i,item in enumerate(items):
    item['checkpoint']=len(list(tracking.glob(f'*/checkpoint/{i:05d}.frame')))==1
    item['video_frame']=i
(dst/'detections.json').write_text(json.dumps(items,indent=2))
assert all(r['checkpoint'] for r in items) and len(list(out.glob('*.png')))==len(items)
CHECK20
"""


def mica_script(dst,sample):
    prefix,rest=RESEARCH_PIPELINE.split('sample="$PIXEL3DMM_CODE_BASE/media/example_multi_images"',1)
    process=rest.split('\nRESEARCH_INPUT\n',1)[1].split("grep -q 'mica_shape")[0]
    crop='"$python" scripts/run_cropping.py --video-or-images-path "$sample"'
    assert process.count(crop)==1
    process=process.replace(crop,PORTRAIT_CROP+MICA_PREDICT)
    assignments=dict(research_commit=RESEARCH_COMMIT,run_id=dst.name,result_dir=linux_path(dst),
                     sample=linux_path(sample),checkout=linux_path(dst.parent.parent/'mica'/'MICA'))
    settings=''.join(k+'='+shlex.quote(v)+'\n' for k,v in assignments.items())
    return (BASE+settings+prefix+MICA_SETUP+process+
            MICA_TRACK.replace('@TRACK_ARGS@',shlex.join(shlex.split(MICA_ARGS)))+EXPORT+MICA_VERIFY)


# Measured half-height of the archived Agius OBJ, in metres.
VIEW_TOP = 0.15175243


def view_geometry(path,original=False):
    """Display space only. The solver never receives a MakeHuman vertex."""
    import numpy as np
    if original:
        parts=preview(path)
        vertices=[]
        triangles=[]
        offset=0
        for p,t,_ in parts:
            vertices.append(p)
            triangles.append(t.astype(np.int32)+offset)
            offset+=len(p)
        v=np.concatenate(vertices)*[-1,1,-1]
        f=np.concatenate(triangles)
    else:
        lines=path.read_bytes().splitlines()
        v=np.array([l.split()[1:4] for l in lines if l.startswith(b'v ')],float)
        f=np.array([[x.split(b'/')[0] for x in l.split()[1:4]] for l in lines if l.startswith(b'f ')],int)-1
    if not v.size or not f.size or not np.isfinite(v).all() or f.min()<0 or f.max()>=len(v):
        raise ValueError('Mesh invalide')
    v-=(v.max(0)+v.min(0))/2
    # Align the crowns instead of centering heads on very different neck cuts.
    # The orthographic framing is the same in metres for every model.
    v[:,1]+=VIEW_TOP-v[:,1].max()
    a,b,c=v[f].transpose(1,0,2)
    n=np.zeros_like(v)
    cross=np.cross(b-a,c-a)
    for i in range(3): np.add.at(n,f[:,i],cross)
    n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),np.finfo(float).eps)
    return v,n,f


def render_still(model,angle,output,size=640):
    """Orthographic preview with interpolated normals and a depth buffer."""
    import numpy as np
    from PIL import Image
    v,n,f=model
    a=np.deg2rad(angle)
    rot=np.array([[np.cos(a),0,-np.sin(a)],[0,1,0],[np.sin(a),0,np.cos(a)]])
    p=v@rot
    p[:,:2]=p[:,:2]*[size/.33,-size/.33]+size/2
    light=n@rot@np.array([-.37,.42,.82])
    brightness=62+175*np.maximum(0,light)
    rgb=np.full((size*size,3),[27,39,44],dtype=np.uint8)
    z=np.full(size*size,-np.inf)
    # Vectorize fragments in chunks to bound temporary memory on high-poly heads.
    for start in range(0,len(f),1024):
        indices=f[start:start+1024]
        q=p[indices]
        lo=np.maximum(0,np.ceil(q[:,:,:2].min(axis=1)).astype(int))
        hi=np.minimum(size-1,np.floor(q[:,:,:2].max(axis=1)).astype(int))
        width,height=np.maximum(hi-lo+1,0).T
        count=width*height
        which=np.repeat(np.arange(len(q)),count)
        if not which.size: continue
        j=np.arange(len(which))-np.repeat(count.cumsum()-count,count)
        x=lo[which,0]+j%width[which]
        y=lo[which,1]+j//width[which]
        a,b,c=q.transpose(1,0,2)
        u,vv=(b-a).T[:2]
        r,s=(c-a).T[:2]
        det=(u*s-vv*r)[which]
        dx=x-a[which,0]; dy=y-a[which,1]
        with np.errstate(invalid='ignore',divide='ignore'):
            e=(dx*s[which]-dy*r[which])/det
            h=(dy*u[which]-dx*vv[which])/det
            good=(e>=0)&(h>=0)&(e+h<=1)&(det!=0)
        w=which[good]; pixel=(y*size+x)[good]
        weights=np.column_stack((1-e[good]-h[good],e[good],h[good]))
        depth=(weights*q[w,:,2]).sum(axis=1)
        np.maximum.at(z,pixel,depth)
        visible=depth==z[pixel]
        values=(weights[visible]*brightness[indices[w[visible]]]).sum(axis=1)
        rgb[pixel[visible]]=np.clip(values[:,None]*[1,.96,.9],0,255).astype(np.uint8)
    Image.fromarray(rgb.reshape(size,size,3)).save(output)


ANGLES=(0,-90,-45,45,90)


def preview_set(path,folder,original=False):
    folder.mkdir(exist_ok=True,parents=True)
    model=view_geometry(path,original)
    for angle in ANGLES:
        render_still(model,angle,folder/f'mesh-{angle}.png')
    return model


def view_data(model):
    v,n,f=model
    def pack(arr,dtype):
        return base64.b64encode(arr.astype(dtype).tobytes()).decode('ascii')
    return [pack(v,'<f4'),pack(n,'<f4'),pack(f,'<u4')]


def build_comparison(dst,source,bank,baseline=None):
    # This runs only AFTER the independent FLAME reconstruction is on disk.
    def uri(p,mime):
        return 'data:'+mime+';base64,'+base64.b64encode(p.read_bytes()).decode('ascii')
    def flame(p,model):
        return dict(mesh=view_data(model),obj=uri(p,'application/octet-stream'),hash=sha(p))
    final=dst/'canonical.obj'
    reference=final if baseline else dst/'reference-2023'/'canonical.obj'
    if sha(reference)!=AGIUS_SHA: raise ValueError('Mauvais témoin Agius')
    dest=baseline or dst
    latest=flame(final,preview_set(final,dest/'preview'))
    agius=None if baseline else flame(reference,view_geometry(reference))
    makehuman=None
    try:
        makehuman=dict(mesh=view_data(preview_set(source,dest/'makehuman',True)))
    except Exception as exc:
        print('Témoin MakeHuman indisponible :',exc,flush=True)
    if baseline and not makehuman: raise ValueError('Témoin MakeHuman absent')
    images=[]
    for i,(name,_,digest) in enumerate(PORTRAIT_BANK):
        photo=bank/name
        if sha(photo)!=digest: raise ValueError('Original modifié : '+name)
        if baseline:
            # The previous viewer already contains the exact four solver frames.
            if i==0:
                old=(dst/'VISAGE-3D.html').read_text(encoding='utf8')
                originals=json.JSONDecoder().raw_decode(old.split(',images=',1)[1])[0]
            if originals[i][0]!=uri(photo,'image/jpeg'): raise ValueError('Mauvais original')
            images.append([PHOTO_NAMES[i],*originals[i]])
        else:
            images.append([PHOTO_NAMES[i],uri(photo,'image/jpeg'),
                uri(dst/'diagnostics'/'cropped'/f'{i:05d}.jpg','image/jpeg'),
                uri(dst/'diagnostics'/'projection'/f'{i:05d}.png','image/png')])
    data=dict(baseline=bool(baseline),models=[makehuman,agius,latest],images=images)
    html=COMPARISON_HTML.replace('@@DATA@@',json.dumps(data,separators=(',',':')))
    tmp=dest/'VISAGE-3D.html.tmp'
    tmp.write_text(html,encoding='utf8')
    tmp.replace(dest/'VISAGE-3D.html')


COMPARISON_HTML=r"""<!doctype html>
<html lang="fr"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>VISAGE · Lara</title>
<style>
*{box-sizing:border-box}body{margin:auto;max-width:1340px;background:#10191e;color:#f0f6f4;font:16px system-ui;padding:1.5vw}
header,nav{display:flex;gap:9px;align-items:center;flex-wrap:wrap}header{justify-content:space-between}
section{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}
article{min-width:0}h1{font-size:24px}h2{font-size:17px;margin:14px 0 8px}
p,small{color:#b6c7ca}button,a{border:0;border-radius:6px;background:#283b43;color:white;padding:10px;font:inherit;text-decoration:none;cursor:pointer}
button.active{background:#8de4cd;color:#102524}nav{margin:12px 0}canvas{display:block;width:100%;height:auto;touch-action:none;background:#1b272c;cursor:grab}
button img{width:64px;display:block;margin:auto auto 5px}#photo,#projection{display:block;width:100%;max-height:52vh;object-fit:contain}#projection{max-height:none}
summary{cursor:pointer}details{margin:18px 0;overflow-wrap:anywhere}input{max-width:120px}
@media(max-width:680px){body{font-size:14px}section{gap:4px}h2{font-size:14px}button,a{padding:7px}}
</style>
<header><h1>VISAGE &nbsp; / &nbsp; Lara</h1><nav><button id="mh">MakeHuman</button><button id="old">Agius · FLAME 2023</button></nav></header>
<section><article><h2 id="left"></h2><canvas width="730" height="730" id="a"></canvas></article>
<article><h2><span id="right"></span></h2><canvas width="730" height="730" id="b"></canvas></article></section>
<nav id="poses"></nav>
<nav><label>Zoom commun <input id="zoom" type="range" min="60" max="185" value="100"></label>
<label><input type="checkbox" id="flat"> Facettes</label><small>Glisser sur une tête pour tourner les deux. Même échelle et même lumière.</small></nav>
<nav><a id="obj" download="last_lara.obj">OBJ · dernière Lara</a><a id="control" download="Agius-2023.obj">OBJ · Agius 2023</a></nav>
<p>MakeHuman sert de témoin visuel uniquement. La géométrie de Lara provient des quatre portraits.</p>
<h2>Sources et superpositions de la reconstruction</h2><nav id="photos"></nav>
<nav><button id="crop">Voir le recadrage</button><a id="orig">Photo originale</a></nav>
<img id="photo" alt="Portrait"><p>Vue traitée, projection et normales de Pixel3DMM. La tête canonique est au repos.</p>
<img id="projection" alt="Sortie du solveur">
<details><summary>Empreintes SHA-256 des fichiers OBJ</summary><p id="hash"></p></details>
<script>
const {baseline,models,images}=@@DATA@@;
const el=id=>document.getElementById(id);
function unpack(data,T){const bytes=Uint8Array.from(atob(data),ch=>ch.charCodeAt(0));return new T(bytes.buffer)}
for(const model of models)if(model){
 const [v,n,f]=model.mesh;model.v=unpack(v,Float32Array);model.n=unpack(n,Float32Array);model.f=unpack(f,Uint32Array);delete model.mesh;
}
let yaw=0,pitch=0,ref=models[0]?0:(baseline?2:1),index=0,cropped=false;
function render(canvas,m){
 const ctx=canvas.getContext('2d'),W=canvas.width,D=ctx.createImageData(W,W),Z=new Float32Array(W*W);
 const {v,n,f}=m,P=new Float32Array(v.length),L=new Float32Array(v.length/3);
 const a=yaw*Math.PI/180,b=pitch*Math.PI/180,c=Math.cos(a),s=Math.sin(a),u=Math.cos(b),t=Math.sin(b),k=W/.33*el('zoom').value/100;
 for(let i=0;i<v.length;i+=3){
  const h=c*v[i+2]-s*v[i],j=c*n[i+2]-s*n[i];
  P[i]=W/2+k*(c*v[i]+s*v[i+2]);P[i+1]=W/2-k*(u*v[i+1]+t*h);P[i+2]=u*h-t*v[i+1];
  L[i/3]=62+175*Math.max(0,-.37*(c*n[i]+s*n[i+2])+.42*(u*n[i+1]+t*j)+.82*(u*j-t*n[i+1]));
 }
 Z.fill(-Infinity);const flat=el('flat').checked;
 for(let z=0;z<f.length;z+=3){
  const i=f[z],j=f[z+1],l=f[z+2],x=P[3*i],y=P[3*i+1],X=P[3*j],Y=P[3*j+1],U=P[3*l],T=P[3*l+1];
  const a=X-x,b=Y-y,r=U-x,q=T-y,d=a*q-r*b;if(!d)continue;
  const maxX=Math.min(W-1,Math.floor(Math.max(x,X,U))),minX=Math.max(0,Math.ceil(Math.min(x,X,U))),maxY=Math.min(W-1,Math.floor(Math.max(y,Y,T)));
  for(let h=Math.max(0,Math.ceil(Math.min(y,Y,T)));h<=maxY;h++)for(let w=minX;w<=maxX;w++){
   const e=((w-x)*q-(h-y)*r)/d,g=((h-y)*a-(w-x)*b)/d,o=1-e-g;if(e<0||g<0||o<0)continue;
   let p=h*W+w;const dep=o*P[3*i+2]+e*P[3*j+2]+g*P[3*l+2];if(dep<=Z[p])continue;Z[p]=dep;
   const val=flat?(L[i]+L[j]+L[l])/3:o*L[i]+e*L[j]+g*L[l];p*=4;
   D.data[p]=val;D.data[p+1]=val*.96;D.data[p+2]=val*.9;D.data[p+3]=255;
  }
 }
 ctx.putImageData(D,0,0);
}
function draw(){render(el('a'),models[ref]);render(el('b'),models[2])}
function choose(i){
 if(!models[i])return;
 ref=i;el('left').textContent=i?'Agius · FLAME 2023':'MakeHuman · original';
 el('mh').className=i?'':'active';el('old').className=i?'active':'';draw();
}
el('right').textContent='last_lara · '+(baseline?'Agius · FLAME 2023':'FLAME 2020 + MICA');
el('old').hidden=baseline;el('control').hidden=baseline;
el('mh').hidden=!models[0];el('mh').onclick=()=>choose(0);el('old').onclick=()=>choose(1);
el('obj').href=models[2].obj;if(!baseline)el('control').href=models[1].obj;
el('hash').textContent=(baseline?'':'Agius 2023 · '+models[1].hash+' / ')+'last_lara · '+models[2].hash;
for(const [name,y,p] of [['Face',0,0],['−90°',-90,0],['−45°',-45,0],['+45°',45,0],['+90°',90,0],['Menton levé',0,25],['Dos',180,0]]){
 const b=document.createElement('button');b.textContent=name;b.onclick=()=>{yaw=y;pitch=p;draw()};el('poses').append(b)
}
for(const C of [el('a'),el('b')]){
 let last,pending=false;C.onpointerdown=e=>{C.setPointerCapture(e.pointerId);last=[e.clientX,e.clientY]};
 C.onpointermove=e=>{if(!C.hasPointerCapture(e.pointerId))return;yaw+=(e.clientX-last[0])*.6;pitch=Math.max(-90,Math.min(90,pitch-(e.clientY-last[1])*.6));last=[e.clientX,e.clientY];
 if(!pending){pending=true;requestAnimationFrame(()=>{pending=false;draw()})}};
}
el('flat').onchange=el('zoom').oninput=draw;
function view(i){index=i;const pic=images[i];el('photo').src=pic[cropped?2:1];el('projection').src=pic[3];el('orig').href=pic[1];el('orig').download=pic[0]+'.jpg';
 el('crop').textContent=cropped?'Voir l’original':'Voir le recadrage';Array.from(el('photos').children).forEach((b,j)=>b.className=i===j?'active':'')}
images.forEach(([title,,src],i)=>{const b=document.createElement('button'),pic=document.createElement('img');pic.src=src;
 b.append(pic,title);b.onclick=()=>view(i);el('photos').append(b)});
el('crop').onclick=()=>{cropped=!cropped;view(index)};view(0);choose(ref);
</script></html>"""


def run_logged(args,emit,script=None,quiet=False):
    import io
    if not quiet: emit('log','> '+(subprocess.list2cmdline(args) if script else args[0]+' '+args[1]))
    error=None
    with subprocess.Popen(args,stdin=subprocess.PIPE if script else subprocess.DEVNULL,
            stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
            creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)) as proc:
        if script:
            # Drain stdout while feeding the heredocs to bash to avoid blocking both pipes.
            def feed():
                try:
                    with proc.stdin: proc.stdin.write(script.encode('utf8'))
                except BrokenPipeError: pass
            writer=threading.Thread(target=feed,daemon=True)
            writer.start()
        for raw in io.TextIOWrapper(proc.stdout,encoding='utf8',errors='replace',newline=None):
            line=raw.rstrip()
            if line.startswith('OASIS_ERROR|'): error=line.partition('|')[2]
            if line.startswith('OASIS_STAGE|'): emit('stage',line.partition('|')[2])
            elif 'STARTING ONLINE TRACKING PHASE' in line: emit('stage','Optimisation des quatre poses')
            elif 'STARTING GLOBAL TRACKING PHASE' in line: emit('stage','Optimisation globale de la forme')
            elif not quiet:
                emit('log',line)
                if '%|' in line:
                    m=re.search(r'(\d+)/(\d+)\s*\[',line)
                    if m: emit('progress',m.groups())
            if line and quiet: error=line
        if script: writer.join()
        if proc.wait(): raise RuntimeError(error or 'Échec de '+args[0]+' · code '+str(proc.returncode))


def reconstruct(root,dst,source,python,tool,emit):
    bank=root/'portraits-valides'
    manifest=dict(id=dst.name,experiment_type=MICA_KIND,status='running',control_id=AGIUS_ID,
                  control_sha256=AGIUS_SHA,upstream_commit=RESEARCH_COMMIT,command=MICA_ARGS,
                  settings={'size':256,'crop':'shared'},records=[])
    dst.mkdir(parents=True)
    log=[]
    def record(kind,value):
        if kind in ('stage','log'): log.append(value)
        emit(kind,value)
    try:
        json_write(dst/'manifest.json',manifest)
        record('stage','Préparation des quatre portraits et de la référence Agius')
        preserve_control(root,dst)
        sample=prepare_portrait_bank(bank,dst)
        manifest['records']=json.loads((dst/'research-inputs.json').read_text())
        json_write(dst/'manifest.json',manifest)
        run_logged([str(python),'-c',BANK_FRAME,str(bank),str(sample)],record)
        record('stage','Chargement de FLAME 2020 et de MICA')
        run_logged(WSL,record,mica_script(dst,sample))
        proof=json.loads((dst/'mica.json').read_text())
        if not proof['mean_verified'] or proof['pixel_views']!=len(PORTRAIT_BANK):
            raise RuntimeError('Contrôle MICA incomplet')
        manifest['mica_count']=len(proof['mica_files'])
        manifest['mesh_sha256']=sha(dst/'canonical.obj')
        record('stage','Création de la visionneuse et des vues synchronisées')
        run_logged([str(python),str(tool),'--comparison',str(dst),str(source),str(bank)],record)
        if not (dst/'VISAGE-3D.html').stat().st_size: raise RuntimeError('Visionneuse vide')
        manifest['status']='done'
        record('log',f"Calcul terminé · Pixel3DMM 4/4 · MICA {manifest['mica_count']}/4")
    except Exception as exc:
        import traceback
        manifest.update(status='failed',error=str(exc))
        record('log',traceback.format_exc())
    finally:
        (dst/'journal.txt').write_text('\n'.join(log),encoding='utf8')
        json_write(dst/'manifest.json',manifest)
    return manifest


CAPTURE_CODE="""from PIL import ImageGrab
import ctypes,sys
from ctypes import wintypes
hwnd=int(sys.argv[1])
try:
    im=ImageGrab.grab(window=hwnd)
except (TypeError,OSError):
    rect=wintypes.RECT()
    if not ctypes.windll.user32.GetWindowRect(hwnd,ctypes.byref(rect)): raise OSError('Fenêtre absente')
    im=ImageGrab.grab(bbox=(rect.left,rect.top,rect.right,rect.bottom),all_screens=True)
im.save(sys.argv[2])
"""


def export_comparison(root,dst,python,hwnd):
    directory=root/'exports'
    directory.mkdir(exist_ok=True)
    target=directory/('VISAGE-'+dst.name+'.zip')
    journal=(dst/'journal.txt').read_text(encoding='utf8')
    with tempfile.TemporaryDirectory(dir=directory) as tmp:
        shot=Path(tmp)/'capture.png'
        archive=Path(tmp)/target.name
        try:
            run_logged([str(python),'-c',CAPTURE_CODE,str(hwnd),str(shot)],lambda *_:None,quiet=True)
        except Exception as exc:
            journal+='\nCapture indisponible : '+str(exc)
        make_report_zip(archive,dst,shot,journal)
        archive.replace(target)
    return target


# Read the exact FLAME model used by the tracker. No optimization, CUDA or inference.
EXTRACT_NEUTRAL = r"""
export PIXEL3DMM_PREPROCESSED_DATA="$base/preprocessed"
export PIXEL3DMM_TRACKING_OUTPUT="$base/tracking"
"$python" - "$out" <<'NEUTRAL20'
import pickle,sys,hashlib,json
from pathlib import Path
import numpy as np
from pixel3dmm import env_paths
dst=Path(sys.argv[1])
model=Path(env_paths.FLAME_ASSETS)/'FLAME2020/generic_model.pkl'
with model.open('rb') as f: raw=pickle.load(f,encoding='latin1')
zero=np.asarray(raw['v_template'],dtype=np.float32).astype(float)
faces=np.asarray(raw['f'],dtype=int)
def read(p):
    lines=p.read_bytes().splitlines()
    v=np.array([l.split()[1:4] for l in lines if l.startswith(b'v ')],float)
    t=np.array([l.split()[1:4] for l in lines if l.startswith(b'f ')],int)-1
    return v,t
target,t=read(dst/'canonical.obj')
def topology(f):
    a=np.sort(f,axis=1)
    return a[np.lexsort(a.T)]
assert zero.shape==target.shape==(5023,3) and np.array_equal(topology(faces),topology(t))
assert np.isfinite(target).all() and np.isfinite(zero).all()
proof=json.loads((dst/'mica.json').read_text())
assert proof['flame']=='2020' and proof['parameters']==300 and proof['mean_verified']
delta=(target-zero)*1000
# Canonical output lies in the identity span. Report residual as a cross-check.
basis=np.asarray(raw['shapedirs'],dtype=np.float32)[:,:,:proof['parameters']].reshape(-1,proof['parameters']).astype(float)
coeff=np.linalg.lstsq(basis,delta.ravel(),rcond=None)[0]
residual=(basis@coeff).reshape(-1,3)-delta
def save(p,v):
    with p.open('w') as f:
        np.savetxt(f,v,fmt='v %.10f %.10f %.10f')
        np.savetxt(f,t+1,fmt='f %d %d %d')
save(dst/'neutral.obj',zero)
def digest(path): return hashlib.sha256(path.read_bytes()).hexdigest()
report=dict(model_sha256=digest(model),target_sha256=digest(dst/'canonical.obj'),
    neutral_sha256=digest(dst/'neutral.obj'),identity_basis_residual_rms_mm=float(np.sqrt(np.mean(np.sum(residual**2,axis=1)))),
    units='mm',coordinates='native FLAME xyz, no alignment, no scaling')
(dst/'neutral.json').write_text(json.dumps(report,indent=2))
print(report)
NEUTRAL20
"""

# Paired anatomical samples annotated on the verified Agius 2020 reconstruction.
# FLAME vertex indices (zero based). No fitting weights or shape modifications.
SAMPLES={
    'Lèvre supérieure':[3541], 'Lèvre inférieure':[3503],
    'Joues':[3118,2083], 'Pommettes':[3123,2096],
    'Mâchoire latérale':[3383,3579], 'Menton':[3401]}


def neutral_page(dst):
    import numpy as np
    def coords(path):
        return np.array([l.split()[1:4] for l in path.read_bytes().splitlines() if l.startswith(b'v ')],float)
    raw=coords(dst/'canonical.obj')
    neutral=coords(dst/'neutral.obj')
    delta=(raw-neutral)*1000
    report=json.loads((dst/'neutral.json').read_text())
    assert report['target_sha256']==sha(dst/'canonical.obj') and report['neutral_sha256']==sha(dst/'neutral.obj')
    # Recover presentation translation ONCE. Never center the two meshes separately.
    def pack(name,v):
        path=dst/name
        _,normals,tri=view_geometry(path)
        return dict(mesh=view_data((v+offset,normals,tri)),
                    obj='data:application/octet-stream;base64,'+base64.b64encode(path.read_bytes()).decode(),
                    hash=sha(path))
    offset=view_geometry(dst/'canonical.obj')[0][0]-raw[0]
    report['samples']={}
    rows=[]
    for name,ids in SAMPLES.items():
        d=delta[ids]
        metrics={'indices':ids,'delta_xyz_mm':d.tolist(),'mean_depth_mm':float(d[:,2].mean())}
        width='—'
        if len(ids)==2:
            dx=float(d[1,0]-d[0,0])
            metrics['width_change_mm']=dx
            width=f'{dx:+.2f}'
        report['samples'][name]=metrics
        rows.append(f"<tr><td>{name}</td><td>{width}</td><td>{d[:,1].mean():+.2f}</td><td>{d[:,2].mean():+.2f}</td></tr>")
    json_write(dst/'neutral.json',report)
    np.savetxt(dst/'deplacements.csv',np.column_stack([np.arange(len(delta)),delta,np.linalg.norm(delta,axis=1)]),
               delimiter=',',header='vertex,dx_mm,dy_mm,dz_mm,distance_mm',comments='',fmt=['%d']+['%.6f']*4)
    original=(dst/'VISAGE-3D.html').read_text(encoding='utf8')
    prev=json.JSONDecoder().raw_decode(original.split('const {baseline,models,images}=',1)[1])[0]
    assert prev['models'][2]['hash']==report['target_sha256']
    data=dict(baseline=False,models=[None,pack('neutral.obj',neutral),pack('canonical.obj',raw)],images=prev['images'])
    controls="""<nav><button id="color">Voir en relief</button><label>Couleurs
    <select id="mode"><option>Profondeur</option><option>Largeur vers l’extérieur</option><option>Hauteur</option></select></label>
    <span id="scale"></span></nav><p id="read">Survoler le visage de droite pour mesurer un déplacement.</p>"""
    table="""<h2>Déplacement depuis FLAME 2020 neutre · mm</h2>
    <table><tr><th>Repère</th><th>Largeur</th><th>Vers le haut</th><th>Vers l’avant</th></tr>"""+''.join(rows)+"""</table>
    <p>Échantillons de surface, sans recalage. Largeur = variation de la distance horizontale entre deux points.
    Pour les paires, hauteur et profondeur sont les moyennes des deux déplacements signés.
    Ces valeurs décrivent la déformation du modèle. Elles ne mesurent ni une erreur par rapport à Angelina ni l’effet de chaque photo isolée.</p>"""
    js="""
const delta=@@DELTA@@,mode=el('mode'),probe=el('b');
let heat=true,field=[],limit=1;
function mapField(){
 field=delta.map(([x,y,z],i)=>[z,x*Math.sign(models[1].v[3*i]),y][mode.selectedIndex]);
 limit=Math.max(...field.map(Math.abs))||1;
 el('scale').innerHTML='<b style="color:#60b8ff">−'+limit.toFixed(2)+'</b> · 0 · <b style="color:#ffa054">+'+limit.toFixed(2)+'</b> mm';
}
mapField();
mode.onchange=()=>{mapField();heat=true;el('color').textContent='Voir en relief';draw()};
el('color').onclick=()=>{heat=!heat;el('color').textContent=heat?'Voir en relief':'Voir les déplacements';draw()};
probe.onmousemove=e=>{
 const box=probe.getBoundingClientRect(),x=Math.floor((e.clientX-box.left)*probe.width/box.width),y=Math.floor((e.clientY-box.top)*probe.height/box.height);
 const id=probe.ids[y*probe.width+x];if(!(id>=0))return;
 const [dx,dy,dz]=delta[id];
 el('read').textContent='Sommet '+id+' · X '+dx.toFixed(2)+' mm · Y '+dy.toFixed(2)+' mm · Z '+dz.toFixed(2)+' mm';
};
""".replace('@@DELTA@@',json.dumps(delta.round(6).tolist()))
    shade="""
   if(canvas===probe){
    probe.ids[p/4]=o>=e&&o>=g?i:e>=g?j:l;
    if(heat){
     const value=(o*field[i]+e*field[j]+g*field[l])/limit;
     const rgb=value>=0?[255,138,50]:[50,163,255];
     for(let ch=0;ch<3;ch++)D.data[p+ch]=(211+(rgb[ch]-211)*Math.abs(value))*(.48+.52*val/237);
    }
   }"""
    html=COMPARISON_HTML.replace('Agius · FLAME 2023','FLAME 2020 · neutre').replace('Agius-2023','FLAME-2020-neutre').replace('Agius 2023','FLAME neutre').replace('OBJ · Agius 2023','OBJ · FLAME neutre')
    html=html.replace('<section>',controls+'<section>').replace('</style>','th,td{padding:5px 12px;text-align:right}td:first-child{text-align:left}select{padding:7px}</style>')
    html=html.replace('let yaw=0',js+'let yaw=0').replace('Z.fill(-Infinity);','if(canvas===probe)probe.ids=new Int32Array(W*W).fill(-1);Z.fill(-Infinity);')
    html=html.replace('D.data[p+3]=255;','D.data[p+3]=255;'+shade)
    html=html.replace('<p>MakeHuman sert de témoin visuel uniquement. La géométrie de Lara provient des quatre portraits.</p>',table)
    html=html.replace('@@DATA@@',json.dumps(data,separators=(',',':')))
    (dst/'FLAME-2020-neutre.html').write_text(html,encoding='utf8')


def neutral_export(root,current,python,tool):
    import zipfile
    dest=root/'comparison'/('neutral-'+current.name)
    dest.mkdir(parents=True,exist_ok=True)
    archive=root/'exports'/('VISAGE-neutre-'+current.name+'.zip')
    archive.parent.mkdir(exist_ok=True)
    page=dest/'FLAME-2020-neutre.html'
    log=[]
    try:
        for name in ['canonical.obj','mica.json','manifest.json','VISAGE-3D.html','detections.json','config-effective.yaml']:
            shutil.copyfile(current/name,dest/name)
        record=lambda event,line:log.append(str(line))
        script=BASE+'out='+shlex.quote(linux_path(dest))+'\n'+EXTRACT_NEUTRAL
        run_logged(WSL,record,script)
        run_logged([str(python),str(tool),'--neutral-page',str(dest)],record)
        status='ok'
    except Exception as exc:
        import traceback
        log.append(traceback.format_exc())
        status=str(exc)
    tmp=archive.with_suffix('.tmp')
    with zipfile.ZipFile(tmp,'w',compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr('journal.txt','\n'.join(log))
        if status=='ok':
            for item in dest.iterdir():
                if item.is_file() and item.name!='VISAGE-3D.html': z.write(item,item.name)
    tmp.replace(archive)
    return status,archive,page


def open_window(parent,social):
    import tkinter as tk
    from tkinter import ttk
    import ctypes
    root=Path(os.environ.get('LOCALAPPDATA',str(Path.home())))/'OASIS'/'faces'
    runs=root/'experiments'
    runs.mkdir(exist_ok=True,parents=True)
    tool=Path(__file__).resolve()
    python=root/'runtime'/'Scripts'/'python.exe'
    source=Path(social.path)/'art/social' if social else tool.parent.parent/'OASIS-SOCIAL'/'art/social'
    win=tk.Toplevel(parent)
    win.title('OASIS  /  VISAGE')
    win.geometry(f'{min(1160,win.winfo_screenwidth()-40)}x{min(800,win.winfo_screenheight()-90)}')
    win.minsize(680,460)
    bg='#10191e'; panel='#1b272c'; fg='#eef5f4'; dim='#b8c9cc'; teal='#89e0cc'; warn='#ffad91'
    win.configure(bg=bg)
    win.columnconfigure(0,weight=1)
    win.rowconfigure(2,weight=1)
    events=queue.Queue()
    busy=False; start=0; phase=''; progress=''; closed=False
    current=latest_lara(root)
    active=None; archive=None; angle=0
    journal=[]
    mh=None; latest=None; photos=[]
    cache=root/'comparison'/'display'
    cache.mkdir(exist_ok=True,parents=True)

    def label(owner,text='',points=10,color=fg,bold=False,background=bg,**kw):
        return tk.Label(owner,text=text,font=('Segoe UI',points,'bold' if bold else 'normal'),
                        bg=background,fg=color,anchor='w',**kw)
    def button(owner,text,command,primary=False):
        return tk.Button(owner,text=text,command=command,font=('Segoe UI',10,'bold'),
                         relief='flat',borderwidth=0,cursor='hand2',padx=12,pady=7,
                         bg=teal if primary else '#293c44',fg=bg if primary else fg,
                         activebackground='#aff4e2',activeforeground=bg,disabledforeground='#7c9298')
    header=tk.Frame(win,bg=bg)
    header.grid(row=0,column=0,sticky='ew',padx=15,pady=(10,6))
    label(header,'VISAGE',16,fg,True).pack(side='left')
    action=button(header,'Reconstruire Lara  +  ZIP',lambda:launch(),True)
    action.pack(side='right')
    subtitle=label(header,'FLAME 2020  /  MICA  /  Pixel3DMM',10,dim)
    subtitle.pack(side='left',padx=14)
    def header_size(event):
        if event.width<subtitle.winfo_reqwidth()+action.winfo_reqwidth()+165:
            subtitle.pack_forget()
        elif not subtitle.winfo_manager():
            subtitle.pack(side='left',padx=14)
    header.bind('<Configure>',header_size)
    banner=tk.Frame(win,bg=panel,padx=12,pady=6)
    banner.grid(row=1,column=0,sticky='ew',padx=15,pady=(0,6))
    banner.columnconfigure(0,weight=1)
    status=label(banner,'PRÊT',11,teal,True,panel)
    status.grid(row=0,column=0,sticky='ew')
    info=label(banner,'Un clic lance le calcul et ouvre le dossier du ZIP à la fin.',10,dim,False,panel)
    info.grid(row=1,column=0,sticky='ew')
    meter=ttk.Progressbar(banner,length=124,mode='indeterminate')
    meter.grid(row=0,column=1,rowspan=2,padx=6)
    meter.grid_remove()
    area=tk.Frame(win,bg=bg)
    area.grid(row=2,column=0,sticky='nsew',padx=12)
    area.rowconfigure(1,weight=1)
    canvases=[]
    for i,title in enumerate(('MakeHuman   /   témoin','last_lara')):
        area.columnconfigure(i,weight=1,uniform='model')
        caption=label(area,title,11,fg,True)
        caption.grid(row=0,column=i,sticky='ew',padx=4,pady=3)
        canv=tk.Canvas(area,bg=panel,highlightthickness=0,width=1,height=1)
        canv.grid(row=1,column=i,sticky='nsew',padx=4)
        canvases.append(canv)
    bottom=tk.Frame(win,bg=bg)
    bottom.grid(row=3,column=0,sticky='ew',padx=15,pady=8)
    nav=tk.Frame(bottom,bg=bg);nav.pack()
    poses={}
    def set_angle(value):
        nonlocal angle
        angle=value
        for a,b in poses.items(): b.configure(bg=teal if a==angle else '#293c44',fg=bg if a==angle else fg)
        paint()
    for a in sorted(ANGLES):
        poses[a]=button(nav,'Face' if not a else f'{a:+}°',lambda a=a:set_angle(a))
        poses[a].pack(side='left',padx=2)
    def viewer_path():
        if not current: return None
        if current.name==AGIUS_ID:
            pair=cache/AGIUS_ID/'VISAGE-3D.html'
            if pair.is_file(): return pair
        return current/'VISAGE-3D.html'
    viewer=button(nav,'Visionneuse 3D',lambda:os.startfile(str(viewer_path())))
    viewer.pack(side='left',padx=(12,0))
    neutral=button(nav,'FLAME neutre',lambda:inspect_zero())
    neutral.pack(side='left',padx=3)
    def inspect_zero():
        nonlocal busy,start,archive
        if busy or not current or current.name==AGIUS_ID: return
        busy=True;start=time.monotonic();archive=None
        action.configure(state='disabled',bg=panel)
        neutral.configure(state='disabled')
        zip_button.configure(state='disabled')
        loading('Extraction FLAME 2020')
        info.configure(text='Comparaison sommet par sommet · aucun nouveau calcul des photos')
        background(lambda:neutral_export(root,current,python,tool),'neutral')
    footer=tk.Frame(win,bg=bg)
    footer.grid(row=4,column=0,sticky='ew',padx=15,pady=(0,10))
    strip=tk.Frame(footer,bg=bg);strip.pack(side='left')
    for title in PHOTO_NAMES:
        tile=tk.Frame(strip,bg=bg);tile.pack(side='left',padx=(0,8))
        c=tk.Canvas(tile,width=78,height=64,bg=panel,highlightthickness=0);c.pack()
        label(tile,title,9,dim).pack()
        photos.append(c)
    def reveal():
        if archive:
            try: subprocess.Popen(['explorer.exe','/select,',str(archive)])
            except OSError: info.configure(text=str(archive))
    zip_button=button(footer,'Voir le ZIP',reveal)
    zip_button.pack(side='right')
    zip_button.configure(state='disabled')
    def show_log():
        popup=tk.Toplevel(win);popup.title('VISAGE · Journal')
        t=tk.Text(popup,bg=panel,fg=fg,wrap='word')
        t.pack(expand=True,fill='both')
        t.insert('end','\n'.join(journal)); t.see('end');t.configure(state='disabled')
    button(footer,'Journal',show_log).pack(side='right',padx=6)

    def emit(kind,value): events.put((kind,value))
    def background(fn,event):
        def work():
            try: emit(event,fn())
            except Exception as exc: emit(event+'_error',str(exc))
        threading.Thread(target=work,daemon=True).start()

    def picture(canvas,path,placeholder):
        canvas.delete('all')
        w,h=canvas.winfo_width(),canvas.winfo_height()
        if min(w,h)<2: return
        if path and path.is_file():
            try:
                im=tk.PhotoImage(master=win,file=str(path))
                size=min(w,h)
                if size>=im.width():
                    target=im
                else:
                    # Separate operations: Tk otherwise subsamples before zoom,
                    # throwing away most facial details.
                    num,den=max(((i,math.ceil(i*im.width()/size)) for i in range(1,5)),
                                key=lambda pair:pair[0]/pair[1])
                    target=(im if num==1 else im.zoom(num)).subsample(den)
                canvas.image=target
                canvas.create_image(w//2,h//2,image=target)
                return
            except tk.TclError: pass
        canvas.create_text(w//2,h//2,text=placeholder,fill=dim,width=w-20,justify='center')
    resize=None
    def paint():
        nonlocal resize
        resize=None
        for c,folder,message in zip(canvases,(mh,latest),('Témoin MakeHuman indisponible','Aucune reconstruction disponible')):
            picture(c,folder/f'mesh-{angle}.png' if folder else None,message)
    def resize_canvas(event):
        nonlocal resize
        if resize: win.after_cancel(resize)
        resize=win.after(100,paint)
    for c in canvases: c.bind('<Configure>',resize_canvas)
    def update_current(folder):
        nonlocal current,latest,mh
        current=folder
        if current and (current/'preview').is_dir(): latest=current/'preview'
        if current and (current/'makehuman'/'mesh-0.png').is_file(): mh=current/'makehuman'
        name='Agius · FLAME 2023' if current and current.name==AGIUS_ID else 'FLAME 2020 + MICA'
        neutral.configure(state='normal' if current and current.name!=AGIUS_ID else 'disabled')
        caption.configure(text='last_lara   /   '+(name if current else 'en attente'))
        viewer.configure(state='normal' if current and viewer_path().is_file() else 'disabled')
        paint()
    def initial_display(ref=current):
        if ref:
            # Decode only the four actual cropped inputs, never references-2001.
            run_logged([str(python),'-c',
                "from PIL import Image;from pathlib import Path;import sys;src,dst=map(Path,sys.argv[1:]);"+
                "[Image.open(p).convert('RGB').resize((64,64),Image.Resampling.LANCZOS).save(dst/(p.stem+'.png')) for p in src.glob('*.jpg')]",
                str(ref/'diagnostics'/'cropped'),str(cache)],emit,quiet=True)
            emit('photos',None)
            if ref.name==AGIUS_ID:
                path=cache/AGIUS_ID
                path.mkdir(parents=True,exist_ok=True)
                if (ref/'VISAGE-3D.html').is_file() and not (path/'VISAGE-3D.html').is_file():
                    try:
                        run_logged([str(python),str(tool),'--comparison',str(ref),str(source),
                                    str(root/'portraits-valides'),str(path)],emit,quiet=True)
                    except Exception as exc: emit('log','Visionneuse de référence : '+str(exc))
                if not all((path/'preview'/f'mesh-{a}.png').is_file() for a in ANGLES):
                    run_logged([str(python),str(tool),'--preview-set',str(ref/'canonical.obj'),str(path/'preview')],emit,quiet=True)
                emit('baseline',(ref,path/'preview'))
                if (path/'makehuman'/'mesh-0.png').is_file(): return path/'makehuman'
            elif (ref/'makehuman'/'mesh-0.png').is_file():
                return ref/'makehuman'
        folder=cache/'makehuman'
        run_logged([str(python),str(tool),'--preview-original',str(source),str(folder)],emit,quiet=True)
        return folder

    def loading(message):
        nonlocal phase,progress
        phase=message; progress=''
        meter.stop();meter.configure(mode='indeterminate');meter.grid();meter.start()
    def launch():
        nonlocal active,archive,busy,start
        if busy: return
        busy=True; journal.clear();start=time.monotonic();archive=None
        active=runs/('mica20-'+time.strftime('%Y%m%d-%H%M%S')+'-'+os.urandom(3).hex())
        action.configure(state='disabled',bg=panel)
        zip_button.configure(state='disabled')
        status.configure(text='EN COURS',fg=teal)
        info.configure(text='Calcul en cours. Le ZIP sera préparé automatiquement.')
        loading('Préparation')
        background(lambda:reconstruct(root,active,source,python,tool,emit),'result')
    def stop():
        nonlocal busy
        busy=False;meter.stop();meter.grid_remove()
        neutral.configure(state='normal' if current and current.name!=AGIUS_ID else 'disabled')
        action.configure(state='normal',bg=teal)
    def capture():
        hwnd=win.winfo_id()
        if os.name=='nt': hwnd=ctypes.windll.user32.GetAncestor(hwnd,2) or hwnd
        background(lambda:export_comparison(root,active,python,hwnd),'export')
    success=False
    def tick():
        nonlocal mh,latest,success,archive,progress
        if closed: return
        for _ in range(300):
            try: event,value=events.get_nowait()
            except queue.Empty: break
            if event=='log': journal.append(value)
            elif event=='stage':
                journal.append('=== '+value+' ===');loading(value)
            elif event=='progress':
                done,count=map(int,value)
                meter.stop();meter.configure(mode='determinate',maximum=max(1,count),value=done)
                progress=f'  ·  {done}/{count}'
            elif event=='photos':
                for i,c in enumerate(photos): picture(c,cache/f'{i:05d}.png',PHOTO_NAMES[i])
            elif event=='baseline':
                if current==value[0]: latest=value[1];update_current(current)
            elif event=='original':
                mh=value;paint()
            elif event=='original_error':
                journal.append('Aperçu : '+value)
            elif event=='result':
                success=value['status']=='done'
                if success:
                    set_angle(0);update_current(active)
                    n=value['mica_count']
                    info.configure(text=f'Pixel3DMM 4/4   ·   Identités MICA {n}/4   ·   Visionneuse prête')
                else: info.configure(text=value['error'][:94])
                loading('Export du ZIP' if success else 'Calcul interrompu · export du diagnostic')
                win.deiconify();win.lift();win.update_idletasks();win.after(300,capture)
            elif event=='neutral':
                stop()
                result,archive,page=value
                zip_button.configure(state='normal')
                journal.append('ZIP · '+str(archive))
                if result=='ok':
                    status.configure(text='TERMINÉ   /   FLAME 2020 NEUTRE',fg=teal)
                    info.configure(text='Carte des déplacements prête · ZIP disponible')
                    try: os.startfile(str(page))
                    except OSError: pass
                else:
                    status.configure(text='ÉCHEC   /   ZIP DE DIAGNOSTIC PRÊT',fg=warn)
                    info.configure(text=result[:94])
                reveal()
            elif event=='export':
                stop();archive=value
                status.configure(text='TERMINÉ   /   ZIP PRÊT' if success else 'ÉCHEC   /   ZIP DE DIAGNOSTIC PRÊT',fg=teal if success else warn)
                journal.append('ZIP · '+str(value));zip_button.configure(state='normal')
                reveal()
            elif event.endswith('_error'):
                stop();journal.append(value);status.configure(text='ERREUR',fg=warn);info.configure(text=value[:94])
        if busy:
            elapsed=int(time.monotonic()-start)
            status.configure(text=f'{elapsed//60:02d}:{elapsed%60:02d}   ·   {phase}'+progress)
        win.after(100,tick)

    def close():
        nonlocal closed
        if busy: win.iconify();return
        closed=True;win.destroy()
    win.protocol('WM_DELETE_WINDOW',close)
    update_current(current);set_angle(0)
    background(initial_display,'original')
    if current and current.name!=AGIUS_ID and not (root/'comparison'/('neutral-'+current.name)/'FLAME-2020-neutre.html').is_file():
        win.after(250,inspect_zero)
    tick()


if __name__ == '__main__':
    if len(sys.argv)==3 and sys.argv[1]=='--neutral-page':
        neutral_page(Path(sys.argv[2]))
        raise SystemExit(0)
    if len(sys.argv) in (5,6) and sys.argv[1]=='--comparison':
        build_comparison(*map(Path,sys.argv[2:]))
        raise SystemExit(0)
    if len(sys.argv)==4 and sys.argv[1] in ('--preview-set','--preview-original'):
        preview_set(Path(sys.argv[2]),Path(sys.argv[3]),sys.argv[1]=='--preview-original')
        raise SystemExit(0)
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

