"""Compact, schema-adaptive, read-only Nsight SQLite summary."""
import sqlite3
import sys
from pathlib import Path

def quote(name):
    return '"' + name.replace('"', '""') + '"'

def main():
    db = Path(sys.argv[1]).resolve()
    with sqlite3.connect(db.as_uri() + "?mode=ro", uri=True) as con:
        con.execute("PRAGMA query_only=ON")
        tables = [x[0] for x in con.execute(
            "SELECT name FROM sqlite_master WHERE type='table' ORDER BY name")]
        print("sqlite_bytes=" + str(db.stat().st_size))
        for t in tables:
            if t.startswith(("ENUM_", "sqlite_")):
                continue
            q = quote(t)
            cols = {x[1] for x in con.execute("PRAGMA table_info(" + q + ")")}
            count = con.execute("SELECT count(*) FROM " + q).fetchone()[0]
            if not count:
                if any(k in t.upper() for k in ("XR", "D3D", "DX12", "WDDM")):
                    print(f"{t}: rows=0")
                continue
            if {"start", "end"}.issubset(cols):
                lo, hi = con.execute("SELECT min(start),max(end) FROM " + q).fetchone()
                print(f"{t}: rows={count} start_ns={lo} end_ns={hi}")
            elif "timestamp" in cols:
                lo, hi = con.execute("SELECT min(timestamp),max(timestamp) FROM " + q).fetchone()
                print(f"{t}: rows={count} first_ns={lo} last_ns={hi}")
            else:
                print(f"{t}: rows={count}")
        if "PROCESSES" in tables:
            print("\nOASIS / Meta / Windows Error Reporting processes:")
            for row in con.execute("SELECT globalPid,pid,name FROM PROCESSES WHERE lower(name) LIKE '%oasis%' OR lower(name) LIKE '%ovr%' OR lower(name) LIKE '%werfault%' LIMIT 50"):
                print(*row, sep=" | ")
        if "DIAGNOSTIC_EVENT" in tables:
            print("\nProfiler diagnostics (first 30, last 20):")
            for order, limit in (("ASC", 30), ("DESC", 20)):
                for row in con.execute(f"SELECT timestamp,source,severity,text,globalPid FROM DIAGNOSTIC_EVENT ORDER BY timestamp {order} LIMIT {limit}"):
                    print(row[0], row[1], row[2], str(row[3]).replace("\n"," ")[:300], row[4], sep=" | ")

if __name__ == "__main__":
    main()
