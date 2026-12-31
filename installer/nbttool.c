/* nbttool: helper of the USB installer (copie_scr.plain.sh), run from /tmp on the CIC. The mitool of the owner's cic-m-info.
 *   nbttool same A B        exit 0 when both files exist and are byte-identical
 *   nbttool stage SRC DST   copy SRC to DST.new, flush it, check it against SRC (exit 0 = DST.new is good)
 *   nbttool copy SRC DST    stage, then rename DST.new to DST
 *   nbttool free PATH       free KiB of the file system of PATH (prints a number, -1 on error)
 *   nbttool mkdirs PATH     make PATH one level at a time (the CIC's "mkdir -p" fails on /fs)
 *   nbttool rmdir PATH      remove an empty folder (no rmdir command was seen on the CIC)
 *   nbttool hmi             the build of the HmiMain that runs, e.g. B1107-501-1123S; exit 1 = not one of those we know
 *   nbttool reboot          sync and restart the CIC (sysmgr_reboot); host test build: writes $NBT_TEST_REBOOT
 * Exit codes: 0 ok, 1 no/different, 2 usage, 3 I/O error. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef __QNXNTO__
#include <sys/sysmgr.h>
#endif

static int same(const char *a, const char *b)
{
    char x[4096], y[4096];
    int fa = open(a, O_RDONLY), fb = open(b, O_RDONLY), rc = 1;
    if (fa >= 0 && fb >= 0) {
        for (;;) {
            ssize_t n = read(fa, x, sizeof x), m, got = 0;
            if (n < 0) break;
            while (got < n && (m = read(fb, y + got, (size_t)(n - got))) > 0) got += m;
            if (got != n || memcmp(x, y, (size_t)n)) break;
            if (n == 0) { rc = read(fb, y, 1) == 0 ? 0 : 1; break; }
        }
    }
    if (fa >= 0) close(fa);
    if (fb >= 0) close(fb);
    return rc;
}

static int stage(const char *src, const char *dst)
{
    char tmp[1024], buf[8192];
    struct stat st;
    int in, out, ok = 1;
    ssize_t n;
    if (snprintf(tmp, sizeof tmp, "%s.new", dst) >= (int)sizeof tmp || stat(src, &st)) return 3;
    in = open(src, O_RDONLY);
    if (in < 0) return 3;
    unlink(tmp);
    out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
    if (out < 0) { close(in); return 3; }
    while ((n = read(in, buf, sizeof buf)) > 0) {
        char *p = buf;
        while (n > 0) { ssize_t w = write(out, p, (size_t)n); if (w <= 0) { ok = 0; break; } p += w; n -= w; }
        if (!ok) break;
    }
    if (n < 0) ok = 0;
    if (fsync(out)) ok = 0;
    if (close(out)) ok = 0;
    close(in);
    chmod(tmp, st.st_mode & 0777);
    if (!ok || same(src, tmp)) { unlink(tmp); return 3; }
    return 0;
}

static int copy(const char *src, const char *dst)
{
    char tmp[1024];
    int rc = stage(src, dst);
    if (rc) return rc;
    snprintf(tmp, sizeof tmp, "%s.new", dst);
    if (rename(tmp, dst)) { unlink(tmp); return 3; }
    return same(src, dst) ? 3 : 0;
}

static int mkdirs(const char *path)
{
    char p[1024];
    size_t i, n = strlen(path);
    if (n == 0 || n >= sizeof p) return 2;
    memcpy(p, path, n + 1);
    for (i = 1; i <= n; ++i)
        if (p[i] == '/' || p[i] == 0) {
            char c = p[i];
            struct stat st;
            p[i] = 0;
            if (stat(p, &st) != 0 && mkdir(p, 0777) != 0 && errno != EEXIST) return 3;
            p[i] = c;
        }
    return 0;
}

/* HmiMain is loaded at 0x8040000; its ELF and program headers there hold the sizes of its parts, which differ from build to build. The sums are those of the first 276 bytes of the
 * local dumps (tools/cic_port.py prints them). NBT_TEST_PROC: host test only, plain files in the place of the address spaces. */
static const char *known(const unsigned char *head, size_t n)
{
    static const struct { unsigned sum; const char *build; } K[] = {
        {0x76aa6225u, "B1107-501-1123S"}, {0x40a1a665u, "B1107-501-1123Q"}, {0xf356278cu, "B1107-501-1123I"}, {0x04e282beu, "B1107-501-1123B"}};
    unsigned h = 0x811c9dc5u;
    size_t i;
    for (i = 0; i < n; ++i) h = (h ^ head[i]) * 0x01000193u;
    for (i = 0; i < sizeof K / sizeof *K; ++i) if (K[i].sum == h) return K[i].build;
    return 0;
}
static int hmi(void)
{
    enum { AT = 0x8040000, HEAD = 276 };
    const char *proc = "/proc", *build = 0;
    off_t at = AT;
    struct dirent *e;
    DIR *d;
#ifndef __QNXNTO__
    if (getenv("NBT_TEST_PROC")) { proc = getenv("NBT_TEST_PROC"); at = 0; }
#endif
    d = opendir(proc);
    while (d && !build && (e = readdir(d)) != 0) {
        unsigned char head[HEAD];
        char path[300];
        int f;
        if (e->d_name[0] < '0' || e->d_name[0] > '9' || strlen(e->d_name) > 12) continue;
        sprintf(path, "%s/%s/as", proc, e->d_name);
        f = open(path, O_RDONLY);
        if (f < 0) continue;
        if (lseek(f, at, SEEK_SET) == at && read(f, head, sizeof head) == (ssize_t)sizeof head) build = known(head, sizeof head);
        close(f);
    }
    if (d) closedir(d);
    if (!build) return 1;
    puts(build);
    return 0;
}

int main(int argc, char **argv)
{
    const char *cmd = argc > 1 ? argv[1] : "";
    if (!strcmp(cmd, "same") && argc == 4) return same(argv[2], argv[3]);
    if (!strcmp(cmd, "hmi") && argc == 2) return hmi();
    if (!strcmp(cmd, "stage") && argc == 4) return stage(argv[2], argv[3]);
    if (!strcmp(cmd, "copy") && argc == 4) return copy(argv[2], argv[3]);
    if (!strcmp(cmd, "mkdirs") && argc == 3) return mkdirs(argv[2]);
    if (!strcmp(cmd, "rmdir") && argc == 3) return rmdir(argv[2]) && errno != ENOENT ? 3 : 0;
    if (!strcmp(cmd, "free") && argc == 3) {
        struct statvfs v;
#ifndef __QNXNTO__
        if (getenv("NBT_TEST_FREE_KB") && *getenv("NBT_TEST_FREE_KB")) { puts(getenv("NBT_TEST_FREE_KB")); return 0; }   /* host test only */
#endif
        if (statvfs(argv[2], &v)) { puts("-1"); return 3; }
        printf("%lu\n", (unsigned long)((unsigned long long)v.f_bavail * (v.f_frsize ? v.f_frsize : v.f_bsize) / 1024u));
        return 0;
    }
    if (!strcmp(cmd, "reboot") && argc == 2) {
        sync();
#ifdef __QNXNTO__
        sleep(1);
        return sysmgr_reboot() ? 3 : 0;
#else
        {   /* host test build only */
            const char *test = getenv("NBT_TEST_REBOOT");
            FILE *f = test ? fopen(test, "w") : 0;
            if (f) { fputs("reboot\n", f); fclose(f); return 0; }
            return 3;
        }
#endif
    }
    fputs("usage: nbttool same|stage|copy A B, free|mkdirs|rmdir PATH, hmi, reboot\n", stderr);
    return 2;
}
