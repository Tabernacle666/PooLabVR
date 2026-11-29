"""Convert opt-in OASIS QPC observations to a local trace and compact text."""
import json
import math
import re
import sys
from collections import Counter, defaultdict
from datetime import datetime, timezone
from pathlib import Path

ROW = re.compile(r"^qpc=(\d+) tid=(\d+) (.*)$")
CPU = re.compile(r"^rtx_cpu_span name=(\S+) xr=(\d+) begin_qpc=(\d+) end_qpc=(\d+)$")
GPU = re.compile(r"^rtx_gpu_batch queue=(\w+) frame=(\d+) xr=(\d+) batch=(\d+) begin_qpc_ms=([\d.]+) end_qpc_ms=([\d.]+) name=(.*)$")
ANCHOR = re.compile(r"^rtx_anchor qpc_mid=(\d+) frequency=(\d+) utc_filetime=(\d+) bracket_ticks=(\d+)$")

def main(path):
    rows = []
    lost = None
    anchor = None
    malformed = 0
    with path.open(encoding="utf-8", errors="replace") as handle:
        for line in handle:
            line = line.rstrip("\r\n")
            if line.startswith("rtx_timeline_lost="):
                lost = int(line.split("=", 1)[1])
                continue
            m = ROW.fullmatch(line)
            if not m:
                malformed += 1
                continue
            qpc, tid, body = int(m[1]), int(m[2]), m[3]
            if body.startswith("rtx_anchor "):
                a = ANCHOR.fullmatch(body)
                if a:
                    anchor = tuple(map(int, a.groups()))
            rows.append((qpc, tid, body))
    if anchor is None or anchor[1] <= 0:
        raise RuntimeError("Missing QPC/UTC anchor; no invented timestamps")
    origin, freq, filetime, bracket = anchor
    utc = datetime.fromtimestamp((filetime-116444736000000000)/1e7, tz=timezone.utc)
    to_us = lambda tick: (tick-origin)*1e6/freq
    gpu_us = lambda ms: (ms-origin*1000.0/freq)*1000.0
    trace = []
    counts = Counter()
    intervals = defaultdict(list)
    markers = []
    queue_ids = {"copy": 1, "compute": 2, "direct": 3}
    for qpc, tid, body in rows:
        t = to_us(qpc)
        cpu = CPU.fullmatch(body)
        gpu = GPU.fullmatch(body)
        if cpu:
            label, frame, start, end = cpu.groups()
            a, b = to_us(int(start)), to_us(int(end))
            pid, track = 1, tid
            cat = "CPU"
            args = {"xr": int(frame)}
        elif gpu:
            queue, frame, xr, batch, start, end, label = gpu.groups()
            if queue not in queue_ids:
                malformed += 1
                continue
            a, b = gpu_us(float(start)), gpu_us(float(end))
            pid, track = 2, queue_ids[queue]
            cat = "GPU." + queue
            label = label or "batch " + batch
            args = {"frame": int(frame), "xr": int(xr), "batch": int(batch)}
        else:
            if body.startswith(("rtx_cpu_span ", "rtx_gpu_batch ")):
                malformed += 1
                continue
            trace.append(dict(name=body, cat="marker", ph="i", s="t", ts=t, pid=1, tid=tid))
            if body.startswith(("etape=", "mg2_phase=", "lod_extent_prepare=", "cache_cpu ", "startup_checkpoint=", "lod_block=", "lod_segment ", "rtx_benchmark_", "lod_result=", "prism_result=", "resultat=", "rtx_stop_request ", "blocage_ms=", "erreur=")):
                markers.append((t/1e6, tid, body))
            continue
        if not (math.isfinite(a) and math.isfinite(b) and b >= a):
            malformed += 1
            continue
        trace.append(dict(name=label, cat=cat, ph="X", ts=a, dur=b-a, pid=pid, tid=track, args=args))
        counts[cat] += 1
        # Per-category union, never sum overlaps as wall time.
        intervals[cat].append((a/1e6, b/1e6))
    for pid, label in [(1,"OASIS CPU / observed events"),(2,"DX12 calibrated GPU batches")]:
        trace.append(dict(name="process_name",ph="M",pid=pid,tid=0,args={"name":label}))
    for queue, track in queue_ids.items():
        trace.append(dict(name="thread_name",ph="M",pid=2,tid=track,args={"name":queue}))
    target = path.with_name("timeline.trace.json")
    target.write_text(json.dumps({"traceEvents": trace}, ensure_ascii=True, separators=(",",":")),encoding="utf-8")
    print("OASIS RTX timeline; seconds relative to QPC/UTC anchor")
    print(f"anchor_utc={utc.isoformat()} qpc_frequency={freq} anchor_bracket_us={bracket*1e6/freq:.3f}")
    print(f"records={len(rows)} lost={lost if lost is not None else 'unknown'} malformed={malformed}")
    print("raw_and_trace_local=rtx/timeline.log,rtx/timeline.trace.json")
    print("span_counts=" + json.dumps(counts,sort_keys=True))
    print("markers: seconds|thread|event (CPU observation)")
    for sec, tid, body in sorted(markers):
        print(f"{sec:.6f}|{tid}|{body}")
    print("union_of_measured_spans_per_second: category|second|seconds (not hardware busy)")
    for category, spans in sorted(intervals.items()):
        merged = []
        for a, b in sorted(spans):
            if merged and a <= merged[-1][1]:
                merged[-1] = (merged[-1][0],max(b,merged[-1][1]))
            else:
                merged.append((a,b))
        bins = defaultdict(float)
        for a,b in merged:
            for s in range(math.floor(a),math.floor(b)+1):
                bins[s] += max(0,min(b,s+1)-max(a,s))
        for s,v in sorted(bins.items()):
            if v > 0:
                print(f"{category}|{s}|{v:.6f}")
    # A clean export is not proof that all GPU work was instrumented.
    marker_set = {body for _, _, body in markers}
    benchmark_complete = ("rtx_benchmark_start" in marker_set and
                          "rtx_benchmark_end" in marker_set and
                          bool(marker_set & {"lod_result=complete", "prism_result=complete"}))
    print("benchmark_boundaries_complete=" + str(benchmark_complete).lower())
    print("measured_queues=" + ",".join(q for q in queue_ids if counts["GPU."+q]))
    print("last_observation_s=" + f"{max(to_us(q) for q, _, _ in rows)/1e6:.6f}")
    if lost is None or lost or malformed or not counts["CPU"] or not counts["GPU.direct"] or not benchmark_complete:
        print("status=partial")
        return 2
    print("status=exported_no_reported_loss")
    return 0

if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1])))
