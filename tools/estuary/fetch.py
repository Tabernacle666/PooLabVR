"""Reconstitute the exact source ranges offline from the manifest."""

import subprocess
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path


def restore(item):
    path, ranges = item
    path.parent.mkdir(exist_ok=True)
    with path.open("r+b" if path.exists() else "w+b") as f:
        for start, end, digest, url in ranges:
            f.seek(start)
            if sha256(f.read(end - start + 1)).hexdigest() == digest:
                continue
            data = subprocess.check_output(
                ["curl", "-fsSL", "--retry", "3", "--range", f"{start}-{end}", url]
            )
            if len(data) != end - start + 1 or sha256(data).hexdigest() != digest:
                raise ValueError(
                    f"Source changed or incomplete: {path} [{start},{end}]"
                )
            f.seek(start)
            f.write(data)
    return [
        f"{path.stem} {a} {b} True\n" for a, b, _, _ in ranges if path.suffix == ".tif"
    ]


if __name__ == "__main__":
    inputs = defaultdict(list)
    for line in Path("sources.tsv").read_text().splitlines():
        name, a, b, digest, url = line.split("\t")
        inputs[Path(name)].append((int(a), int(b), digest, url))
    with ThreadPoolExecutor(4) as pool:
        logs = list(pool.map(restore, inputs.items()))
    Path("mnt/ranges.log").write_text("".join(line for log in logs for line in log))
