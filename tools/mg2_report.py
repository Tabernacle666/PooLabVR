"""Analyse hors ligne des journaux MG2, ou capture locale de beta sun."""
import argparse
from collections import Counter, defaultdict
from datetime import datetime
import json
from math import ceil, isfinite
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess

ROOT = Path(__file__).resolve().parents[1]
LOCAL = ROOT / ".oasis-local"
LATEST = LOCAL / "mg2-latest.log"
MEASURES = {
    "continent": "generationAgeMs scheduleIntervalMs preGpuMs editsMs selectionMs preparationMs blasMs ptlasMs primaryMs poseToDrawMs classified clasBytes newClas newBlas requiredReadback diagnosticBytes upload",
    "campus": "generationAgeMs scheduleIntervalMs submitToSelectionMs selectionMs preparationMs clasMs blasMs publishMs newClas newBlas variants clusters requiredReadback diagnosticBytes upload vram",
    "vr": "gpuFrameMs gpuImageMs vram",
    "use": "poseToSubmitMs views dxr",
    "publication": "mg2_generation_age_ms mg2_pack_worker_ms mg2_select_worker_ms mg2_clas_gpu_ms mg2_blas_gpu_ms",
    "schedule": "interval_ms",
    "gpu_selection": "worker_gpu_roundtrip_ms readback_bytes",
}
LEGACY = {"publication", "schedule", "gpu_selection"}
CHANNELS = ("eye0.leaf", "eye0.grass", "eye1.leaf", "eye1.grass")


def distribution(samples):
    values = sorted(samples)
    return dict(n=len(values), median=statistics.median(values),
                p95=values[ceil(.95 * len(values)) - 1], max=values[-1])


def summarize(lines):
    data = defaultdict(list)
    paths = Counter()
    alerts = Counter()
    progress = defaultdict(list)
    context = []
    phases = []
    last = {}
    records = Counter()
    for line in lines:
        match = re.search(r'\bmg2_(\w+)\s+', line)
        if not match:
            continue
        name = match[1]
        fields = dict(re.findall(r'(\w+)=([^\s]+)', line[match.end():]))
        records[name] += 1
        if name in ("device", "graph", "backend", "admission", "walk", "retry"):
            context.append(line[match.start():].strip())
        if name == "walk":
            phases.append(fields.get("phase"))
        if name == "retry":
            alerts["reprise après échec d'admission"] += 1
        if name == "journal" and fields.get("lost") != "0":
            alerts["lignes perdues"] += int(fields.get("lost", 1))
        if name in ("continent", "campus", "progress"):
            if fields.get("requiredReadback") != "0":
                alerts["lecture obligatoire non exclue"] += 1
            if name == "progress":
                if fields.get("diagnosticBytes") != "0":
                    alerts["diagnostic actif pendant le témoin"] += 1
                progress[fields["scene"]].append(int(fields["completed"]))
                continue
            if fields.get("failure") != "0":
                alerts[name + " erreur GPU"] += 1
            expected = {"compute": "1", "graph": "2"}.get(fields.get("path"))
            if not expected or fields.get("executed") != expected:
                alerts[name + " marqueur GPU absent ou incohérent"] += 1
            else:
                paths[name + "." + fields["path"]] += 1
        if name == "continent":
            for key in ("local", "pending"):
                for label, value in zip(CHANNELS, fields.get(key, "").split(",")):
                    data[label + "." + key].append(int(value))
        if name == "detail":
            value = float(fields["poseToDetailMs"])
            if isfinite(value) and value >= 0:
                data["eye" + fields["eye"] + "." + fields["type"] + ".poseToDetailMs"].append(value)
            else:
                alerts["horloges non calibrées"] += 1
        if name in ("publication", "schedule"):
            token = fields.get("requests" if name == "schedule" else "publications")
            if token is not None and token in ("0", last.get(name)):
                continue
            last[name] = token
        for key in MEASURES.get(name, "").split():
            if key not in fields:
                continue
            value = float(fields[key])
            if isfinite(value) and value >= 0 and (value or key not in ("interval_ms", "scheduleIntervalMs")):
                data[name + "." + key].append(value)
    if paths or progress:
        data = {k: v for k, v in data.items() if k.split(".")[0] not in LEGACY}
        if not records["journal"]:
            alerts["journal incomplet"] += 1
    if records["continent"]:
        for label in CHANNELS:
            if not data.get(label + ".poseToDetailMs"):
                alerts[label + " aucune transition complète"] += 1
    if phases and phases != ["orient", "walk", "stop", "resume", "free"]:
        alerts["marche incomplète"] += 1
    if not paths and not progress and not data:
        alerts["aucune mesure exploitable"] += 1
    for scene, stamps in progress.items():
        if len(set(stamps)) < 2 or any(a > b for a, b in zip(stamps, stamps[1:])):
            alerts[scene + " progression non établie"] += 1
        if records[scene]:
            alerts[scene + " télémétrie mixte"] += 1
    return {"context": context, "executed": dict(paths),
            "completedWithoutReadback": dict(progress),
            "stats": {k: distribution(v) for k, v in sorted(data.items()) if v},
            "warnings": dict(alerts)}


def capture(mode):
    folder = LOCAL / ("mg2-" + datetime.now().strftime("%Y%m%d-%H%M%S-%f"))
    folder.mkdir(parents=True)
    env = dict(os.environ, OASIS_MG2_WALK="0" if mode == "flight" else "1",
               OASIS_MG2_TELEMETRY="0" if mode == "off" else "1")
    before = LATEST.stat().st_mtime_ns if LATEST.exists() else None
    with (folder / "pcie.csv").open("wb") as stream:
        process = None
        if shutil.which("nvidia-smi"):
            query = "timestamp,name,driver_version,pcie.link.gen.current,pcie.link.width.current,memory.used,utilization.gpu"
            process = subprocess.Popen(["nvidia-smi", "--query-gpu=" + query,
                                        "--format=csv", "-l", "1"], stdout=stream, stderr=stream)
        try:
            subprocess.run(["cmd.exe", "/d", "/c", "run.bat", "beta", "sun"],
                           cwd=ROOT, env=env, check=True)
        finally:
            if process and process.poll() is None:
                process.terminate()
                process.wait()
    if not LATEST.exists() or LATEST.stat().st_mtime_ns == before:
        raise SystemExit("Aucun nouveau journal MG2. Vérifier la version de l'exécutable.")
    if not process or (folder / "pcie.csv").stat().st_size == 0:
        print("PCIe non mesuré.")
    return Path(shutil.copy2(LATEST, folder / (mode + ".log")))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", choices=("walk", "off", "flight"))
    parser.add_argument("logs", type=Path, nargs="*")
    args = parser.parse_args()
    if args.run:
        args.logs.append(capture(args.run))
    for path in args.logs or [LATEST]:
        with path.open(encoding="utf-8-sig", errors="replace") as stream:
            report = summarize(stream)
        if args.run and path == args.logs[-1]:
            if args.run != "flight" and not any("phase=free" in row for row in report["context"]):
                report["warnings"]["parcours automatique incomplet"] = 1
            if args.run == "off" and "continent" not in report["completedWithoutReadback"]:
                report["warnings"]["témoin continental absent"] = 1
            if args.run != "off" and not any(k.startswith("continent.") for k in report["executed"]):
                report["warnings"]["exécution continentale non vérifiée"] = 1
            path.with_suffix(".json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
        print(path)
        print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
