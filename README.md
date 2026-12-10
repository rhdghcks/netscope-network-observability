# NetScope

Personal network black box for investigating intermittent connectivity and latency.

The core is moving to C17, with native sockets, SQLite storage and CMake builds for Windows and Linux. See the [native probe build and usage guide](docs/native-probe.md). The existing Python probe remains a migration reference; historical SQLite records are compatible.
