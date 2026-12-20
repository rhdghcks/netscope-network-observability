#ifndef NETSCOPE_PROBE_H
#define NETSCOPE_PROBE_H
typedef struct {
    char observed_at[40];
    double elapsed_ms;
    int ok;
    char error[128];
} ns_sample;
int ns_measure(const char *host, int port, int timeout_ms, ns_sample *sample);
int ns_record(const char *path, const char *host, int port, const ns_sample *sample);
#endif
