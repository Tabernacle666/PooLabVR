"""Restaurer les fichiers Blender et GLB du renard ou du harfang."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
from shutil import copyfileobj
import tarfile
from tempfile import TemporaryDirectory


def extract(source, destination):
    manifest = json.loads((source / 'archive.json').read_text(encoding='utf-8'))
    if destination.exists():
        raise SystemExit(f'Le dossier {destination} existe déjà.')
    destination.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix='faune-', dir=destination.parent) as staging:
        temporary = Path(staging)
        joined = temporary / 'asset.tar.xz'
        digest = sha256()
        with joined.open('wb') as output:
            for part in manifest['volumes']:
                with (source / part).open('rb') as volume:
                    for block in iter(lambda: volume.read(1024 * 1024), b''):
                        digest.update(block)
                        output.write(block)
        if digest.hexdigest() != manifest['sha256']:
            raise SystemExit('Les volumes ne correspondent pas à la somme SHA-256 de l’archive.')
        unpacked = temporary / 'asset'
        unpacked.mkdir()
        with tarfile.open(joined, mode='r:xz') as archive:
            members = archive.getmembers()
            if sorted(m.name for m in members) != sorted(manifest['files']):
                raise SystemExit('Liste des fichiers inattendue dans l’archive.')
            for member in members:
                if not member.isfile() or Path(member.name).name != member.name:
                    raise SystemExit(f'Entrée inattendue dans l’archive : {member.name}')
                target = unpacked / member.name
                with archive.extractfile(member) as entry, target.open('wb') as output:
                    copyfileobj(entry, output)
                if sha256(target.read_bytes()).hexdigest() != manifest['files'][member.name]:
                    raise SystemExit(f'Fichier endommagé : {member.name}')
        unpacked.rename(destination)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('animal', choices=['renard', 'harfang'])
    parser.add_argument('--destination', type=Path, required=True)
    args = parser.parse_args()
    packages = {'renard': 'PATCH-024-renard-roux', 'harfang': 'PATCH-025-harfang-des-neiges'}
    extract(Path(__file__).resolve().parent / packages[args.animal], args.destination.resolve())
    print(args.destination.resolve())
