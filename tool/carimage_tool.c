/* carimage-tool - Car Image Plus on the head unit (hu-omap, QNX 6.5 ARM): finds the pictures of the car of THIS car,
 * prepares new ones from a PNG (checked, fitted to the factory car's place or kept as they are) and installs them,
 * or puts the factory ones back. Started by the plugin in MINI Connected / ConnectedDrive and, over SSH, by the
 * Windows program: both use the very same code (core/carimg.h).
 *
 *   carimage-tool scan    [--series S] --out FILE
 *   carimage-tool prepare SRC.png DIR [--mode auto|fit|exact] [--series S] --out FILE
 *   carimage-tool apply   DIR [--series S] --out FILE
 *   carimage-tool restore [--series S] --out FILE
 *   carimage-tool started   (the HMI started: probation count, see below)
 *   carimage-tool healthy   (the HMI has run for a minute)
 *
 * Which pictures: the car's series is read from the "Model=" line of the CarPlay settings the head unit writes from
 * its coding (/var/opt/conn/carplay/carplay.ini, e.g. Model=F60-NBTEvo-...; the same source CalgonDD's MTools uses).
 * Every PNG of the HMI (/opt/hmi/ID5/data/ro, not Plugins) with "hero" in its path and the series in its name is a
 * target: on a MINI F60 the "La mia MINI" tile, 2DWidgets/Hero/512x256/Hero_ID6_F60/id6_f60*_herographic.png and
 * id6_f60*_smallherographic.png; on a BMW the "My vehicle" picture, Domains/Main/Heroes/hero_myvehicle_F22/
 * id6hero_f22.png (378 x 243). Each new picture is made for the size and the car position of its own target.
 *
 * Factory pictures: the first time a target is changed its factory file is saved in /var/opt/carimageplus/factory/.
 * Where the factory file comes from, in this order: that copy; the copy of the "auto-hero 1" kit (/opt/aa/hero-backup,
 * 9/11/2026); the update repository (/fs/sda0/repository/istep/...); the file in use (first change only).
 * The files of the HMI are hard links to the repository copies (nbt-evo-toolkit): a file is never written in place.
 * The new one is written next to it (.cip-new), flushed, read back and checked, then renamed over the old one, so the
 * repository copy is never touched and a power cut leaves the old or the new picture, never half a file.
 *
 * Writing: /fs/sda0 is read only in normal use. If it is, it is made writable with "/bin/mount -uw /fs/sda0" only for
 * the writes and made read only again with "/bin/mount -ur /fs/sda0". If it is already writable (remounted over
 * SSH), it is left as it is.
 *
 * Probation (as MTools): a new picture starts on probation (/var/opt/carimageplus/probation). The plugin runs
 * "started" at every HMI start and "healthy" after a minute. 3 starts in a row that never reach the minute: the
 * factory pictures go back by themselves. 3 healthy starts end the probation.
 *
 * Every division by a variable goes through ci_udiv: no compiler helper is needed (checked with llvm-nm -u).
 * Report: key=value lines in --out FILE; log: /var/opt/carimageplus/carimage.log (kept below 256 KB).
 */
#ifdef CI_HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#define CIT_DNAME(e) (((struct dirent*)(e))->d_name)
#define P_WAIT 0
static int spawnv(int mode, const char* path, char* const argv[]) { (void)mode; (void)path; (void)argv; return 0; }   /* PC: never mounts */
#else
typedef unsigned int size_t;
typedef int ssize_t;
typedef __builtin_va_list va_list;
#define va_start(a, b) __builtin_va_start(a, b)
#define va_end(a) __builtin_va_end(a)
int open(const char*, int, ...);
ssize_t read(int, void*, size_t);
ssize_t write(int, const void*, size_t);
int close(int);
int fsync(int);
int rename(const char*, const char*);
int unlink(const char*);
int mkdir(const char*, unsigned);
int access(const char*, int);
void* opendir(const char*);
void* readdir(void*);
int closedir(void*);
int snprintf(char*, size_t, const char*, ...);
int vsnprintf(char*, size_t, const char*, va_list);
size_t strlen(const char*);
int spawnv(int, const char*, char* const[]);
long time(long*);
void* localtime_r(const long*, void*);
void exit(int);
#define O_RDONLY 0
#define O_WRONLY 1
#define O_CREAT 0x100      /* QNX: 000400 */
#define O_TRUNC 0x200      /* QNX: 001000 */
#define O_APPEND 0x08      /* QNX: 000010 */
#define F_OK 0
#define W_OK 2
#define R_OK 4
#define P_WAIT 0
static const char* cit_dname(void* ent) {      /* QNX 6.5 struct dirent: name at 20 (64-bit ino) or 12 */
    const char* p = (const char*)ent;
    short len20 = *(const short*)(p + 18);
    short len12;
    if (len20 > 0 && len20 < 256 && strlen(p + 20) == (size_t)len20) return p + 20;
    len12 = *(const short*)(p + 10);
    if (len12 > 0 && len12 < 256 && strlen(p + 12) == (size_t)len12) return p + 12;
    return 0;
}
#define CIT_DNAME(e) cit_dname(e)
#endif

#include "../core/carimg.h"

#define CIT_VERSION "0.1.0"

/* ---------------------------------------------------------------------------------------------- paths (overridable on the PC) */
static char g_root[256] = "";            /* "" on the head unit; a test root on the PC */
static char P_RO[320], P_REPO[320], P_DATA[320], P_FACTORY[320], P_KIT[320], P_INI1[320], P_INI2[320], P_MOUNT[320];
static void cit_paths(void) {
    snprintf(P_RO, sizeof P_RO, "%s/opt/hmi/ID5/data/ro", g_root);
    snprintf(P_REPO, sizeof P_REPO, "%s/fs/sda0/repository/istep/opt/hmi/ID5/data/ro", g_root);
    snprintf(P_DATA, sizeof P_DATA, "%s/var/opt/carimageplus", g_root);
    snprintf(P_FACTORY, sizeof P_FACTORY, "%s/var/opt/carimageplus/factory", g_root);
    snprintf(P_KIT, sizeof P_KIT, "%s/opt/aa/hero-backup", g_root);
    snprintf(P_INI1, sizeof P_INI1, "%s/var/opt/conn/carplay/carplay.ini", g_root);
    snprintf(P_INI2, sizeof P_INI2, "%s/fs/sda1/opt/conn/carplay/carplay.ini", g_root);
    snprintf(P_MOUNT, sizeof P_MOUNT, "%s/fs/sda0", g_root);
}

/* ---------------------------------------------------------------------------------------------- small helpers */
static int cit_eq(const char* a, const char* b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static int cit_starts(const char* a, const char* p) {
    while (*p) if (*a++ != *p++) return 0;
    return 1;
}
static char cit_low(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
static int cit_contains_ci(const char* hay, const char* needle) {
    size_t n = strlen(needle), i, j;
    for (i = 0; hay[i]; ++i) {
        for (j = 0; j < n && hay[i + j] && cit_low(hay[i + j]) == cit_low(needle[j]); ++j) {}
        if (j == n) return 1;
    }
    return 0;
}
static int cit_memeq(const ci_u8* a, const ci_u8* b, ci_u32 n) {
    ci_u32 i;
    for (i = 0; i < n; ++i) if (a[i] != b[i]) return 0;
    return 1;
}
static void cit_copy(char* d, const char* s, size_t n) {
    size_t i = 0;
    if (!n) return;
    while (s[i] && i + 1 < n) { d[i] = s[i]; ++i; }
    d[i] = 0;
}

/* ---------------------------------------------------------------------------------------------- report and log */
static int g_out = -1;
static char g_logpath[340];
static void cit_write_all(int fd, const char* s, size_t n) {
    while (n) {
        ssize_t w = write(fd, s, n);
        if (w <= 0) return;
        s += w; n -= (size_t)w;
    }
}
static void kv(const char* fmt, ...) {               /* one report line */
    char b[600];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(b, sizeof b - 1, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof b - 2) n = (int)sizeof b - 2;
    b[n++] = '\n';
    if (g_out >= 0) cit_write_all(g_out, b, (size_t)n);
}
static void lg(const char* fmt, ...) {               /* one log line, with the time */
    char b[700], t[32] = "";
    va_list ap;
    int n, fd;
    long now = time(0);
    int tmv[16];
    ci_memset(tmv, 0, sizeof tmv);
    if (localtime_r(&now, (void*)tmv)) snprintf(t, sizeof t, "%04d-%02d-%02d %02d:%02d:%02d ", tmv[5] + 1900, tmv[4] + 1, tmv[3], tmv[2], tmv[1], tmv[0]);
    n = snprintf(b, sizeof b, "%s", t);
    va_start(ap, fmt);
    n += vsnprintf(b + n, sizeof b - (size_t)n - 1, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof b - 2) n = (int)sizeof b - 2;
    b[n++] = '\n';
    fd = open(g_logpath, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { cit_write_all(fd, b, (size_t)n); close(fd); }
}

/* ---------------------------------------------------------------------------------------------- files */
#define CIT_MAXFILE (32u * 1024u * 1024u)
static ci_u8* cit_read(const char* path, ci_u32* n) {
    int fd = open(path, O_RDONLY);
    ci_u32 cap = 1u << 16, tot = 0;
    ci_u8* b;
    if (fd < 0) return 0;
    b = (ci_u8*)ci_malloc(cap);
    if (!b) { close(fd); return 0; }
    for (;;) {
        ssize_t r;
        if (tot == cap) {
            ci_u8* nb;
            if (cap >= CIT_MAXFILE) { ci_free(b); close(fd); return 0; }
            nb = (ci_u8*)ci_malloc(cap * 2);
            if (!nb) { ci_free(b); close(fd); return 0; }
            ci_memcpy(nb, b, tot);
            ci_free(b);
            b = nb;
            cap *= 2;
        }
        r = read(fd, b + tot, cap - tot);
        if (r < 0) { ci_free(b); close(fd); return 0; }
        if (r == 0) break;
        tot += (ci_u32)r;
    }
    close(fd);
    *n = tot;
    return b;
}
static int cit_write_file(const char* path, const ci_u8* d, ci_u32 n) {    /* plain write (data folder) */
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    ci_u32 done = 0;
    if (fd < 0) return -1;
    while (done < n) {
        ssize_t w = write(fd, d + done, n - done);
        if (w <= 0) { close(fd); return -1; }
        done += (ci_u32)w;
    }
    if (fsync(fd) != 0) { close(fd); return -1; }
    return close(fd);
}
static int cit_same_file(const char* path, const ci_u8* d, ci_u32 n) {
    ci_u32 m = 0;
    ci_u8* b = cit_read(path, &m);
    int same = b && m == n && cit_memeq(b, d, n);
    if (b) ci_free(b);
    return same;
}
/* safe replace: next to the target, flushed, read back, renamed over it (breaks the hard link, never writes into it) */
static int cit_replace(const char* path, const ci_u8* d, ci_u32 n) {
    char tmp[600];
    snprintf(tmp, sizeof tmp, "%s.cip-new", path);
    unlink(tmp);
    if (cit_write_file(tmp, d, n) != 0) { unlink(tmp); return -1; }
    if (!cit_same_file(tmp, d, n)) { unlink(tmp); return -2; }
    if (rename(tmp, path) != 0) { unlink(tmp); return -3; }
    if (!cit_same_file(path, d, n)) return -4;
    return 0;
}
static void cit_mkdirs(const char* path) {           /* mkdir -p */
    char b[400];
    size_t i;
    cit_copy(b, path, sizeof b);
    for (i = 1; b[i]; ++i)
        if (b[i] == '/') { b[i] = 0; mkdir(b, 0755); b[i] = '/'; }
    mkdir(b, 0755);
}

/* ---------------------------------------------------------------------------------------------- the series */
static char g_series[8] = "", g_series_from[160] = "";
static int cit_series_from_ini(const char* path) {
    ci_u32 n = 0, i = 0;
    ci_u8* b = cit_read(path, &n);
    if (!b) return 0;
    while (i < n) {
        ci_u32 s = i, e;
        while (i < n && b[i] != '\n') ++i;
        e = i;
        if (i < n) ++i;
        /* "Model=" and at least the 3 characters of the series: "Model=F60" alone is a valid line too (9 characters) */
        if (e - s >= 9 && b[s] == 'M' && b[s + 1] == 'o' && b[s + 2] == 'd' && b[s + 3] == 'e' && b[s + 4] == 'l' && b[s + 5] == '=') {
            const ci_u8* v = b + s + 6;
            ci_u8 after = (s + 9 < e) ? v[3] : 0;
            /* F60, G30, I12: a letter and two digits (as MTools), then the end of the line or a character that is not a
               letter or a digit ("Model=F60-NBTEvo-0717", "Model=F60\r"); "Model=F601" is not a series */
            if (((v[0] >= 'A' && v[0] <= 'Z')) && v[1] >= '0' && v[1] <= '9' && v[2] >= '0' && v[2] <= '9'
                && !((after >= '0' && after <= '9') || (after >= 'A' && after <= 'Z') || (after >= 'a' && after <= 'z'))) {
                ci_u32 k, l = e - s - 6;
                g_series[0] = (char)v[0]; g_series[1] = (char)v[1]; g_series[2] = (char)v[2]; g_series[3] = 0;
                if (l > 60) l = 60;
                k = (ci_u32)snprintf(g_series_from, sizeof g_series_from, "%s: Model=", path);
                for (i = 0; i < l && k + 1 < sizeof g_series_from; ++i) {
                    char c = (char)v[i];
                    g_series_from[k++] = (c >= 32 && c < 127) ? c : '?';
                }
                g_series_from[k] = 0;
                ci_free(b);
                return 1;
            }
        }
    }
    ci_free(b);
    return 0;
}

/* ---------------------------------------------------------------------------------------------- the targets */
#define CIT_MAXT 16
typedef struct {
    char rel[260];          /* path below data/ro */
    char key[260];          /* rel with / turned into _ (name of the factory copy) */
    ci_u32 w, h;
    ci_u8* factory; ci_u32 factory_n; char factory_from[16];
    int state;              /* 0 original, 1 changed, 2 unknown */
    ci_box car;
    int repo_differs;
} cit_target;
static cit_target g_t[CIT_MAXT];
static int g_nt = 0;

static void cit_walk(const char* dir, const char* rel, int depth) {
    void* d;
    void* e;
    if (depth > 12 || g_nt >= CIT_MAXT) return;
    d = opendir(dir);
    if (!d) return;
    while ((e = readdir(d)) != 0 && g_nt < CIT_MAXT) {
        const char* name = CIT_DNAME(e);
        char full[600], r[600];
        size_t ln;
        if (!name || name[0] == '.') continue;
        if (depth == 0 && cit_eq(name, "Plugins")) continue;
        snprintf(full, sizeof full, "%s/%s", dir, name);
        snprintf(r, sizeof r, "%s%s%s", rel, rel[0] ? "/" : "", name);
        ln = strlen(name);
        if (ln > 4 && cit_low(name[ln - 4]) == '.' && cit_low(name[ln - 3]) == 'p' && cit_low(name[ln - 2]) == 'n' && cit_low(name[ln - 1]) == 'g') {
            char lowser[8];
            int i;
            for (i = 0; g_series[i] && i < 7; ++i) lowser[i] = cit_low(g_series[i]);
            lowser[i] = 0;
            if (cit_contains_ci(r, "hero") && cit_contains_ci(name, lowser) && strlen(r) < sizeof g_t[0].rel) {
                cit_target* t = &g_t[g_nt++];
                ci_memset(t, 0, sizeof *t);
                cit_copy(t->rel, r, sizeof t->rel);
                cit_copy(t->key, r, sizeof t->key);
                for (i = 0; t->key[i]; ++i) if (t->key[i] == '/') t->key[i] = '_';
            }
        } else if (!cit_contains_ci(name, ".")) {
            cit_walk(full, r, depth + 1);              /* the folders of the HMI have no dot in their name; files do */
        }
    }
    closedir(d);
}
/* the bytes of the factory picture of a target, with where they came from; 0 if none is a valid PNG of its size */
static int cit_factory(cit_target* t, const ci_u8* cur, ci_u32 cur_n) {
    char p[700];
    const char* base = t->rel;
    const char* s;
    ci_u32 n;
    ci_u8* b;
    int k;
    for (s = t->rel; *s; ++s) if (*s == '/') base = s + 1;
    for (k = 0; k < 4; ++k) {
        b = 0; n = 0;
        if (k == 0) { snprintf(p, sizeof p, "%s/%s", P_FACTORY, t->key); b = cit_read(p, &n); }
        if (k == 1) { snprintf(p, sizeof p, "%s/%s", P_KIT, base); b = cit_read(p, &n); }
        if (k == 2) { snprintf(p, sizeof p, "%s/%s", P_REPO, t->rel); b = cit_read(p, &n); }
        if (k == 3 && cur) { b = (ci_u8*)ci_malloc(cur_n); if (b) { ci_memcpy(b, cur, cur_n); n = cur_n; } }
        if (b) {
            ci_u32 w, h; int dep, ct, il;
            if (ci_png_info(b, n, &w, &h, &dep, &ct, &il) == CI_OK && w == t->w && h == t->h) {
                ci_img im;
                if (ci_png_decode(b, n, &im) == CI_OK) {
                    if (!ci_bbox(&im, CI_SOLID, &t->car)) { t->car.x0 = 0; t->car.y0 = 0; t->car.x1 = w; t->car.y1 = h; }
                    ci_free(im.px);
                    t->factory = b; t->factory_n = n;
                    cit_copy(t->factory_from, k == 0 ? "backup" : k == 1 ? "kit-auto-hero" : k == 2 ? "repository" : "in-uso", sizeof t->factory_from);
                    return 1;
                }
            }
            ci_free(b);
        }
    }
    return 0;
}
static int scan_targets(void) {
    int i;
    char p[700];
    g_nt = 0;
    cit_walk(P_RO, "", 0);
    for (i = 0; i < g_nt; ++i) {
        cit_target* t = &g_t[i];
        ci_u32 n = 0, w = 0, h = 0;
        int dep, ct, il;
        ci_u8* cur;
        snprintf(p, sizeof p, "%s/%s", P_RO, t->rel);
        cur = cit_read(p, &n);
        t->state = 2;
        if (cur && ci_png_info(cur, n, &w, &h, &dep, &ct, &il) == CI_OK) { t->w = w; t->h = h; }
        if (t->w && cit_factory(t, cur, n)) {
            t->state = (cur && n == t->factory_n && cit_memeq(cur, t->factory, n)) ? 0 : 1;
            if (!cit_starts(t->factory_from, "repo")) {
                ci_u32 rn = 0;
                ci_u8* r;
                snprintf(p, sizeof p, "%s/%s", P_REPO, t->rel);
                r = cit_read(p, &rn);
                if (r) { t->repo_differs = !(rn == t->factory_n && cit_memeq(r, t->factory, rn)); ci_free(r); }
            }
        }
        if (cur) ci_free(cur);
    }
    return g_nt;
}
static void report_targets(void) {
    int i;
    kv("series=%s", g_series);
    kv("series_from=%s", g_series_from);
    kv("targets=%d", g_nt);
    for (i = 0; i < g_nt; ++i) {
        cit_target* t = &g_t[i];
        kv("t%d.rel=%s", i, t->rel);
        kv("t%d.size=%ux%u", i, t->w, t->h);
        kv("t%d.state=%s", i, t->state == 0 ? "originale" : t->state == 1 ? "modificata" : "sconosciuta");
        kv("t%d.factory=%s", i, t->factory ? t->factory_from : "nessuna");
        kv("t%d.car=%u,%u,%u,%u", i, t->car.x0, t->car.y0, t->car.x1, t->car.y1);
        if (t->repo_differs) kv("t%d.note=la copia nel repository e' diversa dall'originale salvato", i);
    }
}

/* ---------------------------------------------------------------------------------------------- writing the system partition */
static int g_was_ro = -1;
static int cit_writable(void) {
    return access(P_RO, W_OK) == 0;
}
static int cit_mount(const char* opt) {
    char* argv[4];
    char a0[] = "/bin/mount", a1[8], a2[64];
    int r;
    cit_copy(a1, opt, sizeof a1);
    cit_copy(a2, P_MOUNT, sizeof a2);
    argv[0] = a0; argv[1] = a1; argv[2] = a2; argv[3] = 0;
    if (g_root[0]) return 0;                          /* PC tests: the test root is always writable */
    r = spawnv(P_WAIT, "/bin/mount", argv);
    lg("mount %s %s -> %d", opt, P_MOUNT, r);
    return r;
}
static int open_system(void) {
    if (cit_writable()) { g_was_ro = 0; return 1; }
    g_was_ro = 1;
    cit_mount("-uw");
    if (!cit_writable()) { lg("system partition still read only after mount -uw"); return 0; }
    return 1;
}
static int close_system(void) {
    if (g_was_ro != 1) return 1;
    cit_mount("-ur");
    g_was_ro = -1;
    return !cit_writable();
}

/* ---------------------------------------------------------------------------------------------- probation */
static void probation_paths(char* p, size_t n) { snprintf(p, n, "%s/probation", P_DATA); }
static void probation_write(int pending, int healthy) {
    char p[400], b[40];
    int n;
    probation_paths(p, sizeof p);
    n = snprintf(b, sizeof b, "%d %d\n", pending, healthy);
    cit_write_file(p, (const ci_u8*)b, (ci_u32)n);
}
static int probation_read(int* pending, int* healthy) {
    char p[400];
    ci_u32 n = 0, i = 0;
    ci_u8* b;
    probation_paths(p, sizeof p);
    b = cit_read(p, &n);
    if (!b) return 0;
    *pending = 0; *healthy = 0;
    while (i < n && b[i] >= '0' && b[i] <= '9') *pending = *pending * 10 + (b[i++] - '0');
    while (i < n && b[i] == ' ') ++i;
    while (i < n && b[i] >= '0' && b[i] <= '9') *healthy = *healthy * 10 + (b[i++] - '0');
    ci_free(b);
    return 1;
}

/* ---------------------------------------------------------------------------------------------- commands */
static int do_restore(int automatic) {
    int i, done = 0, fails = 0;
    if (!open_system()) { kv("result=error"); kv("message=non riesco a rendere scrivibile la partizione di sistema (mount -uw)"); return 14; }
    for (i = 0; i < g_nt; ++i) {
        cit_target* t = &g_t[i];
        char p[700];
        int r;
        if (!t->factory || t->state == 0) continue;
        snprintf(p, sizeof p, "%s/%s", P_RO, t->rel);
        r = cit_replace(p, t->factory, t->factory_n);
        lg("restore %s from %s: %d", t->rel, t->factory_from, r);
        if (r) ++fails; else { ++done; t->state = 0; }
    }
    if (!close_system()) lg("system partition left writable (a restart fixes it)");
    {
        char p[400];
        probation_paths(p, sizeof p);
        if (!fails) unlink(p);
    }
    kv("result=%s", fails ? "error" : "ok");
    kv("restored=%d", done);
    kv("message=%s", fails ? "ripristino non riuscito per alcune immagini: vedi il log" :
                     done ? (automatic ? "immagini di fabbrica rimesse in automatico (avvii brevi dopo il cambio)" : "immagini di fabbrica rimesse: riavvia la testata per vederle")
                          : "le immagini sono gia' quelle di fabbrica");
    return fails ? 16 : 0;
}

/* prepare: SRC -> DIR/t<i>.png for every target, DIR/preview.png, DIR/prepared.txt */
static int do_prepare(const char* src, const char* dir, const char* mode) {
    ci_u32 n = 0, i;
    ci_u8* b = cit_read(src, &n);
    ci_img im;
    int r, ok = 0, transparent;
    char p[700];
    char manifest[4096];
    int mn = 0;
    ci_u32 sw, sh;
    if (!b) { kv("result=error"); kv("message=non riesco a leggere %s (al massimo 32 MB)", src); return 10; }
    r = ci_png_decode(b, n, &im);
    ci_free(b);
    if (r) { kv("result=error"); kv("message=%s", ci_error_text(r)); return 11; }
    sw = im.w; sh = im.h;
    transparent = ci_transparent(&im);
    kv("src.size=%ux%u", sw, sh);
    kv("src.transparent=%d", transparent);
    cit_mkdirs(dir);
    manifest[0] = 0;
    for (i = 0; i < (ci_u32)g_nt; ++i) {
        cit_target* t = &g_t[i];
        ci_img out;
        ci_u8* png = 0;
        ci_u32 pn = 0;
        const char* how;
        out.px = 0;
        if (!t->factory) { kv("t%u.result=nessuna immagine di fabbrica: saltata", i); continue; }
        if (cit_eq(mode, "auto") && sw == t->w && sh == t->h && !transparent) {
            /* the right size but no transparent background: the tile would show a box instead of the car. Only
               --mode exact puts it in as it is */
            kv("t%u.result=%s", i, ci_error_text(CI_E_OPAQUE));
            continue;
        }
        if ((cit_eq(mode, "exact") || cit_eq(mode, "auto")) && sw == t->w && sh == t->h) {
            how = "esatta";
            out.w = sw; out.h = sh; out.px = (ci_u8*)ci_malloc(sw * sh * 4);
            if (!out.px) { kv("t%u.result=%s", i, ci_error_text(CI_E_MEMORY)); continue; }
            ci_memcpy(out.px, im.px, sw * sh * 4);
        } else if (cit_eq(mode, "exact")) {
            kv("t%u.result=misure diverse: servono %ux%u (l'immagine e' %ux%u)", i, t->w, t->h, sw, sh);
            continue;
        } else {
            how = "adattata";
            r = ci_fit(&im, &t->car, t->w, t->h, &out);
            if (r) { kv("t%u.result=%s", i, ci_error_text(r)); continue; }
        }
        r = ci_png_encode(&out, &png, &pn);
        ci_free(out.px);
        if (r) { kv("t%u.result=%s", i, ci_error_text(r)); continue; }
        snprintf(p, sizeof p, "%s/t%u.png", dir, i);
        if (cit_write_file(p, png, pn) != 0) { ci_free(png); kv("t%u.result=scrittura in %s non riuscita", i, dir); continue; }
        kv("t%u.result=ok", i);
        kv("t%u.mode=%s", i, how);
        kv("t%u.bytes=%u", i, pn);
        mn += snprintf(manifest + mn, sizeof manifest - (size_t)mn, "t%u.png %u %08x %s\n", i, pn, ci_crc(0, png, pn), t->rel);
        ci_free(png);
        ++ok;
    }
    ci_free(im.px);
    snprintf(p, sizeof p, "%s/prepared.txt", dir);
    cit_write_file(p, (const ci_u8*)manifest, (ci_u32)mn);
    /* the preview for the iDrive page: up to two different pictures (not the plug-in hybrid copies) side by side */
    {
        ci_img pv;
        ci_u32 x, k = 0, shown[2] = {0, 0}, nshown = 0;
        pv.w = 1040; pv.h = 270;
        pv.px = (ci_u8*)ci_malloc(pv.w * pv.h * 4);
        if (pv.px) {
            for (x = 0; x < pv.w * pv.h; ++x) {
                ci_u32 y = ci_udiv(x, pv.w);
                pv.px[x * 4] = (ci_u8)(18 + ci_udiv(y * 24, pv.h)); pv.px[x * 4 + 1] = (ci_u8)(40 + ci_udiv(y * 30, pv.h));
                pv.px[x * 4 + 2] = (ci_u8)(58 + ci_udiv(y * 32, pv.h)); pv.px[x * 4 + 3] = 255;
            }
            for (i = 0; i < (ci_u32)g_nt && nshown < 2; ++i)
                if (!cit_contains_ci(g_t[i].rel, "phev")) { shown[nshown++] = i; }
            for (k = 0; k < nshown; ++k) {
                ci_u32 pn2 = 0;
                ci_u8* d2;
                ci_img one;
                snprintf(p, sizeof p, "%s/t%u.png", dir, shown[k]);
                d2 = cit_read(p, &pn2);
                if (d2 && ci_png_decode(d2, pn2, &one) == CI_OK) {
                    int ox = nshown == 1 ? (int)(pv.w - one.w) / 2 : (int)(k * 528) + 4;
                    ci_blend(&pv, &one, ox, (int)(pv.h - one.h) / 2);
                    ci_free(one.px);
                }
                if (d2) ci_free(d2);
            }
            {
                /* the page of the plugin has 346 px of height under the title: the preview is reduced to 860x223
                   to leave room for two rows under it */
                ci_u8* png = 0;
                ci_u32 pn = 0;
                ci_img small;
                ci_box all;
                all.x0 = 0; all.y0 = 0; all.x1 = pv.w; all.y1 = pv.h;
                if (ci_resample(&pv, &all, 860, 223, &small) == CI_OK) {
                    ci_free(pv.px);
                    pv = small;
                }
                if (pv.w == 860 && ci_png_encode(&pv, &png, &pn) == CI_OK) {
                    snprintf(p, sizeof p, "%s/preview.png", dir);
                    if (cit_write_file(p, png, pn) == 0) kv("preview=%s", p);
                    ci_free(png);
                }
            }
            ci_free(pv.px);
        }
    }
    kv("prepared=%d", ok);
    if (!ok) { kv("result=error"); kv("message=nessuna immagine preparata"); return 11; }
    kv("result=ok");
    kv("message=%d immagini pronte", ok);
    return 0;
}

static int do_apply(const char* dir) {
    char p[700], line[700];
    ci_u32 mn = 0, i = 0;
    ci_u8* m;
    int done = 0, fails = 0, k;
    ci_u8* data[CIT_MAXT];
    ci_u32 dn[CIT_MAXT];
    int which[CIT_MAXT];
    int nd = 0;
    snprintf(p, sizeof p, "%s/prepared.txt", dir);
    m = cit_read(p, &mn);
    if (!m || !mn) { kv("result=error"); kv("message=nessuna immagine preparata in %s", dir); if (m) ci_free(m); return 18; }
    /* every prepared file is read and checked against the manifest before anything is touched */
    while (i < mn && nd < CIT_MAXT) {
        ci_u32 s = i, e, len = 0, crc = 0;
        char name[32], rel[300];
        int f = 0, t;
        while (i < mn && m[i] != '\n') ++i;
        e = i;
        if (i < mn) ++i;
        if (e - s >= sizeof line) continue;
        ci_memcpy(line, m + s, e - s);
        line[e - s] = 0;
        /* "t<i>.png <len> <crc hex> <rel>" */
        {
            char* q = line;
            int j = 0;
            while (*q && *q != ' ' && j < 31) name[j++] = *q++;
            name[j] = 0;
            if (*q == ' ') ++q;
            while (*q >= '0' && *q <= '9') len = len * 10 + (ci_u32)(*q++ - '0');
            if (*q == ' ') ++q;
            for (j = 0; j < 8 && *q; ++j, ++q) {
                char c = cit_low(*q);
                crc = (crc << 4) | (ci_u32)(c >= 'a' ? c - 'a' + 10 : c - '0');
            }
            if (*q == ' ') ++q;
            cit_copy(rel, q, sizeof rel);
        }
        for (t = 0; t < g_nt; ++t) if (cit_eq(g_t[t].rel, rel)) { f = 1; break; }
        if (!f) { kv("result=error"); kv("message=l'immagine preparata per %s non corrisponde a questa auto", rel); ci_free(m); return 12; }
        snprintf(p, sizeof p, "%s/%s", dir, name);
        data[nd] = cit_read(p, &dn[nd]);
        if (!data[nd] || dn[nd] != len || ci_crc(0, data[nd], dn[nd]) != crc) {
            kv("result=error"); kv("message=%s cambiato o rovinato dopo la preparazione", name);
            ci_free(m);
            for (k = 0; k <= nd; ++k) if (data[k]) ci_free(data[k]);
            return 11;
        }
        {   /* once more the full check of the picture and its size */
            ci_img im;
            if (ci_png_decode(data[nd], dn[nd], &im) != CI_OK || im.w != g_t[t].w || im.h != g_t[t].h) {
                if (im.px) ci_free(im.px);
                kv("result=error"); kv("message=%s non e' un PNG valido delle misure giuste", name);
                ci_free(m);
                for (k = 0; k <= nd; ++k) if (data[k]) ci_free(data[k]);
                return 11;
            }
            ci_free(im.px);
        }
        which[nd] = t;
        ++nd;
    }
    ci_free(m);
    /* factory copies first (data partition), then the probation, then the system pictures */
    cit_mkdirs(P_FACTORY);
    for (k = 0; k < nd; ++k) {
        cit_target* t = &g_t[which[k]];
        snprintf(p, sizeof p, "%s/%s", P_FACTORY, t->key);
        if (access(p, F_OK) != 0 && (cit_write_file(p, t->factory, t->factory_n) != 0 || !cit_same_file(p, t->factory, t->factory_n))) {
            kv("result=error"); kv("message=copia di sicurezza dell'immagine di fabbrica non riuscita: non cambio niente");
            for (k = 0; k < nd; ++k) ci_free(data[k]);
            return 13;
        }
    }
    probation_write(0, 0);
    if (!open_system()) {
        kv("result=error"); kv("message=non riesco a rendere scrivibile la partizione di sistema (mount -uw): non cambio niente");
        for (k = 0; k < nd; ++k) ci_free(data[k]);
        return 14;
    }
    for (k = 0; k < nd; ++k) {
        cit_target* t = &g_t[which[k]];
        int r;
        snprintf(p, sizeof p, "%s/%s", P_RO, t->rel);
        if (cit_same_file(p, data[k], dn[k])) { ++done; continue; }
        r = cit_replace(p, data[k], dn[k]);
        lg("apply %s (%u bytes): %d", t->rel, dn[k], r);
        if (r) {
            ++fails;
            if (r == -4) cit_replace(p, t->factory, t->factory_n);   /* the renamed file did not read back: factory */
        } else {
            ++done;
        }
    }
    for (k = 0; k < nd; ++k) ci_free(data[k]);
    if (!close_system()) lg("system partition left writable (a restart fixes it)");
    kv("installed=%d", done);
    if (fails) { kv("result=error"); kv("message=%d immagini non scritte: vedi il log (le altre sono cambiate)", fails); return 15; }
    kv("result=ok");
    kv("message=%d immagini cambiate: riavvia la testata per vederle (tasto power 30 s)", done);
    return 0;
}

static int fine(int r) {
    kv("exit=%d", r);
    kv("done=1");
    if (g_out >= 0) close(g_out);
    g_out = -1;
    return r;
}

static int parse_args(int argc, char** argv, const char** a1, const char** a2, const char** mode, const char** out) {
    int i, pos = 0;
    for (i = 2; i < argc; ++i) {
        if (cit_eq(argv[i], "--series") && i + 1 < argc) { cit_copy(g_series, argv[++i], sizeof g_series); cit_copy(g_series_from, "--series", sizeof g_series_from); }
        else if (cit_eq(argv[i], "--mode") && i + 1 < argc) *mode = argv[++i];
        else if (cit_eq(argv[i], "--out") && i + 1 < argc) *out = argv[++i];
        else if (cit_eq(argv[i], "--root") && i + 1 < argc) cit_copy(g_root, argv[++i], sizeof g_root);
        else if (argv[i][0] != '-' && pos == 0) { *a1 = argv[i]; pos = 1; }
        else if (argv[i][0] != '-' && pos == 1) { *a2 = argv[i]; pos = 2; }
        else return 0;
    }
    return 1;
}

int main(int argc, char** argv) {
    const char *a1 = 0, *a2 = 0, *mode = "auto", *out = 0;
    const char* cmd;
    int r = 0;
    if (argc < 2) return 2;
    cmd = argv[1];
    if (!parse_args(argc, argv, &a1, &a2, &mode, &out)) return 2;
    cit_paths();
    cit_mkdirs(P_DATA);
    snprintf(g_logpath, sizeof g_logpath, "%s/carimage.log", P_DATA);
    {   /* keep the log below 256 KB */
        ci_u32 n = 0;
        ci_u8* b = cit_read(g_logpath, &n);
        if (b) { if (n > 256u * 1024u) unlink(g_logpath); ci_free(b); }
    }
    if (out) g_out = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    kv("tool=carimage-tool " CIT_VERSION);
    kv("command=%s", cmd);
    lg("carimage-tool %s %s %s %s", CIT_VERSION, cmd, a1 ? a1 : "", a2 ? a2 : "");

    if (cit_eq(cmd, "healthy")) {
        int pending, healthy;
        if (probation_read(&pending, &healthy)) {
            ++healthy;
            if (healthy >= 3) { char p[400]; probation_paths(p, sizeof p); unlink(p); lg("probation over: 3 healthy starts"); }
            else probation_write(0, healthy);
        }
        kv("result=ok");
        return fine(0);
    }
    if (cit_eq(cmd, "started")) {
        int pending, healthy;
        if (!probation_read(&pending, &healthy)) {        /* no new picture on probation: nothing to do, no scan */
            kv("result=ok");
            return fine(0);
        }
        ++pending;
        lg("probation: start %d without reaching a minute", pending);
        if (pending < 3) {
            probation_write(pending, healthy);
            kv("result=ok");
            return fine(0);
        }
        lg("probation: 3 short starts in a row, factory pictures back");
    }
    if (!g_series[0] && !cit_series_from_ini(P_INI1) && !cit_series_from_ini(P_INI2)) {
        kv("result=error");
        kv("message=telaio dell'auto non trovato in carplay.ini (riga Model=)");
        lg("series not found");
        return fine(12);
    }
    scan_targets();
    report_targets();
    kv("system_writable=%d", cit_writable());
    lg("series %s (%s), %d pictures", g_series, g_series_from, g_nt);
    if (g_nt == 0) {
        kv("result=error");
        kv("message=nessuna immagine dell'auto %s trovata nell'HMI", g_series);
        return fine(12);
    }
    if (cit_eq(cmd, "scan")) {
        kv("result=ok");
    } else if (cit_eq(cmd, "started")) {
        r = do_restore(1);
        r = r ? r : 20;
    } else if (cit_eq(cmd, "prepare") && a1 && a2) {
        r = do_prepare(a1, a2, mode);
    } else if (cit_eq(cmd, "apply") && a1) {
        r = do_apply(a1);
    } else if (cit_eq(cmd, "restore")) {
        r = do_restore(0);
    } else {
        kv("result=error");
        kv("message=comando sconosciuto");
        r = 2;
    }
    lg("end %s: %d", cmd, r);
    return fine(r);
}
