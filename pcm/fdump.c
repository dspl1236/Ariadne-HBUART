/*
 * fdump -- send N bytes of a file/device at an offset over stdout, framed with
 * a CRC32, for pulling flash over the slow UART console (PCM 3.1, QNX SH4).
 *
 *   fdump DEV OFFSET LENGTH [PAUSE_MS_PER_4K]
 *
 * OFFSET/LENGTH are decimal or 0x-hex. Output (stdout, the console must be in
 * -opost so 0x0a passes untouched):
 *   "@@FD <off hex> <len hex>\n" <raw bytes> "\n@@CRC <crc32 hex> <bytes hex>\n"
 * On a read error: "\n@@ERR <bytes so far hex>\n". Read-only: opens DEV O_RDONLY.
 * Freestanding (no libgcc, so no '/' or '%').
 */
extern int  open(const char*, int, ...);
extern int  read(int, void*, unsigned);
extern int  write(int, const void*, int);
extern long lseek(int, long, int);
extern int  close(int);
extern int  usleep(unsigned);

static unsigned char buf[4096];
static unsigned long crctab[256];

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void wall(const void *p, int n) {
    const char *c = (const char *)p;
    while (n > 0) { int w = write(1, c, n); if (w <= 0) { usleep(1000); continue; } c += w; n -= w; }
}
static void puts1(const char *s) { wall(s, slen(s)); }
static void puthex(unsigned long v) {
    char t[9]; int i;
    for (i = 7; i >= 0; i--) { int d = (int)(v & 15); t[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v >>= 4; }
    t[8] = 0; puts1(t);
}
static unsigned long num(const char *s) {
    unsigned long v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        for (;; s++) {
            char c = *s;
            if (c >= '0' && c <= '9') v = (v << 4) | (unsigned long)(c - '0');
            else if (c >= 'a' && c <= 'f') v = (v << 4) | (unsigned long)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v = (v << 4) | (unsigned long)(c - 'A' + 10);
            else break;
        }
        return v;
    }
    while (*s >= '0' && *s <= '9') v = v * 10 + (unsigned long)(*s++ - '0');
    return v;
}

int main(int argc, char **argv) {
    unsigned long off, len, done = 0, crc = 0xffffffffUL, pause = 0;
    int fd, i, k;
    if (argc < 4) { puts1("usage: fdump DEV OFFSET LENGTH [PAUSE_MS_PER_4K]\n"); return 2; }
    for (i = 0; i < 256; i++) {
        unsigned long c = (unsigned long)i;
        for (k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320UL ^ (c >> 1)) : (c >> 1);
        crctab[i] = c;
    }
    off = num(argv[2]); len = num(argv[3]);
    if (argc > 4) pause = num(argv[4]);
    fd = open(argv[1], 0);
    if (fd < 0) { puts1("\n@@ERR open\n"); return 1; }
    if (off && lseek(fd, (long)off, 0) != (long)off) { puts1("\n@@ERR seek\n"); close(fd); return 1; }
    puts1("@@FD "); puthex(off); puts1(" "); puthex(len); puts1("\n");
    while (done < len) {
        unsigned long want = len - done; int r;
        if (want > sizeof(buf)) want = sizeof(buf);
        r = read(fd, buf, (unsigned)want);
        if (r <= 0) { puts1("\n@@ERR "); puthex(done); puts1("\n"); close(fd); return 1; }
        for (i = 0; i < r; i++) crc = crctab[(crc ^ buf[i]) & 0xff] ^ (crc >> 8);
        wall(buf, r);
        done += (unsigned long)r;
        if (pause) usleep((unsigned)(pause * 1000));
    }
    close(fd);
    puts1("\n@@CRC "); puthex(crc ^ 0xffffffffUL); puts1(" "); puthex(done); puts1("\n");
    return 0;
}
