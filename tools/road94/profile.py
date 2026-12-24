"""Cook the Quebec profile offline. All distances and elevations in metres."""

import sys
from pathlib import Path
import numpy as np
from scipy import sparse as sp
import clarabel

BRIDGE, TUNNEL, FERRY = 1, 2, 4


def runs(mask):
    return np.flatnonzero(np.diff(mask.astype("i1"), prepend=0, append=0)).reshape(
        -1, 2
    )


def build(route, survey, output):
    with open(survey, "rb") as f:
        n = int(np.fromfile(f, "<u8", 1)[0])
        data = np.fromfile(f, "<f8").reshape(-1, 11)
    nodes, probes = data[:n], data[n:]
    points = np.fromfile(route, "<i4,<i4,<u2,u1,u1,<f4,<f4,<f4", count=n, offset=16)
    s, old, width = nodes[:, :3].T
    x = probes[:, 0]
    flags = points["f3"] & 7
    # X crossings of the routed RRN centreline with other road / rail lines.
    crossings = np.loadtxt(
        Path(__file__).with_name("crossings.csv"), delimiter=",", skiprows=1, dtype=int
    )
    grade_separated = set(zip(crossings[:, 0], crossings[:, 1]))
    over = np.zeros(n, bool)
    for i, j in runs(flags == BRIDGE):
        if (points["f0"][i], points["f1"][i]) in grade_separated:
            over[i:j] = True
    # Two missing inventory entries on the selected modern alignment.
    # MTMD 15705 (Longue-Rive) and Pont du Repos (Wilfrid-Hamel).
    for start, end in [(358970, 359121), (640844, 640946)]:
        i, j = np.searchsorted(s, [start, end])
        if s[i] - start > 5:
            i -= 1
        if s[j] - end > 5:
            j -= 1
        assert not flags[i:j].any()
        flags[i:j] = BRIDGE
    # Carry existing decks to the banks, including the break between
    # the RRN sections of Pont Charles-De Gaulle. No invented crossing.
    index = np.searchsorted(s, x, side="right") - 1
    wet = probes[:, 8:].max(1) > -1e5
    for l, r in runs(wet):
        i, j = index[l], index[r - 1] + 1
        if np.any(flags[i:j] == FERRY):
            continue
        if not np.any(flags[i:j] == BRIDGE):
            raise ValueError(("unmapped water", x[l], x[r - 1]))
        if np.any(flags[i:j] == TUNNEL):
            raise ValueError("tunnel in river")
        flags[i:j] = BRIDGE
    for i, j in runs(flags == BRIDGE):
        while i > 0 and max(nodes[i, 8:]) > -1e5 and not flags[i - 1]:
            i -= 1
            flags[i] = BRIDGE
        while j < n - 1 and max(nodes[j, 8:]) > -1e5 and not flags[j]:
            flags[j] = BRIDGE
            j += 1

    # Both adjacent spans own their shared end vertex.
    def owners(mask):
        return mask | np.r_[False, mask[:-1]]

    bridge = owners(flags == BRIDGE)
    bore = owners(flags == TUNNEL)
    ferry = owners(flags == FERRY)
    road = nodes[:, 3].copy()
    lo = np.full(n, -np.inf)
    hi = np.full(n, np.inf)
    # Clear the lowest part of the actual end slabs and the water surface.
    # The road rises over the obstacle. The substrate is never excavated
    # to manufacture clearance. Rail / road crossings retain the 5 m gauge.
    clearance = np.full(n, 1.8)
    for i, j in runs(flags == BRIDGE):
        if over[i:j].any():
            clearance[i : j + 1] = 5.0
    high = nodes[:, 3:6].max(1)
    lo[bridge] = np.maximum(high + clearance, nodes[:, 8:].max(1) + 1.8)[bridge]
    hi[bore] = nodes[bore, 3:6].min(1) - 8.65
    # Secure each chord against interior transverse samples, even where
    # neither of the original route knots actually sits above the water.
    sel = flags[index] == BRIDGE
    idx = index[sel]
    inside = probes[sel]
    required = np.maximum(
        inside[:, 3:6].max(1) + np.minimum(clearance[idx], clearance[idx + 1]),
        inside[:, 8:].max(1) + 1.8,
    )
    for k in (idx, idx + 1):
        np.maximum.at(lo, k, required)
    sel = flags[index] == TUNNEL
    idx = index[sel]
    for k in (idx, idx + 1):
        np.minimum.at(hi, k, probes[sel, 3:6].min(1) - 8.65)
    road[bridge] = lo[bridge]
    road[bore] = hi[bore]
    for i, j in runs(flags == FERRY):
        # Preserve the existing crossing and bring the slipways to its level.
        water = probes[flags[index] == FERRY, 8]
        water = water[water > -1e5]
        road[i : j + 1] = np.median(water) + 0.5
        lo[i : j + 1] = road[i : j + 1] - 0.1
        hi[i : j + 1] = road[i : j + 1] + 0.1
    # Do not alter the outgoing slope or the part west of Montreal.
    lo[-2:] = old[-2:] - 0.0001
    hi[-2:] = old[-2:] + 0.0001
    ds = np.diff(s)
    station_weight = np.r_[ds[0], (ds[1:] + ds[:-1]) * 0.5, ds[-1]]
    slope = sp.diags([-1 / ds, 1 / ds], [0, 1], shape=(n - 1, n), format="csr")
    # 6% road grade and the previously selected 80 km/h vertical curves
    # K=36 crest, K=32 sag. Use the actual spacing, including short edges.
    rise = slope[1:] - slope[:-1]
    step = station_weight[1:-1]
    eye = sp.eye(n, format="csr")
    A = sp.vstack(
        [slope, -slope, rise, -rise, eye[np.isfinite(hi)], -eye[np.isfinite(lo)]],
        format="csc",
    )
    b = np.r_[
        np.full(2 * (n - 1), 0.06),
        step / 3200.0,
        step / 3600.0,
        hi[np.isfinite(hi)],
        -lo[np.isfinite(lo)],
    ]
    settings = clarabel.DefaultSettings()
    settings.verbose = False
    settings.max_threads = 1
    settings.tol_feas = 1.0e-10
    settings.tol_gap_rel = 1.0e-9
    weights = station_weight / 20.0
    solver = clarabel.DefaultSolver(
        sp.diags(weights, format="csc"),
        -weights * road,
        A,
        b,
        [clarabel.NonnegativeConeT(len(b))],
        settings,
    )
    result = solver.solve()
    print(result.status, result.iterations, flush=True)
    if result.status not in (
        clarabel.SolverStatus.Solved,
        clarabel.SolverStatus.AlmostSolved,
    ):
        raise ValueError(result.status)
    height = np.array(result.x)
    if not np.isfinite(height).all() or (A @ height - b).max() > 1e-6:
        raise ValueError(("grade infeasible", (A @ height - b).max()))
    print(
        "max slope",
        max(abs(slope @ height)),
        "spans",
        len(runs(flags == BRIDGE)),
        len(runs(flags == TUNNEL)),
        "max excavation/fill",
        min(height - road),
        max(height - road),
    )
    # The source position and structure tag are checked by the runtime.
    out = np.zeros(n, dtype="<i4,<i4,u1,u1,<u2,<f8,<f4,<f4,<f4,<f4,<f4,<f4")
    for k, v in enumerate(
        [
            points["f0"],
            points["f1"],
            points["f3"],
            flags,
            points["f2"],
            height,
            nodes[:, 3],
            nodes[:, 6],
            nodes[:, 7],
            nodes[:, 4],
            nodes[:, 5],
            width,
        ]
    ):
        out["f" + str(k)] = v
    with open(output, "wb") as f:
        f.write(b"OASQCR02")
        np.array([n], "<u4").tofile(f)
        out.tofile(f)
        # Preserve channels narrower than a road edge and the natural roof.
        sections = probes[np.isin(flags[index], [BRIDGE, TUNNEL])]
        sections[:, [0, 3, 4, 5]].astype("<f4").tofile(f)


if __name__ == "__main__":
    build(*sys.argv[1:])
