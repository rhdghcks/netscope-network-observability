# Continuous TCP monitoring

Run from the repository root with Python 3:

```sh
python -m tools.tcp_monitor example.com 443 --interval 5 --threshold 3
```

Use Ctrl+C to stop, or pass `--count 12` for a bounded run. Every completed probe is committed to the same SQLite history used by the [single-probe CLI](tcp-probe.md). JSON lines include an event when consecutive failures reach the threshold or the next successful probe restores reachability. Redirect stdout to a file if you need to retain these event labels; the database stores individual probe outcomes, not event labels.

The transition state is in memory and resets on restart. Probe rounds do not overlap; slow DNS or connection attempts can extend the interval. Storage errors stop collection rather than silently dropping samples. TCP reachability is not proof of application health.

Run regression tests with `python -m unittest discover -s tests -v`.
