"""Read only required runtime archives without changing the sparse worktree/index."""
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import subprocess
import sys
from urllib.parse import quote
from urllib.request import urlopen


def materialize(repo, relative, cache):
    env = dict(os.environ, GIT_NO_LAZY_FETCH='1', GIT_TERMINAL_PROMPT='0')
    def git(*args, check=True):
        return subprocess.run(['git', '-C', str(repo), *args], env=env,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=check)
    revision = git('rev-parse', 'HEAD').stdout.decode('ascii').strip()
    records = {}
    for entry in git('ls-tree', '-r', '-z', revision, '--', relative).stdout.split(b'\0'):
        if not entry:
            continue
        meta, name = entry.split(b'\t', 1)
        mode, kind, oid = meta.decode('ascii').split()
        if kind != 'blob' or mode not in ('100644', '100755'):
            raise ValueError('Unexpected package entry: ' + repr(name))
        records[name.decode('utf-8')] = oid
    if not records:
        raise ValueError('Package not tracked: ' + relative)
    key = hashlib.sha256(json.dumps(records, sort_keys=True).encode()).hexdigest()
    target = cache / 'source' / key / PurePosixPath(relative).name

    def get(name, path):
        oid = records[name]
        def valid(data):
            return hashlib.sha1(b'blob ' + str(len(data)).encode() + b'\0' + data).hexdigest() == oid
        if path.is_file() and valid(path.read_bytes()):
            return
        result = git('cat-file', 'blob', oid, check=False)
        data = result.stdout
        if result.returncode or not valid(data):
            # Public origin, exact revision and path; never accept a different blob.
            url = 'https://raw.githubusercontent.com/Tabernacle666/PooLabVR/' + revision + '/' + quote(name, safe='/')
            with urlopen(url, timeout=60) as response:
                data = response.read()
        if not valid(data):
            raise ValueError('Invalid Git blob: ' + name)
        path.parent.mkdir(parents=True, exist_ok=True)
        temp = path.with_name(path.name + '.' + str(os.getpid()) + '.tmp')
        try:
            temp.write_bytes(data)
            os.replace(temp, path)
        finally:
            temp.unlink(missing_ok=True)

    if relative in records:
        get(relative, target)
    else:
        for name in ('archive.json', 'Reconstituer.py'):
            get(relative + '/' + name, target / name)
        # A book's text recipe is independent of the binary geometry archive.
        # Materialize it at the same pinned revision, including sparse clones.
        catalog_name = 'Library-Catalog.json'
        if relative + '/' + catalog_name in records:
            get(relative + '/' + catalog_name, target / catalog_name)
            catalog = json.loads((target / catalog_name).read_text(encoding='utf-8'))
            recipes = catalog.get('recipes')
            if catalog.get('format') != 'oasis-library-1' or not isinstance(recipes, list) or not recipes or recipes[0] != 'Fables-Print.json':
                raise ValueError('Invalid library catalogue')
            seen = set()
            for recipe in recipes:
                if not isinstance(recipe, str) or not recipe.endswith('-Print.json') or not recipe[:-11] or not all(c.isascii() and (c.isalnum() or c == '-') for c in recipe[:-11]) or recipe in seen:
                    raise ValueError('Invalid library recipe name')
                seen.add(recipe)
                get(relative + '/' + recipe, target / recipe)
        else:
            for recipe in ('Fables-Print.json', 'Perrault-Print.json'):
                if relative + '/' + recipe in records:
                    get(relative + '/' + recipe, target / recipe)
        manifest = json.loads((target / 'archive.json').read_text(encoding='utf-8'))
        names = manifest.get('volumes') or [part['name'] for part in manifest['parts']]
        for name in names:
            if not name or name in ('.', '..') or '/' in name or '\\' in name or ':' in name:
                raise ValueError('Invalid archive volume name: ' + name)
            get(relative + '/' + name, target / name)
    return target


if __name__ == '__main__':
    print(materialize(Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])).resolve())
