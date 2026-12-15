"""Materialize immutable public-domain illustration sources before print composition."""
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import sys
from urllib.parse import quote
from urllib.request import urlopen

def valid(data, meta):
    return (len(data) == meta["bytes"] and
            hashlib.sha1(b"blob " + str(len(data)).encode("ascii") + b"\0" + data).hexdigest() == meta["blob"])

def stage(recipe, cache, fetch=None):
    book = json.loads(Path(recipe).read_text(encoding="utf-8-sig"))
    art = book.get("illustrations")
    if not art:
        return None
    repository, revision = art["repository"], art["revision"]
    if not re.fullmatch(r"GITenberg/[A-Za-z0-9_.-]+", repository) or not re.fullmatch(r"[a-f0-9]{40}", revision):
        raise ValueError("Invalid illustration source")
    target = Path(cache) / "book-art" / revision
    target.mkdir(parents=True, exist_ok=True)
    for key, meta in art["files"].items():
        remote = PurePosixPath(meta["path"])
        if (not re.fullmatch(r"[A-Za-z0-9_.-]+\.(jpg|jpeg|png)", key, re.I)
                or remote.name != key or remote.is_absolute() or ".." in remote.parts
                or not re.fullmatch(r"[a-f0-9]{40}", meta["blob"]) or meta["bytes"] <= 0):
            raise ValueError("Invalid illustration record: " + key)
        dest = target / key
        if dest.is_file() and valid(dest.read_bytes(), meta):
            continue
        url = "https://raw.githubusercontent.com/" + repository + "/" + revision + "/" + quote(str(remote), safe="/")
        if fetch is None:
            with urlopen(url, timeout=60) as response:
                data = response.read(meta["bytes"] + 1)
        else:
            data = fetch(url)
        if not valid(data, meta):
            raise ValueError("Illustration Git blob mismatch: " + key)
        tmp = dest.with_name(dest.name + "." + str(os.getpid()) + ".tmp")
        try:
            tmp.write_bytes(data)
            os.replace(tmp, dest)
        finally:
            tmp.unlink(missing_ok=True)
    return target.resolve()

if __name__ == "__main__":
    result = stage(sys.argv[1], sys.argv[2])
    if result is not None:
        print(result)
