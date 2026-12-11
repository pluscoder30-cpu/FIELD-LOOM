#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <unistd.h>
int main(void) {
    unsigned long fib = 1, prev = 0;
    for (int i = 0; i < 25; i++) { unsigned long t = fib + prev; prev = fib; fib = t; }
    char *m = malloc(1000);
    memset(m, 'A', 999); m[999] = 0;
    printf("HELLO-X64 FIB25=%lu MALLOC0=%c LEN=%zu\n", prev, m[0], strlen(m));
    unsigned long h = 1469598103934665603UL;
    for (int i = 0; i < 100000; i++) { h ^= (unsigned long)i; h *= 1099511628211UL; }
    printf("HASH=%016lx\nDONE\n", h);
    fflush(stdout);
    _exit(7);
    return 7;
}
