"""Stage only the original F190 GLB from the F-Series manifest."""
from hashlib import sha256
import json
from pathlib import Path
import sys
import tarfile
from tempfile import TemporaryFile


def stage(source, destination):
    manifest = json.loads((source / "archive.json").read_text(encoding="utf-8"))
    digest = sha256()
    with TemporaryFile(dir=destination) as joined:
        for name in manifest["volumes"]:
            with (source / name).open("rb") as part:
                for block in iter(lambda: part.read(1024 * 1024), b""):
                    digest.update(block)
                    joined.write(block)
        if digest.hexdigest() != manifest["sha256"]:
            raise ValueError("F-Series volume checksum mismatch")
        joined.seek(0)
        with tarfile.open(fileobj=joined, mode="r|xz") as archive:
            for item in archive:
                if item.isfile() and item.name in ("F190.glb", "./F190.glb"):
                    model = archive.extractfile(item).read()
                    if sha256(model).hexdigest() != manifest["files"]["F190.glb"]:
                        raise ValueError("F190.glb checksum mismatch")
                    (destination / "F190.glb").write_bytes(model)
                    return
    raise ValueError("F190.glb absent from F-Series archive")


if __name__ == "__main__":
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
