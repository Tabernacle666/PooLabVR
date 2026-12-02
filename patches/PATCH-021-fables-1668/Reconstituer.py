"""Rebuild the portable GLB without Blender or third-party Python modules."""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
from tempfile import NamedTemporaryFile
import json
import lzma


def assemble(source, destination):
    manifest = json.loads((source / 'archive.json').read_text(encoding='utf-8'))
    destination.mkdir(parents=True, exist_ok=True)
    target = destination / 'Fables-1668.glb'
    unpack = lzma.LZMADecompressor()
    result = sha256()
    work = None
    try:
        with NamedTemporaryFile(dir=destination, suffix='.partial', delete=False) as output:
            work = Path(output.name)
            for part in manifest['parts']:
                data = (source / part['name']).read_bytes()
                if sha256(data).hexdigest() != part['sha256']:
                    raise ValueError('Partie endommagée : ' + part['name'])
                raw = unpack.decompress(data)
                output.write(raw)
                result.update(raw)
            if not unpack.eof or unpack.unused_data or result.hexdigest() != manifest['sha256']:
                raise ValueError('GLB incomplet ou endommagé')
        work.replace(target)
    finally:
        if work:
            work.unlink(missing_ok=True)
    return target


if __name__ == '__main__':
    source = Path(__file__).resolve().parent
    cli = ArgumentParser()
    cli.add_argument('--destination', type=Path,
                     default=source.parent.parent / 'build' / 'revue-assets')
    args = cli.parse_args()
    print(assemble(source, args.destination).resolve())
