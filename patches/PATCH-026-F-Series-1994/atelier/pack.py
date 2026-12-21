"""Crée l'archive commune depuis les trois sorties de build.py."""
from pathlib import Path
import tarfile,hashlib,json,sys,lzma
src=Path(sys.argv[1])
dest=Path(__file__).resolve().parents[1]
models=['F190','F256','FT154']
manifest={'version':1,'files':{},'variants':{},'volumes':[]}
archive=src/'FSeries.tar.xz'
with lzma.open(archive,'wb',filters=[{'id':lzma.FILTER_LZMA2,'preset':5,'dict_size':64<<20}]) as compressed:
    with tarfile.open(fileobj=compressed,mode='w|') as tar:
        for suffix in ('-rig.json','.glb','.blend'):
            for name in models:
                file=src/(name+suffix)
                manifest['files'][file.name]=hashlib.sha256(file.read_bytes()).hexdigest()
                tar.add(file,arcname=file.name,recursive=False)
                if suffix=='-rig.json':
                    d=json.loads(file.read_bytes())
                    manifest['variants'][name]={k:d[k] for k in ('stats','checks','wheelbase_mm','behind_axle_mm','rear_axle_y_mm','tyre_radius_mm','section_mm','dual_pitch_mm')}
manifest['sha256']=hashlib.sha256(archive.read_bytes()).hexdigest()
with archive.open('rb') as stream:
    while chunk:=stream.read(int(sys.argv[2]) if len(sys.argv)>2 else 2400000):
        part=archive.name+'.%02d'%len(manifest['volumes'])
        (dest/part).write_bytes(chunk)
        manifest['volumes'].append(part)
(dest/'archive.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
