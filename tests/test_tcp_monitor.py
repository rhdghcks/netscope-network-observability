import json
import sqlite3
import tempfile
import unittest
from contextlib import closing
from pathlib import Path

from tools.tcp_monitor import monitor, record_transition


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

    def test_restart_and_target_isolation(self):
        with tempfile.TemporaryDirectory() as directory:
            db = Path(directory) / "history.sqlite3"
            def sample(ok, host="example.com"):
                return dict(observed_at="2026-01-01T00:00:00+00:00",
                            host=host, port=443, elapsed_ms=1, ok=ok,
                            error=None if ok else "failed")
            self.assertIsNone(record_transition(db, sample(False), 2))
            self.assertIsNone(record_transition(db, sample(False, "other.example"), 2))
            self.assertEqual(record_transition(db, sample(False), 2), "unreachable")
            self.assertIsNone(record_transition(db, sample(False), 2))
            self.assertEqual(record_transition(db, sample(True), 2), "recovered")
            with closing(sqlite3.connect(db)) as conn:
                self.assertEqual(conn.execute(
                    "SELECT probe_id, event FROM tcp_monitor_events ORDER BY probe_id"
                ).fetchall(), [(3, "unreachable"), (5, "recovered")])

    def test_event_failure_rolls_back_sample_and_state(self):
        with tempfile.TemporaryDirectory() as directory:
            db = Path(directory) / "history.sqlite3"
            sample = dict(observed_at="2026-01-01T00:00:00+00:00",
                          host="example.com", port=443, elapsed_ms=1,
                          ok=False, error="failed")
            record_transition(db, sample, 2)
            with closing(sqlite3.connect(db)) as conn, conn:
                conn.execute("""CREATE TRIGGER reject_event BEFORE INSERT ON
                    tcp_monitor_events BEGIN SELECT RAISE(ABORT, 'test'); END""")
            with self.assertRaises(sqlite3.IntegrityError):
                record_transition(db, sample, 2)
            with closing(sqlite3.connect(db)) as conn:
                self.assertEqual(conn.execute("SELECT COUNT(*) FROM tcp_probes").fetchone(), (1,))
                self.assertEqual(conn.execute(
                    "SELECT failures, offline FROM tcp_monitor_state"
                ).fetchone(), (1, 0))
