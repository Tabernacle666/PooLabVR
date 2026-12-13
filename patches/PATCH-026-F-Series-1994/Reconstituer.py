"""Extraire les fichiers du PATCH-026 depuis les volumes du dépôt."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import tarfile
from tempfile import TemporaryDirectory


def extract(destination):
    source = Path(__file__).resolve().parent
    manifest = json.loads((source / "archive.json").read_text(encoding="utf-8"))
    destination = destination.resolve()
    if destination.exists():
        raise SystemExit(f"Le dossier {destination} existe déjà. Choisir un autre --destination.")
    destination.parent.mkdir(parents=True, exist_ok=True)
    digest = sha256()
    with TemporaryDirectory(prefix="FSeries-", dir=destination.parent) as staging:
        temporary = Path(staging)
        joined = temporary / "chassis.tar.xz"
        with joined.open("wb") as archive:
            for part in manifest["volumes"]:
                with (source / part).open("rb") as volume:
                    for block in iter(lambda: volume.read(1024 * 1024), b""):
                        archive.write(block)
                        digest.update(block)
        if digest.hexdigest() != manifest["sha256"]:
            raise SystemExit("L’archive ne correspond pas à la somme SHA-256 publiée.")
        unpacked = temporary / "asset"
        with tarfile.open(joined, mode="r:xz") as archive:
            archive.extractall(unpacked, filter="data")
        unpacked.rename(destination)
    print(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--destination", type=Path, default=Path("FSeries-1994"))
    extract(parser.parse_args().destination)
