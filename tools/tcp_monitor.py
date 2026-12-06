"""Continuously record TCP probes and report connectivity transitions."""
import argparse
import json
import math
import sqlite3
import time
from pathlib import Path
from contextlib import closing

from tools.tcp_probe import measure, insert_sample


def record_transition(path, sample, threshold):
    """Commit the sample, monitor state and transition together."""
    with closing(sqlite3.connect(path)) as db, db:
        db.execute("BEGIN IMMEDIATE")
        probe_id = insert_sample(db, sample)
        db.execute("""CREATE TABLE IF NOT EXISTS tcp_monitor_state (
            host TEXT NOT NULL, port INTEGER NOT NULL, threshold INTEGER NOT NULL,
            failures INTEGER NOT NULL, offline INTEGER NOT NULL,
            PRIMARY KEY (host, port, threshold))""")
        db.execute("""CREATE TABLE IF NOT EXISTS tcp_monitor_events (
            probe_id INTEGER PRIMARY KEY REFERENCES tcp_probes(id),
            threshold INTEGER NOT NULL, event TEXT NOT NULL)""")
        key = (sample["host"], sample["port"], threshold)
        row = db.execute(
            "SELECT failures, offline FROM tcp_monitor_state "
            "WHERE host=? AND port=? AND threshold=?", key
        ).fetchone()
        failures, offline = row or (0, 0)
        event = None
        if sample["ok"]:
            failures = 0
            if offline:
                event = "recovered"
            offline = 0
        else:
            failures = min(failures + 1, threshold)
            if not offline and failures >= threshold:
                offline = 1
                event = "unreachable"
        db.execute(
            "INSERT OR REPLACE INTO tcp_monitor_state VALUES (?, ?, ?, ?, ?)",
            (*key, failures, offline),
        )
        if event:
            db.execute("INSERT INTO tcp_monitor_events VALUES (?, ?, ?)",
                       (probe_id, threshold, event))
    return event


def monitor(host, port, db, interval, timeout, threshold, count=0,
            probe=measure, persist=record_transition, emit=print, clock=time.monotonic,
            sleep=time.sleep):
    completed = 0
    while not count or completed < count:
        start = clock()
        sample = probe(host, port, timeout)
        event = persist(db, sample, threshold)
        emit(json.dumps(dict(sample, event=event)))
        completed += 1
        if not count or completed < count:
            sleep(max(0, interval - (clock() - start)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("port", type=int)
    parser.add_argument("--db", type=Path, default=Path("netscope.sqlite3"))
    parser.add_argument("--interval", type=float, default=5)
    parser.add_argument("--timeout", type=float, default=3)
    parser.add_argument("--threshold", type=int, default=3)
    parser.add_argument("--count", type=int, default=0, help="0 runs until interrupted")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535 or args.threshold < 1 or args.count < 0:
        parser.error("invalid port, threshold or count")
    if any(not math.isfinite(x) or x <= 0 for x in (args.interval, args.timeout)):
        parser.error("interval and timeout must be finite and positive")
    try:
        monitor(args.host, args.port, args.db, args.interval, args.timeout,
                args.threshold, args.count, emit=lambda line: print(line, flush=True))
    except KeyboardInterrupt:
        return 0
    except sqlite3.Error as exc:
        parser.exit(2, f"Could not save measurement: {exc}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
