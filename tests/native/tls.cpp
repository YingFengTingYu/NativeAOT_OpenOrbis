#include <orbis/libkernel.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct State { long words[61]; };
extern "C" thread_local State t;
thread_local State t;
extern "C" __attribute__((noinline)) State *get() { return &t; }
static void *job(void *p) {
    State *s = get();
    printf("TLS child distinct=%d zero=%d\n", s != p, s->words[60] == 0);
    if (s == p || s->words[60] != 0) return nullptr;
    s->words[60] = 9;
    return p;
}
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    State *s = get();
    puts("TLS entered");
    if (s->words[60]) return 31;
    s->words[60] = 42;
    OrbisPthread thread;
    void *result = nullptr;
    if (scePthreadCreate(&thread, nullptr, job, s, "TlsProbe") || scePthreadJoin(thread, &result)) return 32;
    if (s->words[60] != 42 || result != s) return 33;
    puts("TLS PASS exit=0");
    return 0;
}
