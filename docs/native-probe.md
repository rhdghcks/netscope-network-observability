# Native TCP probe

NetScope is moving to C17 for its core networking and storage engine. The native probe uses nonblocking TCP sockets (Winsock2 on Windows, POSIX sockets on Linux) and the SQLite C API.

On Linux, install CMake, a C compiler and SQLite development headers. Build and test:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/netscope-probe example.com 443 --timeout-ms 3000 --db netscope.sqlite3
```

On Windows, use Visual Studio with CMake and vcpkg's sqlite3:x64-windows package. Configure with the vcpkg toolchain file, build Release, and run build/Release/netscope-probe.exe with the same arguments.

The existing tcp_probes table is reused without schema changes. Exit codes: 0 for a recorded success, 1 for a recorded connection failure, 2 for invalid arguments or an internal/storage error. Output is plain text, not the legacy JSON format. UTC timestamps use millisecond precision in the existing ISO 8601 format. Wall-clock timestamps identify when a probe starts; elapsed durations use a separate monotonic clock. Elapsed time includes DNS and connection attempts; timeout applies per address, not to DNS. Connection failures currently use a generic diagnostic. A TCP handshake does not prove application health.

The Python implementation remains a reference until the native monitor and summary reach feature parity. Do not run both collectors unintentionally against the same target.

The storage API rejects invalid arguments, non-finite or negative durations, invalid success flags, and unterminated sample strings before opening the database. Invalid input returns `SQLITE_MISUSE` without creating a database file.

The storage API propagates SQLite busy-timeout setup and insert errors. Regression tests cover non-finite durations, unterminated failure diagnostics, and an insert rejected by a trigger followed by successful writes. A rejected insert must not add a sample or prevent later writes.
