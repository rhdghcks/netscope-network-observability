#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "probe.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <sqlite3.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET ns_socket;
#define BAD_SOCKET INVALID_SOCKET
#define close_socket closesocket
#else
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
typedef int ns_socket;
#define BAD_SOCKET (-1)
#define close_socket close
#endif

static double monotonic_ms(void) {
#ifdef _WIN32
    LARGE_INTEGER count, freq;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&freq);
    return 1000.0 * (double)count.QuadPart / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
#endif
}

static int connect_one(const struct addrinfo *a, int timeout) {
    ns_socket s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    int ok = 0, err = 0;
    if (s == BAD_SOCKET) return 0;
#ifdef _WIN32
    u_long mode = 1;
    int len = sizeof(err);
    if (ioctlsocket(s, FIONBIO, &mode) != 0) goto done;
    if (connect(s, a->ai_addr, (int)a->ai_addrlen) == 0) { ok = 1; goto done; }
    if (WSAGetLastError() != WSAEWOULDBLOCK) goto done;
    fd_set writes, errors;
    FD_ZERO(&writes); FD_ZERO(&errors);
    FD_SET(s, &writes); FD_SET(s, &errors);
    struct timeval tv = {timeout / 1000, (timeout % 1000) * 1000};
    if (select(0, NULL, &writes, &errors, &tv) <= 0) goto done;
    ok = getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &len) == 0 && err == 0;
#else
    socklen_t len = sizeof(err);
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0 || fcntl(s, F_SETFL, flags | O_NONBLOCK) < 0) goto done;
    if (connect(s, a->ai_addr, a->ai_addrlen) == 0) { ok = 1; goto done; }
    if (errno != EINPROGRESS) goto done;
    struct pollfd p = {s, POLLOUT, 0};
    if (poll(&p, 1, timeout) <= 0) goto done;
    ok = getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0;
#endif
done:
    close_socket(s);
    return ok;
}

int ns_measure(const char *host, int port, int timeout_ms, ns_sample *sample) {
    struct addrinfo hints = {0}, *addresses = NULL;
    char service[6];
    struct timespec wall;
    struct tm utc;
    if (!host || !*host || !sample || port < 1 || port > 65535 || timeout_ms < 1) return -1;
    memset(sample, 0, sizeof(*sample));
    if (timespec_get(&wall, TIME_UTC) != TIME_UTC) return -1;
    time_t now = wall.tv_sec;
#ifdef _WIN32
    WSADATA data;
    if (gmtime_s(&utc, &now) != 0 || WSAStartup(MAKEWORD(2,2), &data) != 0) return -1;
#else
    if (!gmtime_r(&now, &utc)) return -1;
#endif
    char seconds[24];
    if (!strftime(seconds, sizeof(seconds), "%Y-%m-%dT%H:%M:%S", &utc)) {
#ifdef _WIN32
        WSACleanup();
#endif
        return -1;
    }
    snprintf(sample->observed_at, sizeof(sample->observed_at), "%s.%03d+00:00",
             seconds, (int)(wall.tv_nsec / 1000000));
    snprintf(service, sizeof(service), "%d", port);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    double start = monotonic_ms();
    int rc = getaddrinfo(host, service, &hints, &addresses);
    if (rc != 0) snprintf(sample->error, sizeof(sample->error), "Address resolution failed (%d)", rc);
    else {
        for (struct addrinfo *a = addresses; a; a = a->ai_next) {
            if (connect_one(a, timeout_ms)) { sample->ok = 1; break; }
        }
        if (!sample->ok) strcpy(sample->error, "TCP connection failed or timed out");
        freeaddrinfo(addresses);
    }
    sample->elapsed_ms = monotonic_ms() - start;
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}

int ns_record(const char *path, const char *host, int port, const ns_sample *sample) {
    sqlite3 *db = NULL;
    sqlite3_stmt *stmt = NULL;
    if (!path || !*path || !host || !*host || !sample || port < 1 || port > 65535 ||
        (sample->ok != 0 && sample->ok != 1) ||
        !isfinite(sample->elapsed_ms) || sample->elapsed_ms < 0 ||
        !sample->observed_at[0] ||
        !memchr(sample->observed_at, '\0', sizeof(sample->observed_at)) ||
        (!sample->ok && !memchr(sample->error, '\0', sizeof(sample->error))))
        return SQLITE_MISUSE;
    int rc = sqlite3_open(path, &db);
    if (rc != SQLITE_OK) goto done;
    rc = sqlite3_busy_timeout(db, 5000);
    if (rc != SQLITE_OK) goto done;
    rc = sqlite3_exec(db, "CREATE TABLE IF NOT EXISTS tcp_probes ("
        "id INTEGER PRIMARY KEY, observed_at TEXT NOT NULL, host TEXT NOT NULL,"
        "port INTEGER NOT NULL, elapsed_ms REAL NOT NULL, ok INTEGER NOT NULL, error TEXT)", NULL, NULL, NULL);
    if (rc != SQLITE_OK) goto done;
    rc = sqlite3_prepare_v2(db, "INSERT INTO tcp_probes(observed_at,host,port,elapsed_ms,ok,error)"
        " VALUES(?,?,?,?,?,?)", -1, &stmt, NULL);
    if (rc != SQLITE_OK) goto done;
    if ((rc = sqlite3_bind_text(stmt, 1, sample->observed_at, -1, SQLITE_TRANSIENT)) != SQLITE_OK ||
        (rc = sqlite3_bind_text(stmt, 2, host, -1, SQLITE_TRANSIENT)) != SQLITE_OK ||
        (rc = sqlite3_bind_int(stmt, 3, port)) != SQLITE_OK ||
        (rc = sqlite3_bind_double(stmt, 4, sample->elapsed_ms)) != SQLITE_OK ||
        (rc = sqlite3_bind_int(stmt, 5, sample->ok)) != SQLITE_OK ||
        (rc = sample->ok ? sqlite3_bind_null(stmt, 6) : sqlite3_bind_text(stmt, 6, sample->error, -1, SQLITE_TRANSIENT)) != SQLITE_OK) goto done;
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE) rc = SQLITE_OK;
done:
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return rc;
}
