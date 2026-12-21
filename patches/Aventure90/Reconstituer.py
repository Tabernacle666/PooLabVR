"""Unpack the SWB geometry without installing modeling dependencies."""
from hashlib import sha256
from pathlib import Path
import argparse, io, json, tarfile

parser=argparse.ArgumentParser()
parser.add_argument('--destination',type=Path,required=True)
destination=parser.parse_args().destination
source=Path(__file__).resolve().parent
manifest=json.loads((source/'archive.json').read_text(encoding='utf-8'))
data=b''.join((source/name).read_bytes() for name in manifest['volumes'])
if sha256(data).hexdigest()!=manifest['sha256']:
    raise SystemExit('Aventure 90: archive incomplete')
with tarfile.open(fileobj=io.BytesIO(data),mode='r:xz') as package:
    payload=package.extractfile('Aventure90.glb').read()
    destination.mkdir(parents=True,exist_ok=True)
    (destination/'Aventure90.glb').write_bytes(payload)
