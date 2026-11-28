"""Read-only summary of the selective Nsight GPU metrics export."""
import sqlite3
import sys
from pathlib import Path

def main():
    db = Path(sys.argv[1]).resolve()
    with sqlite3.connect(db.as_uri() + "?mode=ro", uri=True) as con:
        con.execute("PRAGMA query_only=ON")
        tables = {x[0] for x in con.execute("SELECT name FROM sqlite_master WHERE type='table'")}
        if "GPU_METRICS" not in tables:
            raise RuntimeError("No GPU_METRICS table")
        cols = {x[1] for x in con.execute("PRAGMA table_info(GPU_METRICS)")}
        if not {"timestamp", "typeId", "metricId", "value"} <= cols:
            raise RuntimeError("Unexpected GPU_METRICS schema: " + str(sorted(cols)))
        names = {}
        if "TARGET_INFO_GPU_METRICS" in tables:
            nc = {x[1] for x in con.execute("PRAGMA table_info(TARGET_INFO_GPU_METRICS)")}
            if {"typeId", "metricId", "metricName"} <= nc:
                names = {(t,m):n for t,m,n in con.execute("SELECT typeId,metricId,metricName FROM TARGET_INFO_GPU_METRICS")}
        count, lo, hi = con.execute("SELECT count(*), min(timestamp), max(timestamp) FROM GPU_METRICS").fetchone()
        print(f"samples={count} first_ns={lo} last_ns={hi} bytes={db.stat().st_size}")
        if not count:
            raise RuntimeError("GPU_METRICS is empty")
        print("device_type|metric_id|metric_name|samples|min|mean|max")
        for t,m,n,vmin,avg,vmax in con.execute("SELECT typeId,metricId,count(value),min(value),avg(value),max(value) FROM GPU_METRICS GROUP BY typeId,metricId ORDER BY typeId,metricId"):
            print(t,m,names.get((t,m), f"id_{m}"),n,vmin,avg,vmax,sep="|")
        print("5-second windows: seconds_from_first_sample|device_type|metric_id|samples|min|mean|max")
        for row in con.execute("SELECT ((timestamp-?)/5000000000)*5 AS sec,typeId,metricId,count(value),min(value),avg(value),max(value) FROM GPU_METRICS GROUP BY sec,typeId,metricId ORDER BY sec,typeId,metricId",(lo,)):
            print(*row,sep="|")

if __name__ == "__main__":
    main()
