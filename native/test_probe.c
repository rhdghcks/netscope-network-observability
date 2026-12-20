#include "probe.h"
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#ifdef _WIN32
#include <winsock2.h>
typedef SOCKET sock;
#define CLOSE closesocket
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
typedef int sock;
#define CLOSE close
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
#ifdef _WIN32
    WSADATA w;
    CHECK(WSAStartup(MAKEWORD(2,2), &w) == 0);
    int len;
#else
    socklen_t len;
#endif
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sock s = socket(AF_INET, SOCK_STREAM, 0);
#ifdef _WIN32
    CHECK(s != INVALID_SOCKET);
#else
    CHECK(s >= 0);
#endif
    CHECK(bind(s, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    len = sizeof(addr);
    CHECK(getsockname(s, (struct sockaddr *)&addr, &len) == 0);
    int port = ntohs(addr.sin_port);
    ns_sample failure, success;
    CHECK(ns_measure(NULL, port, 1000, &failure) == -1);
    CHECK(ns_measure("127.0.0.1", 0, 1000, &failure) == -1);
    CHECK(ns_measure("127.0.0.1", port, 0, &failure) == -1);
    CHECK(ns_measure("127.0.0.1", port, 1000, NULL) == -1);
    CHECK(ns_measure("127.0.0.1", port, 1000, &failure) == 0 && !failure.ok);
    CHECK(listen(s, 1) == 0);
    CHECK(ns_measure("127.0.0.1", port, 1000, &success) == 0 && success.ok);
    CLOSE(s);
    CHECK(failure.elapsed_ms >= 0 && success.elapsed_ms >= 0);
    CHECK(strlen(success.observed_at) == 29);
    CHECK(success.observed_at[19] == '.');
    CHECK(strspn(success.observed_at + 20, "0123456789") == 3);
    CHECK(strcmp(success.observed_at + 23, "+00:00") == 0);
    const char *path = "native-test-history.sqlite3";
    remove(path);
    CHECK(ns_record(NULL, "127.0.0.1", port, &success) == SQLITE_MISUSE);
    CHECK(ns_record(path, NULL, port, &success) == SQLITE_MISUSE);
    CHECK(ns_record(path, "127.0.0.1", port, NULL) == SQLITE_MISUSE);
    CHECK(ns_record(path, "127.0.0.1", 0, &success) == SQLITE_MISUSE);
    ns_sample invalid = success;
    invalid.elapsed_ms = -1;
    CHECK(ns_record(path, "127.0.0.1", port, &invalid) == SQLITE_MISUSE);
    invalid = success;
    invalid.elapsed_ms = NAN;
    CHECK(ns_record(path, "127.0.0.1", port, &invalid) == SQLITE_MISUSE);
    invalid.elapsed_ms = INFINITY;
    CHECK(ns_record(path, "127.0.0.1", port, &invalid) == SQLITE_MISUSE);
    invalid.elapsed_ms = -INFINITY;
    CHECK(ns_record(path, "127.0.0.1", port, &invalid) == SQLITE_MISUSE);
    invalid = failure;
    memset(invalid.error, 'x', sizeof(invalid.error));
    CHECK(ns_record(path, "127.0.0.1", port, &invalid) == SQLITE_MISUSE);
    invalid = success;
    invalid.ok = 2;
    CHECK(ns_record(path, "127.0.0.1", port, &invalid) == SQLITE_MISUSE);
    invalid = success;
    memset(invalid.observed_at, 'x', sizeof(invalid.observed_at));
    CHECK(ns_record(path, "127.0.0.1", port, &invalid) == SQLITE_MISUSE);
    FILE *unexpected = fopen(path, "rb");
    CHECK(unexpected == NULL);
    sqlite3 *db;
    CHECK(sqlite3_open(path, &db) == SQLITE_OK);
    CHECK(sqlite3_exec(db, "CREATE TABLE tcp_probes(id INTEGER PRIMARY KEY, observed_at TEXT NOT NULL,"
        "host TEXT NOT NULL, port INTEGER NOT NULL, elapsed_ms REAL NOT NULL, ok INTEGER NOT NULL,error TEXT);"
        "INSERT INTO tcp_probes VALUES(1,'old','legacy',443,1,1,NULL);", NULL, NULL, NULL) == SQLITE_OK);
    CHECK(sqlite3_exec(db, "CREATE TRIGGER reject_probe BEFORE INSERT ON tcp_probes "
        "BEGIN SELECT RAISE(ABORT, 'test rejection'); END;", NULL, NULL, NULL) == SQLITE_OK);
    CHECK(ns_record(path, "127.0.0.1", port, &success) == SQLITE_CONSTRAINT);
    CHECK(sqlite3_exec(db, "DROP TRIGGER reject_probe", NULL, NULL, NULL) == SQLITE_OK);
    sqlite3_close(db);
    CHECK(ns_record(path, "127.0.0.1", port, &failure) == SQLITE_OK);
    CHECK(ns_record(path, "127.0.0.1", port, &success) == SQLITE_OK);
    CHECK(sqlite3_open(path, &db) == SQLITE_OK);
    sqlite3_stmt *q;
    CHECK(sqlite3_prepare_v2(db, "SELECT host,ok,error,observed_at FROM tcp_probes ORDER BY id", -1, &q, NULL) == SQLITE_OK);
    CHECK(sqlite3_step(q) == SQLITE_ROW && sqlite3_column_int(q,1) == 1);
    CHECK(sqlite3_step(q) == SQLITE_ROW && sqlite3_column_int(q,1) == 0 && sqlite3_column_type(q,2) == SQLITE_TEXT);
    CHECK(sqlite3_step(q) == SQLITE_ROW && sqlite3_column_int(q,1) == 1 && sqlite3_column_type(q,2) == SQLITE_NULL);
    CHECK(strcmp((const char *)sqlite3_column_text(q,3), success.observed_at) == 0);
    CHECK(sqlite3_step(q) == SQLITE_DONE);
    sqlite3_finalize(q);
    sqlite3_close(db);
    remove(path);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
