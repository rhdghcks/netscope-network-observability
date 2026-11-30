import json
import sqlite3
import tempfile
import unittest
from contextlib import closing
from pathlib import Path

from tools.tcp_monitor import monitor


class MonitorTest(unittest.TestCase):
    def test_transitions_and_persistence(self):
        outcomes = iter([False, False, False, True, True, False, False])
        lines = []
        waits = []

        def probe(host, port, timeout):
            ok = next(outcomes)
            return dict(observed_at="2026-01-01T00:00:00+00:00", host=host,
                        port=port, elapsed_ms=1, ok=ok, error=None if ok else "failed")

        with tempfile.TemporaryDirectory() as directory:
            db = Path(directory) / "history.sqlite3"
            monitor("example.com", 443, db, 5, 3, 2, 7, probe=probe,
                    emit=lines.append, clock=lambda: 0, sleep=waits.append)
            with closing(sqlite3.connect(db)) as conn:
                self.assertEqual(conn.execute("SELECT ok FROM tcp_probes ORDER BY id").fetchall(),
                                 [(0,), (0,), (0,), (1,), (1,), (0,), (0,)])
        self.assertEqual([json.loads(line)["event"] for line in lines],
                         [None, "unreachable", None, "recovered", None, None, "unreachable"])
        self.assertEqual(waits, [5] * 6)

    def test_storage_failure_stops_monitor(self):
        def fail(*args):
            raise sqlite3.OperationalError("disk full")
        lines = []
        with self.assertRaises(sqlite3.OperationalError):
            monitor("example.com", 443, "unused", 5, 3, 2, 1,
                    probe=lambda *args: {"ok": True}, persist=fail, emit=lines.append)
        self.assertEqual(lines, [])
