import sqlite3
import unittest
from contextlib import closing
from tools.tcp_probe import insert_sample
from tools.tcp_summary import summarize


class SummaryTest(unittest.TestCase):
    def test_recent_target_samples_and_success_only_percentiles(self):
        with closing(sqlite3.connect(":memory:")) as db:
            for host, port, ok, ms in [
                ("a", 443, True, 999), ("a", 443, True, 10),
                ("a", 443, False, 900), ("b", 443, True, 800),
                ("a", 80, True, 700), ("a", 443, True, 30),
            ]:
                insert_sample(db, dict(host=host, port=port, ok=ok,
                    elapsed_ms=ms, observed_at="2026-12-06T00:00:00+00:00",
                    error=None if ok else "failed"))
            result = summarize(db, "a", 443, 3)
            self.assertEqual(result["samples"], 3)
            self.assertEqual(result["failures"], 1)
            self.assertAlmostEqual(result["success_rate"], 2 / 3)
            self.assertEqual(result["p50_ms"], 10)
            self.assertEqual(result["p95_ms"], 30)
            self.assertEqual(result["p99_ms"], 30)
            self.assertIsNone(summarize(db, "missing", 443, 3)["success_rate"])
            self.assertIsNone(summarize(db, "missing", 443, 3)["p95_ms"])
            self.assertEqual(summarize(db, "a", 443, 1)["p50_ms"], 30)
