# Continuous TCP monitoring

Run from the repository root with Python 3:

```sh
python -m tools.tcp_monitor example.com 443 --interval 5 --threshold 3
```

Use Ctrl+C to stop, or pass `--count 12` for a bounded run. Every completed probe is committed to the same SQLite history used by the [single-probe CLI](tcp-probe.md). JSON lines include an event when consecutive failures reach the threshold or the next successful probe restores reachability. Events and samples are committed in the same SQLite transaction.

State survives restarts and is scoped to the exact host, port and failure threshold. Use one monitor per such key; standalone probes do not update monitor state. A gap while the monitor is stopped is not measured. Existing probe history is preserved, but historical events are not reconstructed. Probe rounds do not overlap; slow DNS or connection attempts can extend the interval. Storage errors stop collection rather than silently dropping samples. TCP reachability is not proof of application health.

Run regression tests with `python -m unittest discover -s tests -v`.

Inspect recorded transitions:

```sql
SELECT p.observed_at, p.host, p.port, e.threshold, e.event
FROM tcp_monitor_events e JOIN tcp_probes p ON p.id = e.probe_id
ORDER BY p.id DESC;
```
