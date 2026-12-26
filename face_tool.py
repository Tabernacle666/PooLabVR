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
test -x "$python" || { echo "Runtime Pixel3DMM absent. Voir Réglages > Maintenance."; exit 1; }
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


def open_window(parent, social):
    import tkinter as tk
    from tkinter import ttk, filedialog
    win=tk.Toplevel(parent)
    win.title('OASIS · VISAGE | Laboratoire de reconstruction')
    win.geometry('1280x790')
    win.minsize(850,560)
    root=Path(os.environ.get('LOCALAPPDATA',str(Path.home())))/'OASIS'/'faces'
    refs=root/'references-2001-v2'
    runs=root/'experiments'
    for p in (refs,runs): p.mkdir(parents=True,exist_ok=True)
    python=root/'runtime'/'Scripts'/'python.exe'
    tool=Path(__file__).with_name('face_tool.py').resolve()
    source=Path(social.path)/'art/social' if social else tool.parent.parent/'OASIS-SOCIAL'/'art/social'
    events=queue.Queue()
    busy=False
    started=0
    stage_text=''
    log_lines=[]
    paths=[]
    exclusion_path=refs/'excluded.json'
    try:
        excluded=set(json.loads(exclusion_path.read_text(encoding='utf-8')))
    except (OSError,ValueError,TypeError):
        excluded=set()
    # Initial portrait selection only; respect subsequent user overrides.
    portrait_selection=refs/'portrait-selection.json'
    if portrait_selection.is_file():
        try: excluded=set(json.loads(portrait_selection.read_text(encoding='utf-8')))
        except (ValueError,OSError,TypeError): pass
    else:
        excluded.update(('03-profil.jpg','06-epaule.jpg','07-face-distance.jpg'))
    exclusion_path=portrait_selection
    run_map={}
    photo_token=0
    mesh_token=0
    mesh_pending=None
    closed=False
    last_run_id=None
    auto_export=False
    exporting=False
    pending_report=None

    style=ttk.Style(win)
    style.configure('FaceTitle.TLabel',font=('Segoe UI',17,'bold'))
    style.configure('FaceSection.TLabel',font=('Segoe UI',11,'bold'))
    style.configure('FaceRun.TButton',font=('Segoe UI',11,'bold'),padding=8)
    win.columnconfigure(0,weight=1)
    win.rowconfigure(2,weight=1)
    top=ttk.Frame(win,padding=(12,9)); top.grid(row=0,column=0,sticky='ew')
    top.columnconfigure(0,weight=1)
    ttk.Label(top,text='VISAGE',style='FaceTitle.TLabel').grid(row=0,column=0,sticky='w')
    ttk.Label(top,text='Pixel3DMM / FLAME 2023 — laboratoire indépendant').grid(row=1,column=0,sticky='w')
    pack_button=ttk.Button(top,text='Angelina · 4 vues',command=lambda:run_pack())
    pack_button.grid(row=1,column=1,sticky='ew',padx=6,pady=(4,0))
    run_button=ttk.Button(top,text='Reconstruire · portraits',style='FaceRun.TButton',command=lambda:launch())
    run_button.grid(row=1,column=2,sticky='ew',pady=(4,0))
    research_button=ttk.Button(top,text='Contrôle chercheurs',style='FaceRun.TButton',command=lambda:research())
    research_button.grid(row=0,column=1,sticky='ew',padx=6)
    export_button=ttk.Button(top,text='ZIP capture + journal',command=lambda:export_zip())
    export_button.grid(row=0,column=2,sticky='ew')
    audit_button=ttk.Button(top,text='Diagnostic des essais',command=lambda:audit_runs())
    audit_button.grid(row=0,column=0,sticky='e',padx=5)
    banner=tk.Frame(win,bg='#e3eef4',padx=12,pady=7)
    banner.grid(row=1,column=0,sticky='ew',padx=12,pady=(0,8))
    banner.columnconfigure(0,weight=1)
    state=tk.Label(banner,text='PRÊT',bg='#e3eef4',fg='#173a51',font=('Segoe UI',12,'bold'),anchor='w')
    state.grid(row=0,column=0,sticky='ew')
    detail=tk.Label(banner,text='Sélectionner vos références et lancer une reconstruction.',bg='#e3eef4',fg='#173a51',anchor='w')
    detail.grid(row=1,column=0,sticky='ew')
    progress=ttk.Progressbar(banner,mode='indeterminate',length=150)
    progress.grid(row=0,column=1,rowspan=2,padx=8)
    notebook=ttk.Notebook(win); notebook.grid(row=2,column=0,sticky='nsew',padx=12,pady=(0,10))
    compare=ttk.Frame(notebook,padding=8); settings_tab=ttk.Frame(notebook); logs_tab=ttk.Frame(notebook,padding=8)
    notebook.add(compare,text='Comparaison')
    research_tab=ttk.Frame(notebook,padding=8)
    notebook.add(research_tab,text='Contrôle chercheurs')
    research_tab.rowconfigure(2,weight=1)
    research_label=ttk.Label(research_tab,text='Lancer le contrôle chercheurs pour comparer au résultat publié.')
    research_label.grid(row=0,column=0,columnspan=2,sticky='ew',pady=(0,8))
    research_canvases=[]
    for i,label in enumerate(('Résultat publié','Résultat reproduit ici')):
        research_tab.columnconfigure(i,weight=1,uniform='research')
        ttk.Label(research_tab,text=label,style='FaceSection.TLabel').grid(row=1,column=i,sticky='w')
        c=tk.Canvas(research_tab,bg='#202b34',highlightthickness=0)
        c.grid(row=2,column=i,sticky='nsew',padx=3)
        c.bind('<Configure>',lambda _e,c=c:fit(c))
        research_canvases.append(c)
    notebook.add(settings_tab,text='Réglages')
    notebook.add(logs_tab,text='Journal')
    compare.rowconfigure(0,weight=1)
    for j in range(3): compare.columnconfigure(j,weight=1,uniform='views')
    left=ttk.Frame(compare,padding=(0,0,8,0)); left.grid(row=0,column=0,sticky='nsew')
    left.rowconfigure(4,weight=1); left.columnconfigure(0,weight=1)
    ttk.Label(left,text='Références actives',style='FaceSection.TLabel').grid(row=0,column=0,sticky='w')
    tree=ttk.Treeview(left,columns=('use','name'),show='headings',height=7,selectmode='browse')
    tree.heading('use',text='Incl.'); tree.column('use',width=48,minwidth=44,stretch=False,anchor='center')
    tree.heading('name',text='Photographie'); tree.column('name',width=170,minwidth=70)
    tree.grid(row=1,column=0,sticky='ew',pady=(5,3))
    ref_actions=ttk.Frame(left); ref_actions.grid(row=2,column=0,sticky='ew')
    add_button=ttk.Button(ref_actions,text='Importer',command=lambda:import_photos())
    add_button.pack(side='left')
    toggle_button=ttk.Button(ref_actions,text='Inclure / exclure',command=lambda:toggle_ref())
    toggle_button.pack(side='left',padx=4)
    modes=['Photo originale','Recadrage','Segmentation','Normales','UV','Repères']
    photo_mode=tk.StringVar(value=modes[0])
    photo_combo=ttk.Combobox(left,textvariable=photo_mode,values=modes,state='readonly')
    photo_combo.grid(row=3,column=0,sticky='ew',pady=5)
    photo_canvas=tk.Canvas(left,bg='#202b34',highlightthickness=0)
    photo_canvas.grid(row=4,column=0,sticky='nsew')
    selection_info=ttk.Label(left,text='',wraplength=230)
    selection_info.grid(row=5,column=0,sticky='ew',pady=3)

    choices=[]
    canvases=[]
    for j,label in enumerate(('Résultat A','Résultat B'),1):
        panel=ttk.Frame(compare,padding=(4,0,4,0))
        panel.grid(row=0,column=j,sticky='nsew')
        panel.columnconfigure(0,weight=1); panel.rowconfigure(2,weight=1)
        ttk.Label(panel,text=label,style='FaceSection.TLabel').grid(row=0,column=0,sticky='w')
        var=tk.StringVar(value='Lara originale' if j==1 else 'FLAME 512 — historique')
        combo=ttk.Combobox(panel,textvariable=var,state='readonly')
        combo.grid(row=1,column=0,sticky='ew',pady=5)
        combo.bind('<<ComboboxSelected>>',lambda _e:request_mesh())
        canvas=tk.Canvas(panel,bg='#203f40',highlightthickness=0)
        canvas.grid(row=2,column=0,sticky='nsew')
        canvas.bind('<Configure>',lambda _e:request_mesh())
        choices.append((var,combo)); canvases.append(canvas)
    control=ttk.Frame(compare); control.grid(row=1,column=1,columnspan=2,sticky='ew',pady=(8,0))
    control.columnconfigure(1,weight=1)
    angle=tk.DoubleVar(value=0); degrees=tk.StringVar(value='0°')
    ttk.Label(control,text='Rotation commune').grid(row=0,column=0,padx=(0,8))
    def angle_change(v):
        degrees.set(f'{float(v):.0f}°')
        request_mesh()
    ttk.Scale(control,from_=-180,to=180,variable=angle,command=angle_change).grid(row=0,column=1,sticky='ew')
    ttk.Label(control,textvariable=degrees,width=6).grid(row=0,column=2)
    quick=ttk.Frame(control); quick.grid(row=1,column=0,columnspan=3,pady=(4,0))
    for v in (-90,-45,0,45,90):
        ttk.Button(quick,text=f'{v}°',width=6,command=lambda a=v:(angle.set(a),angle_change(a))).pack(side='left',padx=2)

    # Scroll settings rather than making controls compete with preview height.
    settings_tab.columnconfigure(0,weight=1); settings_tab.rowconfigure(0,weight=1)
    sc=tk.Canvas(settings_tab,highlightthickness=0)
    sb=ttk.Scrollbar(settings_tab,orient='vertical',command=sc.yview)
    sc.configure(yscrollcommand=sb.set); sc.grid(row=0,column=0,sticky='nsew'); sb.grid(row=0,column=1,sticky='ns')
    sf=ttk.Frame(sc,padding=14); item=sc.create_window((0,0),window=sf,anchor='nw')
    sf.bind('<Configure>',lambda _e:sc.configure(scrollregion=sc.bbox('all')))
    sc.bind('<Configure>',lambda e:sc.itemconfigure(item,width=e.width))
    def wheel(e): sc.yview_scroll(-int(e.delta/120),'units')
    sc.bind('<Enter>',lambda _e:sc.bind_all('<MouseWheel>',wheel))
    sc.bind('<Leave>',lambda _e:sc.unbind_all('<MouseWheel>'))
    sf.columnconfigure(1,weight=1)
    preset=tk.StringVar(value='OASIS 512 (actuel)')
    ttk.Label(sf,text='Préréglage',style='FaceSection.TLabel').grid(row=0,column=0,sticky='w')
    pc=ttk.Combobox(sf,textvariable=preset,values=list(PRESETS),state='readonly')
    pc.grid(row=0,column=1,sticky='ew',padx=8)
    vars={}
    settings_widgets=[pc]
    for i,(key,label) in enumerate(NUMBERS,1):
        row=i+1
        ttk.Label(sf,text=label).grid(row=row,column=0,sticky='w',pady=3)
        var=tk.StringVar(value=str(DEFAULTS[key])); vars[key]=var
        if key=='size': w=ttk.Combobox(sf,textvariable=var,values=(256,512),state='readonly',width=12)
        else: w=ttk.Entry(sf,textvariable=var,width=18)
        w.grid(row=row,column=1,sticky='w',padx=8)
        settings_widgets.append(w)
    off=len(NUMBERS)+2
    ttk.Separator(sf).grid(row=off,column=0,columnspan=2,sticky='ew',pady=8)
    for i,(key,label) in enumerate(FLAGS,off+1):
        var=tk.BooleanVar(value=DEFAULTS[key]); vars[key]=var
        w=ttk.Checkbutton(sf,text=label,variable=var)
        w.grid(row=i,column=0,columnspan=2,sticky='w',pady=3)
        settings_widgets.append(w)
    off+=len(FLAGS)+1
    ttk.Label(sf,text='Les poids proviennent du test OASIS existant ou de tracking.yaml amont. Le lot GPU reste à 2 par défaut pour isoler les changements.',wraplength=620).grid(row=off,column=0,columnspan=2,sticky='w',pady=7)
    ttk.Label(sf,text='FLAME 2023 · initialisation neutre · photos discontinues · recadrages indépendants. Les repères sont facultatifs sur un profil.',wraplength=620).grid(row=off+1,column=0,columnspan=2,sticky='w')
    ttk.Separator(sf).grid(row=off+2,column=0,columnspan=2,sticky='ew',pady=10)
    ttk.Label(sf,text='Maintenance',style='FaceSection.TLabel').grid(row=off+3,column=0,sticky='w')
    repair=ttk.Button(sf,text='Ouvrir dossier de travail',command=lambda:os.startfile(root))
    repair.grid(row=off+3,column=1,sticky='w')
    setup_button=ttk.Button(sf,text='Réparer le runtime existant',command=lambda:repair_runtime())
    setup_button.grid(row=off+4,column=1,sticky='w',pady=4)
    ttk.Label(sf,text='Le runtime WSL installé est réutilisé. Aucune installation pendant les essais. La réparation seule reprend le bootstrap historique.',wraplength=600).grid(row=off+5,column=0,columnspan=2,sticky='w')
    custom_button=ttk.Button(sf,text='Essai manuel avec ces réglages',command=lambda:launch(True))
    custom_button.grid(row=off+6,column=0,columnspan=2,sticky='w',pady=8)
    ttk.Label(sf,text='Le bouton Portraits utilise toujours la configuration du contrôle chercheurs.',wraplength=520).grid(row=off+7,column=0,columnspan=2,sticky='w')
    settings_widgets.append(custom_button)
    def apply_preset(_e=None):
        data={**DEFAULTS,**PRESETS[preset.get()]}
        for k,v in data.items(): vars[k].set(v if isinstance(v,bool) else str(v))
    pc.bind('<<ComboboxSelected>>',apply_preset)

    logs_tab.columnconfigure(0,weight=1); logs_tab.rowconfigure(1,weight=1)
    ttk.Button(logs_tab,text='Copier le journal complet',command=lambda:(win.clipboard_clear(),win.clipboard_append('\n'.join(log_lines)))).grid(row=0,column=0,sticky='w',pady=(0,6))
    log=tk.Text(logs_tab,wrap='word',font=('Consolas',10),state='disabled')
    y=ttk.Scrollbar(logs_tab,command=log.yview); log.configure(yscrollcommand=y.set)
    log.grid(row=1,column=0,sticky='nsew'); y.grid(row=1,column=1,sticky='ns')

    def append(line):
        log_lines.append(line)
        log.configure(state='normal'); log.insert('end',line+'\n'); log.see('end'); log.configure(state='disabled')
    def display(c,data=None,message=None):
        if data: c.original=tk.PhotoImage(data=data,format='png')
        else: c.original=None
        c.message=message
        fit(c)
    def fit(c):
        c.delete('all')
        w,h=max(1,c.winfo_width()),max(1,c.winfo_height())
        im=getattr(c,'original',None)
        if im:
            factor=max(1,math.ceil(max(im.width()/w,im.height()/h)))
            c.scaled=im.subsample(factor,factor)
            c.create_image(w//2,h//2,image=c.scaled)
        elif getattr(c,'message',None):
            c.create_text(w//2,h//2,text=c.message,fill='white',width=max(1,w-20),justify='center')
    photo_canvas.bind('<Configure>',lambda _e:fit(photo_canvas))
    def stream(args,script=None,log_output=True):
        if log_output: events.put(('log','> '+subprocess.list2cmdline(args)))
        error_detail=None
        with subprocess.Popen(args,stdin=subprocess.PIPE if script is not None else None,
                stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)) as p:
            if script is not None:
                p.stdin.write(script.encode('utf-8')); p.stdin.close()
            import io
            for line in io.TextIOWrapper(p.stdout,encoding='utf-8',errors='replace',newline=None):
                line=line.rstrip()
                if log_output:
                    if line.startswith('OASIS_ERROR|'):
                        error_detail=line.split('|',1)[1]
                        events.put(('log',error_detail))
                    elif line.startswith('OASIS_STAGE|'): events.put(('stage',line.split('|',1)[1]))
                    elif 'STARTING ONLINE TRACKING PHASE' in line: events.put(('stage','Optimisation de chaque vue'))
                    elif 'STARTING GLOBAL TRACKING PHASE' in line: events.put(('stage','Optimisation globale de l’identité'))
                    else:
                        events.put(('log',line))
                        if '%|' in line or re.search(r'\b\d+/\d+\s*\[',line):
                            events.put(('progress_text',line[:130]))
            if p.wait()!=0: raise RuntimeError(error_detail or ('Commande échouée (code '+str(p.returncode)+') : '+args[0]))
    def stage(s): events.put(('stage',s))
    def color_state(title,desc,background,foreground):
        for w in (banner,state,detail): w.configure(bg=background)
        for w in (state,detail): w.configure(fg=foreground)
        state.configure(text=title); detail.configure(text=desc)
    def set_busy(flag):
        nonlocal busy
        busy=flag
        for b in (audit_button,pack_button,run_button,research_button,export_button,add_button,toggle_button,setup_button): b.configure(state='disabled' if flag else 'normal')
        for w in settings_widgets:
            if isinstance(w,ttk.Combobox): w.configure(state='disabled' if flag else 'readonly')
            else: w.configure(state='disabled' if flag else 'normal')
    def job(label,fn):
        nonlocal started,stage_text
        if busy: return
        set_busy(True); started=time.monotonic(); stage_text=label
        color_state('EN COURS — '+label,'Attendre la fin de cette opération.','#fff1cc','#6b4710')
        progress.start()
        def worker():
            try: result=fn(); events.put(('job_done',result))
            except Exception as exc: events.put(('job_error',str(exc)))
        threading.Thread(target=worker,daemon=True).start()
    def repair_runtime():
        def worker():
            if not python.is_file():
                stage('Installation Python Visage')
                stream([sys.executable,'-m','venv',str(root/'runtime')])
            stream([str(python),'-m','pip','install','numpy','pillow','opencv-python','mediapipe'])
            archives=root/'pixel3dmm'; archives.mkdir(exist_ok=True)
            for name in ('FLAME2020.zip','FLAME2023.zip'):
                src=Path.home()/'Downloads'/name; dst=archives/name
                if src.is_file() and not dst.is_file(): shutil.copy2(src,dst)
                if not dst.is_file(): raise FileNotFoundError('Archive officielle manquante : '+str(dst))
            stage('Réparation Pixel3DMM / WSL')
            stream(WSL,'archives='+shlex.quote(linux_path(archives))+'\n'+INSTALL_SCRIPT)
            return ('pack','Runtime réparé. Aucun résultat historique modifié.')
        job('Maintenance du runtime',worker)
    def valid_image(path):
        stream([str(python),'-c','from PIL import Image; import sys; im=Image.open(sys.argv[1]); im.verify()',str(path)],log_output=False)
    def run_pack():
        nonlocal last_run_id,auto_export
        if busy: return
        bank=root/'portraits-valides'
        run_id='portraits-'+time.strftime('%Y%m%d-%H%M%S')+'-'+os.urandom(3).hex()
        dst=runs/run_id; dst.mkdir()
        last_run_id=run_id; auto_export=True
        manifest=dict(id=run_id,experiment_type='portraits-valides',settings={'size':256,'crop':'shared'},
                      status='running',records=[],command=RESEARCH_ARGS,upstream_commit=RESEARCH_COMMIT)
        def worker():
            try:
                stage('Vérification des quatre originaux')
                sample=prepare_portrait_bank(bank,dst)
                stream([str(python),'-c',BANK_FRAME,str(bank),str(sample)],log_output=False)
                manifest['records']=json.loads((dst/'research-inputs.json').read_text())
                json_write(dst/'manifest.json',manifest)
                stream(WSL,portrait_pack_script(run_id,dst,sample))
                if not (dst/'canonical.obj').is_file(): raise RuntimeError('Mesh absent')
                manifest['status']='done'; json_write(dst/'manifest.json',manifest)
                return ('run',run_id)
            except Exception as exc:
                manifest.update(status='failed',error=str(exc)); json_write(dst/'manifest.json',manifest); raise
            finally: events.put(('save_log',dst/'journal.txt'))
        job('Angelina · quatre vues · configuration du contrôle',worker)
    def import_photos():
        names=filedialog.askopenfilenames(parent=win,filetypes=[('Photographies','*.jpg *.jpeg *.png *.webp *.jfif'),('Tous les fichiers','*.*')])
        if not names: return
        def worker():
            for name in names:
                p=Path(name); valid_image(p)
                target=refs/('import-'+sha(p)[:12]+p.suffix.lower())
                if not target.exists(): shutil.copy2(p,target)
            return ('pack',f'{len(names)} photographie(s) importée(s).')
        job('Import des références',worker)
    def refresh_refs():
        prev=tree.selection()
        old=prev[0] if prev else None
        tree.delete(*tree.get_children())
        paths[:]=[p for p in sorted(refs.iterdir()) if p.name not in RETIRED_REFERENCES and p.suffix.lower() in ('.jpg','.jpeg','.png','.webp','.jfif') and p.is_file()]
        labels={n:l for n,l,*_ in PACK}
        for p in paths: tree.insert('','end',iid=p.name,values=('✓' if p.name not in excluded else '—',labels.get(p.name,p.name)))
        if paths:
            tree.selection_set(old if old in tree.get_children() else paths[0].name)
            show_photo()
        else: display(photo_canvas,message='Importer des références si nécessaire. Le contrôle chercheurs est indépendant.')
        n=sum(p.name not in excluded for p in paths)
        selection_info.configure(text=f'{n} / {len(paths)} vues incluses · double-clic pour exclure ou réinclure.')
    def toggle_ref():
        if busy or not tree.selection(): return
        name=tree.selection()[0]
        if name in excluded: excluded.remove(name)
        else: excluded.add(name)
        json_write(exclusion_path,sorted(excluded))
        refresh_refs()
    tree.bind('<Double-1>',lambda _e:toggle_ref())
    tree.bind('<<TreeviewSelect>>',lambda _e:show_photo())
    photo_combo.bind('<<ComboboxSelected>>',lambda _e:show_photo())
    def selected_dataset():
        # Prefer the dataset belonging to B, otherwise A; current selections do not
        # relabel a historical dataset.
        for v,_ in reversed(choices):
            rec=run_map.get(v.get(),{})
            if rec.get('dataset'): return rec
        return None
    def show_photo():
        nonlocal photo_token
        sel=tree.selection()
        if not sel: return
        photo_token+=1; token=photo_token
        name=sel[0]; p=refs/name
        mode=photo_mode.get()
        if mode!=modes[0]:
            rec=selected_dataset()
            if not rec: display(photo_canvas,message='Choisir un nouvel essai en A ou B pour ses diagnostics.'); return
            index=next((i for i,x in enumerate(rec['records']) if x['name']==name and p.is_file() and x['sha256']==sha(p)),None)
            if index is None: display(photo_canvas,message='Cette photographie ne fait pas partie de cet essai.'); return
            suffix=dict(zip(modes[1:],('crop','seg','normals','uv','landmarks')))[mode]
            p=runs/'datasets'/rec['dataset']/'diagnostics'/f'{index:05d}-{suffix}.png'
        if not p.is_file(): display(photo_canvas,message='Diagnostic non disponible pour cette vue.'); return
        display(photo_canvas,message='Chargement…')
        width=max(1,photo_canvas.winfo_width()); height=max(1,photo_canvas.winfo_height())
        def worker():
            try:
                with tempfile.TemporaryDirectory(dir=root) as tmp:
                    target=Path(tmp)/'photo.png'
                    stream([str(python),'-c','from PIL import Image,ImageOps; import sys; im=ImageOps.exif_transpose(Image.open(sys.argv[1])).convert("RGB"); im.thumbnail((int(sys.argv[3]),int(sys.argv[4]))); im.save(sys.argv[2])',str(p),str(target),str(max(width,768)),str(max(height,768))],log_output=False)
                    events.put(('photo',(token,base64.b64encode(target.read_bytes()).decode())))
            except Exception as exc: events.put(('photo_error',(token,str(exc))))
        threading.Thread(target=worker,daemon=True).start()
    def refresh_runs(result=None):
        run_map.clear()
        run_map.update({'Lara originale':{'kind':'lara'},'FLAME 256 — historique':{'kind':'legacy','folder':'tracking'},
                        'FLAME 512 — historique':{'kind':'legacy','folder':'tracking-512'}})
        for manifest in sorted(runs.glob('*/manifest.json'),reverse=True):
            try:
                rec=json.loads(manifest.read_text(encoding='utf-8'))
                if rec.get('status')!='done' or not (manifest.parent/'canonical.obj').is_file(): continue
                label=f"{rec['id']} · {rec['settings']['size']}px · {len(rec['records'])} vues"
                if rec.get('experiment_type')=='research': label='Contrôle chercheurs · '+rec['id']
                run_map[label]={**rec,'kind':'run','mesh':manifest.parent/'canonical.obj'}
                if result==rec['id']: choices[1][0].set(label)
            except (OSError,ValueError,KeyError): continue
        for v,c in choices:
            c.configure(values=list(run_map))
            if v.get() not in run_map: v.set('Lara originale')
    def request_mesh():
        nonlocal mesh_pending
        if mesh_pending is not None: win.after_cancel(mesh_pending)
        mesh_pending=win.after(230,render_meshes)
    render_in_flight=False
    render_again=False
    def render_meshes():
        nonlocal mesh_token,mesh_pending,render_in_flight,render_again
        mesh_pending=None
        if render_in_flight: render_again=True; return
        mesh_token+=1; token=mesh_token
        render_in_flight=True; render_again=False
        selections=[(v.get(),run_map.get(v.get()),max(1,c.winfo_width()),max(1,c.winfo_height())) for (v,_),c in zip(choices,canvases)]
        yaw=angle.get()
        def worker():
            for i,(name,rec,w,h) in enumerate(selections):
                try:
                    if not rec: raise RuntimeError('Résultat inconnu')
                    if min(w,h)<10: continue
                    with tempfile.TemporaryDirectory(dir=root) as tmp:
                        out=Path(tmp)/'mesh.png'
                        if rec['kind']=='lara':
                            if not (source/'Lara20.bin').is_file(): raise RuntimeError('Atelier social absent')
                            cmd='--mesh'; mesh=source
                        else:
                            cmd='--flame-mesh'
                            if rec['kind']=='legacy':
                                cache=root/'legacy-preview'; cache.mkdir(exist_ok=True)
                                mesh=cache/(rec['folder']+'.obj')
                                if not mesh.is_file(): stream(WSL,legacy_export(rec['folder'],mesh),log_output=False)
                            else: mesh=rec['mesh']
                        stream([str(python),str(tool),cmd,str(mesh),str(out),str(yaw),str(w),str(h)],log_output=False)
                        events.put(('mesh',(token,i,base64.b64encode(out.read_bytes()).decode())))
                except Exception as exc: events.put(('mesh_error',(token,i,str(exc))))
            events.put(('render_done',None))
        threading.Thread(target=worker,daemon=True).start()
        show_photo()
    def show_research(run_id):
        dst=runs/run_id
        for c,name in zip(research_canvases,('expected.png','reproduced.png')):
            p=dst/name
            display(c,base64.b64encode(p.read_bytes()).decode() if p.is_file() else None,
                    message='Image non disponible — voir le journal.')
        research_label.configure(text=run_id+' · contrôle visuel, non encore validé')
        notebook.select(research_tab)
    def audit_runs():
        nonlocal last_run_id,auto_export
        if busy: return
        run_id='audit-'+time.strftime('%Y%m%d-%H%M%S')+'-'+os.urandom(3).hex()
        dst=runs/run_id; dst.mkdir()
        last_run_id=run_id; auto_export=True
        def worker():
            stream(WSL,BASE+'audit_dir='+shlex.quote(linux_path(dst))+'\nruns='+shlex.quote(linux_path(runs))+'\n'+AUDIT)
            report=json.loads((dst/'audit.json').read_text())
            return ('audit',run_id,len(report['runs']),len(report['errors']))
        job('Diagnostic sans reconstruction',worker)
    def research():
        nonlocal last_run_id,auto_export
        if busy: return
        pending=recoverable_research(runs)
        if pending:
            dst,manifest=pending
            run_id=manifest['id']
            last_run_id=run_id; auto_export=True
            append('=== RÉCUPÉRATION DU CONTRÔLE : '+run_id+' — aucun recalcul GPU ===')
            def repair_worker():
                prior=dst/'journal.txt'
                if prior.is_file() and not (dst/'journal-calcul.txt').is_file():
                    shutil.copy2(prior,dst/'journal-calcul.txt')
                try:
                    stream(WSL,research_recovery_script(run_id,dst))
                    manifest['postprocess_recovered_from']=manifest.pop('error',None)
                    research_finalize_manifest(dst,manifest)
                    return ('research',run_id)
                except Exception as exc:
                    manifest.update(status='failed',error=str(exc)); json_write(dst/'manifest.json',manifest); raise
                finally: events.put(('save_log',dst/'journal.txt'))
            job('Récupération du résultat existant',repair_worker)
            return
        run_id='research-'+time.strftime('%Y%m%d-%H%M%S')+'-'+os.urandom(3).hex()
        last_run_id=run_id; auto_export=True
        dst=runs/run_id; dst.mkdir()
        manifest={'id':run_id,'experiment_type':'research','status':'running',
                  'settings':{'size':256},'records':[], 'upstream_commit':RESEARCH_COMMIT,
                  'published_command':'python scripts/track.py '+RESEARCH_ARGS,
                  'notes':'README repeats iters; config-effective.yaml is authoritative. MICA skipped because ignore_mica=True. Existing neutral-init and checkpoint compatibility adaptations only.'}
        json_write(dst/'manifest.json',manifest)
        append('=== CONTRÔLE CHERCHEURS : '+run_id+' ===')
        def worker():
            try:
                stream(WSL,research_script(run_id,dst))
                research_finalize_manifest(dst,manifest)
                return ('research',run_id)
            except Exception as exc:
                manifest.update(status='failed',error=str(exc)); json_write(dst/'manifest.json',manifest); raise
            finally: events.put(('save_log',dst/'journal.txt'))
        job('Contrôle chercheurs',worker)
    def export_zip(run_id=None):
        nonlocal exporting
        if busy or exporting: return
        selected=run_map.get(choices[1][0].get(),{})
        run_id=run_id or selected.get('id') or last_run_id
        dst=runs/run_id if run_id else None
        directory=root/'exports'; directory.mkdir(exist_ok=True)
        target=directory/('VISAGE-'+(run_id or 'journal')+'-'+time.strftime('%Y%m%d-%H%M%S')+'-'+os.urandom(2).hex()+'.zip')
        journal='\n'.join(log_lines)
        win.deiconify(); win.lift(); win.update_idletasks()
        import ctypes
        hwnd=ctypes.windll.user32.GetAncestor(win.winfo_id(),2) or win.winfo_id()
        exporting=True; set_busy(True)
        # Keep the terminal state visible in the captured window.
        def worker():
            errors=[]
            try:
                with tempfile.TemporaryDirectory(dir=root) as tmp:
                    td=Path(tmp); capture=td/'capture.png'
                    shot="""from PIL import ImageGrab
import ctypes,sys
from ctypes import wintypes
hwnd=int(sys.argv[1])
try:
    im=ImageGrab.grab(window=hwnd)
except (TypeError,OSError):
    rect=wintypes.RECT()
    if not ctypes.windll.user32.GetWindowRect(hwnd,ctypes.byref(rect)): raise OSError('Window rectangle unavailable')
    im=ImageGrab.grab(bbox=(rect.left,rect.top,rect.right,rect.bottom),all_screens=True)
im.save(sys.argv[2])
"""
                    try: stream([str(python),'-c',shot,str(hwnd),str(capture)],log_output=False)
                    except Exception as exc: errors.append('Capture : '+str(exc))
                    if dst and (dst/'canonical.obj').is_file():
                        for name,yaw in [('face',0),('profil',-90),('trois-quarts',-45),('profil-droit',90)]:
                            try:
                                stream([str(python),str(tool),'--flame-mesh',str(dst/'canonical.obj'),str(td/('mesh-'+name+'.png')),str(yaw),'512','512'],log_output=False)
                            except Exception as exc: errors.append('Rendu '+name+' : '+str(exc))
                    make_report_zip(target,dst,capture,journal+'\n'+'\n'.join(errors),td)
                events.put(('export_done',(target,errors)))
            except Exception as exc: events.put(('export_error',str(exc)))
        win.after(250,lambda:threading.Thread(target=worker,daemon=True).start())

    def launch(manual=False):
        nonlocal last_run_id,auto_export
        if busy: return
        last_run_id=None; auto_export=False
        files=[p for p in paths if p.name not in excluded]
        if not files:
            color_state('AUCUN PORTRAIT','Importer ou inclure une vue du visage.','#fff1cc','#6b4710'); return
        try: cfg=settings_from({k:v.get() for k,v in vars.items()},len(files)) if manual else {'size':256,'recipe':'published','crop':'individual'}
        except Exception as exc:
            color_state('À CORRIGER',str(exc),'#fce7e7','#8a2020'); notebook.select(settings_tab); return
        auto_export=not manual
        append('Vues incluses : '+', '.join(p.name for p in files))
        def worker():
            if not python.is_file(): raise RuntimeError('Runtime Python Visage absent : '+str(python))
            stage('Préparation du jeu de photographies')
            key,records=make_dataset(files)
            dataset=runs/'datasets'/key
            inp=dataset/'input'; inp.mkdir(parents=True,exist_ok=True)
            for i,p in enumerate(files):
                out=inp/f'{i:05d}.png'
                if not out.is_file():
                    tmp=out.with_suffix('.tmp.png')
                    stream([str(python),'-c','from PIL import Image,ImageOps; import sys; ImageOps.exif_transpose(Image.open(sys.argv[1])).convert("RGB").save(sys.argv[2])',str(p),str(tmp)])
                    tmp.replace(out)
                if sha(p)!=records[i]['sha256']: raise RuntimeError('La référence a changé pendant la préparation : '+p.name)
            run_id=time.strftime('%Y%m%d-%H%M%S')+'-'+os.urandom(3).hex()
            dst=runs/run_id; dst.mkdir()
            events.put(('run_started',run_id))
            manifest={'id':run_id,'dataset':key,'records':records,'settings':cfg,'status':'running','upstream_config':UPSTREAM}
            json_write(dst/'manifest.json',manifest)
            def assign(k,v): return k+'='+shlex.quote(str(v))+'\n'
            script=BASE+assign('dataset',key)+assign('run_id',run_id)+assign('input_dir',linux_path(inp))+assign('export_dir',linux_path(dataset))+assign('result_dir',linux_path(dst))+assign('count',len(files))+PIPELINE
            if manual:
                script+='\n'+tracking_command(cfg)+'\n'+EXPORT
            else:
                manifest['command']=RESEARCH_ARGS.replace('example_multi_images','input')
                json_write(dst/'manifest.json',manifest)
                script+='\ntest "$(git rev-parse HEAD)" = '+RESEARCH_COMMIT+' || { echo "OASIS_ERROR|Version Pixel3DMM différente du contrôle"; exit 1; }\n'
                script+='git diff --exit-code HEAD -- configs/tracking.yaml scripts/track.py\n'
                script+=published_tracking('input')
            try:
                stream(WSL,script)
                if not (dst/'canonical.obj').is_file(): raise RuntimeError('Export canonique absent')
                manifest['status']='done'; json_write(dst/'manifest.json',manifest)
            except Exception as exc:
                manifest.update(status='failed',error=str(exc)); json_write(dst/'manifest.json',manifest); raise
            finally:
                events.put(('save_log',dst/'journal.txt'))
                if not manual and (dataset/'diagnostics').is_dir():
                    shutil.copytree(dataset/'diagnostics',dst/'diagnostics',dirs_exist_ok=True)
            return ('run',run_id)
        job('Reconstruction',worker)
    def tick():
        nonlocal stage_text,render_in_flight,render_again,last_run_id,auto_export,exporting,pending_report
        if closed: return
        while not events.empty():
            k,v=events.get()
            if k=='log': append(v)
            elif k=='stage':
                stage_text=v; append('=== '+v+' ===')
                if busy: state.configure(text='EN COURS — '+v); detail.configure(text='Attendre…')
            elif k=='progress_text':
                if busy: detail.configure(text=v)
            elif k=='run_started': last_run_id=v
            elif k=='export_done':
                exporting=False; set_busy(False)
                path,errors=v
                append('ZIP : '+str(path))
                if errors: append('ZIP incomplet : '+'; '.join(errors))
                detail.configure(text=('ZIP prêt (preuves partielles) : ' if errors else 'ZIP prêt à transmettre : ')+path.name)
                try: subprocess.Popen(['explorer.exe','/select,'+str(path)])
                except OSError as exc: append('Ouverture dossier ZIP : '+str(exc))
                win.bell()
            elif k=='export_error':
                exporting=False; set_busy(False); append('ÉCHEC ZIP : '+v)
                detail.configure(text='ZIP non créé : '+v); win.bell()
            elif k=='job_done':
                progress.stop(); set_busy(False)
                if v[0]=='audit':
                    auto_export=False
                    msg=f'{v[2]} meshes analysés · {v[3]} erreurs. Préparation du ZIP.'
                    color_state('DIAGNOSTIC TERMINÉ' if v[2] else 'AUCUN MESH COMPARABLE',msg,'#e3eef4','#173a51')
                    append(msg); notebook.select(logs_tab); export_zip(v[1]); continue
                if v[0]=='run':
                    refresh_runs(v[1]); notebook.select(compare); request_mesh()
                    msg='Mesh canonique vérifié. Nouvel essai sélectionné en B.'
                elif v[0]=='research':
                    refresh_runs(v[1]); show_research(v[1]); request_mesh()
                    msg='Contrôle exécuté. Comparaison visuelle à valider. ZIP automatique en préparation.'
                else: refresh_refs(); msg=v[1]
                color_state('TERMINÉ ✓',msg,'#dff1e6','#1b623a')
                append('TERMINÉ : '+msg); win.bell()
                if auto_export and v[0] in ('research','run'):
                    auto_export=False
                    if v[0]=='run':
                        pending_report=v[1]; set_busy(True); stage_text='Rendu du portrait pour le ZIP'
                    else: export_zip(v[1])
            elif k=='job_error':
                progress.stop(); set_busy(False); refresh_refs()
                color_state('ÉCHEC — action requise',v,'#fce7e7','#8a2020')
                append('ERREUR : '+v); win.bell()
                if auto_export:
                    auto_export=False; notebook.select(logs_tab); export_zip(last_run_id)
            elif k=='save_log':
                try: v.write_text('\n'.join(log_lines),encoding='utf-8')
                except OSError as exc: append('Journal non sauvegardé : '+str(exc))
            elif k=='photo':
                if v[0]==photo_token: display(photo_canvas,v[1])
            elif k=='photo_error':
                if v[0]==photo_token: display(photo_canvas,message=v[1])
            elif k=='mesh':
                if v[0]==mesh_token: display(canvases[v[1]],v[2])
            elif k=='mesh_error':
                if v[0]==mesh_token: display(canvases[v[1]],message=v[2])
            elif k=='render_done':
                render_in_flight=False
                if render_again: render_again=False; request_mesh()
                elif pending_report and mesh_pending is None:
                    report=pending_report; pending_report=None; set_busy(False)
                    color_state('TERMINÉ ✓','Portrait en B. Préparation du ZIP.','#dff1e6','#1b623a')
                    export_zip(report)
        if busy and not exporting:
            elapsed=int(time.monotonic()-started)
            state.configure(text=f'EN COURS — {stage_text} · {elapsed//60}:{elapsed%60:02d}')
        win.after(100,tick)
    def close():
        nonlocal closed
        if busy:
            detail.configure(text='Attendre la fin du calcul avant de fermer cette fenêtre.')
            win.bell(); return
        closed=True
        sc.unbind_all('<MouseWheel>')
        win.destroy()
    win.protocol('WM_DELETE_WINDOW',close)
    refresh_runs(); refresh_refs()
    win.after(200,request_mesh)
    tick()
    # Repair a complete GPU result with failed presentation automatically.
    if recoverable_research(runs):
        win.after(300,research)
    # Research control never depends on the optional OASIS photo pack.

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

