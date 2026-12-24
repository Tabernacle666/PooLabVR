import os
import warnings
import zipfile

import numpy as np
import pyogrio as pg
import shapely as sh

warnings.filterwarnings("ignore", module="pyogrio")


def read(n, layer, bbox=None):
    p = os.path.abspath("nhn/" + n + ".zip")
    path = (
        "/vsizip/"
        + p
        + "/"
        + next(n.split("/")[0] for n in zipfile.ZipFile(p).namelist() if ".gdb/" in n)
    )
    m, _, g, z = pg.raw.read(path, layer=layer, force_2d=True, bbox=bbox, columns=[])
    return sh.from_wkb(g)


if __name__ == "__main__":
    for n in ["0210001", "0210002", "0210003"]:
        t = read(n, "NHN_HD_WATERBODY_2")

        print(n, "areas", np.sort(sh.area(t))[-6:], flush=True)
        np.savez(n, poly=sh.to_wkb(t))
