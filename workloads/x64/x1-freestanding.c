/* freestanding x86_64 payload: raw syscalls only */
static long sys3(long n, long a, long b, long c) {
    long r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
    return r;
}
static long sys1(long n, long a) { return sys3(n, a, 0, 0); }
static void puts_(const char *s) {
    long n = 0; while (s[n]) n++;
    sys3(1, 1, (long)s, n);
}
static void puthex(unsigned long v) {
    char b[19]; b[0]='0'; b[1]='x';
    for (int i = 0; i < 16; i++) { int d = (v >> (60 - 4*i)) & 15; b[2+i] = d < 10 ? '0'+d : 'a'+d-10; }
    b[18] = '\n'; sys3(1, 1, (long)b, 19);
}
void _start(void) {
    unsigned long fib = 1, prev = 0;
    for (int i = 0; i < 25; i++) { unsigned long t = fib + prev; prev = fib; fib = t; }
    puts_("FREE-X64 FIB25=");
    char num[8]; int k = 0; unsigned long x = prev; char tmp[8]; int j = 0;
    while (x) { tmp[j++] = '0' + (x % 10); x /= 10; }
    while (j) num[k++] = tmp[--j];
    num[k] = '\n'; sys3(1, 1, (long)num, k + 1);
    /* brk + write into heap */
    long brk0 = sys1(12, 0);
    sys1(12, brk0 + 8192);
    char *heap = (char*)brk0;
    for (int i = 0; i < 4096; i++) heap[i] = (char)(i * 7);
    unsigned long sum = 0; for (int i = 0; i < 4096; i++) sum += (unsigned char)heap[i];
    puts_("HEAPSUM="); puthex(sum);
    puts_("DONE\n");
    sys1(60, 7);
}
