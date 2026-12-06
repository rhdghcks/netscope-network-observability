"""Read recent TCP probe statistics without modifying the database."""
import argparse
import json
import math
import sqlite3
from contextlib import closing
from pathlib import Path


def summarize(db, host, port, limit):
    rows = db.execute(
        "SELECT ok, elapsed_ms FROM tcp_probes WHERE host=? AND port=? "
        "ORDER BY id DESC LIMIT ?", (host, port, limit)
    ).fetchall()
    times = sorted(ms for ok, ms in rows if ok)
    def percentile(p):
        return times[math.ceil(p * len(times)) - 1] if times else None
    return {
        "host": host, "port": port, "samples": len(rows),
        "successes": len(times), "failures": len(rows) - len(times),
        "success_rate": len(times) / len(rows) if rows else None,
        "p50_ms": percentile(.50), "p95_ms": percentile(.95),
        "p99_ms": percentile(.99),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("port", type=int)
    parser.add_argument("--db", type=Path, default=Path("netscope.sqlite3"))
    parser.add_argument("--limit", type=int, default=1000)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535 or args.limit < 1:
        parser.error("port must be valid and limit must be positive")
    try:
        with closing(sqlite3.connect(args.db.resolve().as_uri() + "?mode=ro", uri=True)) as db:
            result = summarize(db, args.host, args.port, args.limit)
    except sqlite3.Error as exc:
        parser.exit(2, f"Could not read probe history: {exc}\n")
    print(json.dumps(result))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
