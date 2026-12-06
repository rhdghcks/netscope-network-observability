# Probe history summary

After collecting samples, run:

```sh
python -m tools.tcp_summary example.com 443 --limit 1000
```

The JSON report includes sample counts, successes, failures, success rate (0–1), and nearest-rank p50, p95 and p99 connection durations in milliseconds. It selects the latest matching rows by insertion ID, not by timestamp. Percentiles use successful probes only; failed attempts are represented in the failure count. No matching samples yields null rates and percentiles; all-failure windows yield null percentiles.

Use `--db PATH` for another database. The database is opened read-only; a missing database or probe table produces an error instead of creating a file. The report combines standalone and continuous probes for the exact host and port. It is not an estimate of packet loss or application response latency.
