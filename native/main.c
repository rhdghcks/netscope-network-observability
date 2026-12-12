#include "probe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static int number(const char *s, long max) {
    char *end;
    errno = 0;
    long n = strtol(s, &end, 10);
    return errno || end == s || *end || n < 1 || n > max ? 0 : (int)n;
}
int main(int argc, char **argv) {
    int port, timeout = 3000;
    const char *db = "netscope.sqlite3";
    ns_sample sample;
    if (argc < 3 || !argv[1][0] || !(port = number(argv[2], 65535))) goto usage;
    for (int i = 3; i < argc; i += 2) {
        if (i + 1 >= argc) goto usage;
        if (!strcmp(argv[i], "--db") && argv[i+1][0]) db = argv[i+1];
        else if (!strcmp(argv[i], "--timeout-ms") && (timeout = number(argv[i+1], 3600000))) {}
        else goto usage;
    }
    if (ns_measure(argv[1], port, timeout, &sample) != 0) {
        fputs("Could not initialize measurement\n", stderr); return 2;
    }
    if (ns_record(db, argv[1], port, &sample) != 0) {
        fputs("Could not save measurement\n", stderr); return 2;
    }
    printf("%s %s:%d %.3f ms %s\n", sample.observed_at, argv[1], port, sample.elapsed_ms,
           sample.ok ? "OK" : sample.error);
    return sample.ok ? 0 : 1;
usage:
    fputs("Usage: netscope-probe HOST PORT [--timeout-ms N] [--db PATH]\n", stderr);
    return 2;
}
