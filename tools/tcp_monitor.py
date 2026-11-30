"""Continuously record TCP probes and report connectivity transitions."""
import argparse
import json
import math
import sqlite3
import time
from pathlib import Path

from tools.tcp_probe import measure, record


def monitor(host, port, db, interval, timeout, threshold, count=0,
            probe=measure, persist=record, emit=print, clock=time.monotonic,
            sleep=time.sleep):
    failures = 0
    offline = False
    completed = 0
    while not count or completed < count:
        start = clock()
        sample = probe(host, port, timeout)
        persist(db, sample)
        event = None
        if sample["ok"]:
            failures = 0
            if offline:
                event = "recovered"
                offline = False
        else:
            failures += 1
            if not offline and failures >= threshold:
                offline = True
                event = "unreachable"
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
