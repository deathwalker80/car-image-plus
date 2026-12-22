/* carimage-tool - Car Image Plus on the head unit (hu-omap, QNX 6.5 ARM): finds the pictures of the car of THIS car,
 * prepares new ones from a PNG (checked, fitted to the factory car's place or kept as they are) and installs them,
 * or puts the factory ones back. Started by the plugin in MINI Connected / ConnectedDrive and, over SSH, by the
 * Windows program: both use the very same code (core/carimg.h).
 *
 *   carimage-tool scan    [--series S] [--thumbs OUTDIR [--pngdir DIR]] --out FILE
 *                         (--thumbs: 63x54 thumbnails of the car now, OUTDIR/_auto.png, and of every PNG of DIR)
 *   carimage-tool prepare SRC.png DIR [--small SRC2.png] [--mode auto|fit|exact] [--series S] --out FILE
 *   carimage-tool apply   DIR [--series S] --out FILE
 *   carimage-tool restore [--series S] --out FILE
 *   carimage-tool gallery DIR [--series S] --out FILE   (factory pictures of the other cars in the head unit)
 *   carimage-tool started   (the HMI started: probation count, see below)
 *   carimage-tool healthy   (the HMI has run for a minute)
 *   carimage-tool reboot  --out FILE   (restarts the iDrive, see below)
 *   --lang en: the texts of the report in English (Italian without it)
 *
 * Which pictures: the car's series is read from the "Model=" line of the CarPlay settings the head unit writes from
 * its coding (/var/opt/conn/carplay/carplay.ini, e.g. Model=F60-NBTEvo-...; the same source CalgonDD's MTools uses).
 * Every PNG of the HMI (/opt/hmi/ID5/data/ro, not Plugins) with "hero" in its path and the series in its name is a
 * target: on a MINI F60 the "La mia MINI" tile, 2DWidgets/Hero/512x256/Hero_ID6_F60/id6_f60*_herographic.png and
 * id6_f60*_smallherographic.png; on a BMW the "My vehicle" picture, Domains/Main/Heroes/hero_myvehicle_F22/
 * id6hero_f22.png (378 x 243); on the iDrive 5 style also mini/id5/.../hauptmenu_preview_mein_mini_car_f60.png.
 * Only <brand>/<style>/assetDB is walked. Each new picture is made for the size and the car position of its own
 * target, from the one PNG: kept as it is only where its car stands where the factory car stands (the big tile, with a
 * 512x256 PNG of the big tile); fitted everywhere else (the small tile is made from the same PNG).
 *
 * Factory pictures: the first time a target is changed its factory file is saved in /var/opt/carimageplus/factory/.
 * Where the factory file comes from, in this order: that copy; the copy of the "auto-hero 1" kit (/opt/aa/hero-backup,
 * 9/11/2026); the update repository (/fs/sda0/repository/istep/...); the file in use (first change only).
 * A file of the HMI is never written in place: the new one is written next to it (.cip-new), flushed, read back and
 * checked, then renamed over the old one, so a power cut leaves the old or the new picture, never half a file. Where
 * the files are hard links to the repository copies (nbt-evo-toolkit) the repository copy stays the factory one; where
 * /opt is a link to the repository (emulator) the repository copy changes with it.
 *
 * Writing: /fs/sda0 is read only in normal use. Whether it is writable is tried by creating and removing a file in the
 * folder of the pictures (access() says yes to root on a read-only partition). If it is not, it is made writable with
 * "/bin/mount -uw /fs/sda0" only for the writes and made read only again with "/bin/mount -ur /fs/sda0" (proved in the
 * emulator, request 1935). If it is already writable (remounted over SSH), it is left as it is.
 *
 * Probation (as MTools): a new picture starts on probation (/var/opt/carimageplus/probation). The plugin runs
 * "started" at every HMI start and "healthy" after a minute. 3 starts in a row that never reach the minute: the
 * factory pictures go back by themselves. 3 healthy starts end the probation.
 *
 * Restart ("reboot", the row "Restart iDrive" of the plugin and the button of the Windows program): the unit's own
 * command /opt/car/bin/OnOffDSICommander appreset (or /opt/core/bin/...): it starts the applications of the head unit
 * again, HMI included, and the HMI reads its pictures at the start. The same command MTools (its author ran it in his
 * car, from the plugin), iDriveDeck and nbt-evo-toolkit use to show a new picture; "ecureset" (NBT-AAD), the whole
 * reset of the unit, was never seen in a car. nbt-evo-toolkit: appreset empties /tmp, so a file put there first
 * (/tmp/carimageplus-reset, reported as marker=) tells the Windows program that the restart happened.
 * Refused while a change of the pictures runs (/var/opt/carimageplus/busy, written by apply and restore with their
 * pid) and while a software update runs (SwdlMaster / SwdlSlave in /proc/<pid>/exefile). The start of the HMI that ends
 * this way does not count as a short start for the probation. It gets the environment of carimage-tool: the plugin and
 * the Windows program give it the library folders MTools gives it, without LD_PRELOAD. Its output goes into the log.
 * Only libc functions already used on the car: open/close (fd 1 and 2 of the command are reopened on reboot-out.txt),
 * spawnv (as mount), sync (NBT-AAD), getpid (the plugin).
 *
 * BMW without a picture of its own (M2 F87, M3 F80, F10...): no file has its series in the name. The iDrive chooses
 * from its list <brand>/id6l/assetDB/resources.ptr: every bundle of START_MAIN_PADS_MYV_SIMPLEBC_GRAPHIC has the
 * numbers of the cars it is for (variantFlag), one is for every car not in its list (orNotVariantFlag). The same rule
 * is used here (M list, then BMW list, then the default one). Numbers read in the list of an F60 (HMI 2111).
 *
 * Gallery ("gallery DIR"): the factory pictures of the other cars of the same brand that the head unit has already
 * (big ones of the iDrive 6 style), with a thumbnail each in DIR; "prepare" takes the path of one like any other PNG.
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
/* PC: never mounts; for the restart it prints what it was given (into reboot-out.txt) and answers CIT_TEST_RESET_RC */
static int spawnv(int mode, const char* path, char* const argv[]) {
    const char* rc = getenv("CIT_TEST_RESET_RC");
    int i;
    (void)mode;
    if (!strstr(path, "OnOffDSICommander")) return 0;
    printf("fake %s", path);
    for (i = 1; argv[i]; ++i) printf(" %s", argv[i]);
    printf("\nenv PATH=%s\nenv LD_LIBRARY_PATH=%s\nenv LD_PRELOAD=%s\n", getenv("PATH") ? getenv("PATH") : "",
           getenv("LD_LIBRARY_PATH") ? getenv("LD_LIBRARY_PATH") : "", getenv("LD_PRELOAD") ? getenv("LD_PRELOAD") : "");
    fflush(stdout);
    return rc ? atoi(rc) : 0;
}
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
void sync(void);
int getpid(void);
long time(long*);
void* localtime_r(const long*, void*);
void exit(int);
#define O_RDONLY 0
#define O_WRONLY 1
#define O_CREAT 0x100      /* QNX: 000400 */
#define O_TRUNC 0x200      /* QNX: 001000 */
#define O_APPEND 0x08      /* QNX: 000010 */
#define F_OK 0
#define X_OK 1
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

/* texts for people (message, short, result, warning): Italian, or English with --lang en; keys and states never change */
static int g_en = 0;
#define TR(it, en) (g_en ? (en) : (it))
static const char* err_text(int e) { return g_en ? ci_error_text_en(e) : ci_error_text(e); }
static const char* err_short(int e) { return g_en ? ci_error_short_en(e) : ci_error_short(e); }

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
        /* the car pictures are in <brand>/<style>/assetDB/... (mini/id6l, mini/id5, bmw/id6l...): below the style folder
           only assetDB is walked (widgetasset with the 3D models is most of the HMI and has no hero pictures) */
        if (depth == 2 && !cit_eq(name, "assetDB")) continue;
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
/* the number the iDrive uses for a car in its resource lists. 1341-1381: the F series in alphabetical order (every one
   with a folder of its own checked in the lists of an F60, HMI 2111); the M and long versions from the bundle they
   share there with their base car (F80 with F30, F87 with F22...) */
static ci_u32 cit_car_number(const char* s) {
    static const char row[][4] = {"F01", "F02", "F03", "F04", "F06", "F07", "F10", "F11", "F12", "F13", "F15", "F16", "F18", "F20",
        "F21", "F22", "F23", "F25", "F26", "F30", "F31", "F32", "F33", "F34", "F35", "F36", "F45", "F46", "F47", "F48", "F49", "F54",
        "F55", "F56", "F57", "F60", "F80", "F82", "F83", "F85", "F86"};
    static const struct { char s[4]; ci_u32 n; } more[] = {{"G11", 2390}, {"G12", 2391}, {"F52", 2642}, {"G30", 2959}, {"G31", 2960},
        {"G38", 2961}, {"F87", 3227}, {"G08", 3519}, {"G20", 3523}, {"G21", 3524}, {"G28", 3529}, {"G29", 3530}, {"G32", 3532},
        {"G01", 3533}, {"G02", 3534}, {"F40", 3740}, {"F39", 3839}, {"F44", 3920}};
    ci_u32 i;
    for (i = 0; i < sizeof row / sizeof row[0]; ++i) if (cit_eq(s, row[i])) return 1341u + i;
    for (i = 0; i < sizeof more / sizeof more[0]; ++i) if (cit_eq(s, more[i].s)) return more[i].n;
    return 0;
}
static int cit_line_has(const char* l, const char* w) {          /* l starts with w */
    while (*w) if (*l++ != *w++) return 0;
    return 1;
}
static void cit_add_target(const char* rel) {
    cit_target* t;
    int i;
    if (g_nt >= CIT_MAXT || strlen(rel) >= sizeof g_t[0].rel) return;
    for (i = 0; i < g_nt; ++i) if (cit_eq(g_t[i].rel, rel)) return;
    t = &g_t[g_nt++];
    ci_memset(t, 0, sizeof *t);
    cit_copy(t->rel, rel, sizeof t->rel);
    cit_copy(t->key, rel, sizeof t->key);
    for (i = 0; t->key[i]; ++i) if (t->key[i] == '/') t->key[i] = '_';
}
/* the pictures of the bundle of the car tile for the car number (dflt 0), or of the default bundle (dflt 1), in the
   list of a brand; how many were added. Lines of the list: "resourcebundle {" and its "}" in the first column, its
   parts indented by 2; a variantFlag with an operation other than Or is not understood and its bundle is left out */
static int cit_from_list(const char* brand, ci_u32 number, int dflt) {
    char p[400], line[330], png[4][260];
    ci_u32 n = 0, i = 0;
    ci_u8* b;
    int np = 0, tile = 0, sec = 0, has_v = 0, has_n = 0, hit_v = 0, hit_n = 0, odd = 0, added = 0;
    snprintf(p, sizeof p, "%s/%s/id6l/assetDB/resources.ptr", P_RO, brand);
    b = cit_read(p, &n);
    if (!b) return 0;
    while (i < n && !added) {
        ci_u32 k = 0;
        const char* l = line;
        int ind = 0;
        while (i < n && b[i] != '\n') { if (k + 1 < sizeof line && b[i] != '\r') line[k++] = (char)b[i]; ++i; }
        ++i;
        line[k] = 0;
        while (*l == ' ') { ++l; ++ind; }
        if (ind == 0 && cit_line_has(l, "resourcebundle {")) {
            np = 0; tile = sec = has_v = has_n = hit_v = hit_n = odd = 0;
        } else if (ind == 0 && *l == '}') {
            int take = dflt ? (!has_v && !hit_n) : (has_v && hit_v);
            if (tile && !odd && take) {
                int j;
                for (j = 0; j < np; ++j) {
                    char full[700];
                    snprintf(full, sizeof full, "%s/%s", P_RO, png[j]);
                    if (access(full, F_OK) == 0) { cit_add_target(png[j]); ++added; }
                }
            }
        } else if (ind == 2) {
            sec = 0;
            if (cit_line_has(l, "variantFlag {")) { sec = 1; has_v = 1; }
            else if (cit_line_has(l, "orNotVariantFlag {")) { sec = 2; has_n = 1; }
            else if (cit_contains_ci(l, "variantflag")) odd = 1;
        } else if (sec && cit_line_has(l, "operation: ")) {
            if (!cit_line_has(l + 11, "TEVariantFlagOperation_Or")) odd = 1;
        } else if (sec && cit_line_has(l, "value: ")) {
            ci_u32 v = 0;
            for (l += 7; *l >= '0' && *l <= '9'; ++l) v = v * 10 + (ci_u32)(*l - '0');
            if (number && v == number) { if (sec == 1) hit_v = 1; else hit_n = 1; }
        } else if (cit_line_has(l, "id: \"START_MAIN_PADS_MYV_SIMPLEBC_GRAPHIC\"")) {
            tile = 1;
        } else if (cit_line_has(l, "file: \"") && np < 4) {
            ci_u32 m = 0;
            for (l += 7; *l && *l != '"' && m + 1 < sizeof png[0]; ++l) png[np][m++] = *l;
            png[np][m] = 0;
            if (m > 4 && cit_eq(png[np] + m - 4, ".png")) ++np;
        }
    }
    (void)has_n;
    ci_free(b);
    return added;
}
static const char* g_shared = "";                    /* brand of the list the pictures came from ("" by name) */
static void cit_shared_targets(void) {
    ci_u32 number = cit_car_number(g_series);
    if (number && cit_from_list("bmwm", number, 0)) g_shared = "bmwm";
    else if (number && cit_from_list("bmw", number, 0)) g_shared = "bmw";
    else if (cit_from_list("bmw", number, 1)) g_shared = "bmw, default";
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
    {   /* no picture of the iDrive 6 style with the name of this car: the one the iDrive shows instead */
        int id6 = 0;
        for (i = 0; i < g_nt; ++i) if (cit_contains_ci(g_t[i].rel, "/id6")) id6 = 1;
        if (!id6) cit_shared_targets();
    }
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
    if (g_shared[0]) kv("shared=%s", g_shared);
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


/* ---------------------------------------------------------------------------------------------- views of a picture */
/* the car of a picture (pixels with alpha > 16) cut out and fitted in maxw x maxh keeping its proportions */
static int cit_car_view(const ci_img* src, ci_u32 maxw, ci_u32 maxh, ci_img* out) {
    ci_box b;
    ci_u32 bw, bh, w, h;
    out->px = 0;
    if (!ci_bbox(src, 16, &b)) return CI_E_EMPTY;
    bw = b.x1 - b.x0; bh = b.y1 - b.y0;
    if (bw * maxh >= bh * maxw) { w = maxw; h = ci_muldiv(bh, maxw, bw); }
    else { h = maxh; w = ci_muldiv(bw, maxh, bh); }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    return ci_resample(src, &b, w, h, out);
}
/* the preview card is transparent: the iDrive page shows through it, so there is no box around the cars. cit_over puts
   a colour of alpha a over a pixel of straight alpha ("over" of Porter-Duff) */
static void cit_over(ci_u8* d, ci_u32 r, ci_u32 g, ci_u32 b, ci_u32 a) {
    ci_u32 da = d[3], oa, k;
    if (!a) return;
    if (a > 255) a = 255;
    oa = a + ci_udiv(da * (255u - a) + 127u, 255u);                 /* 1..255 */
    k = ci_udiv(da * (255u - a) + 127u, 255u);                      /* weight of the old colour, as alpha */
    d[0] = (ci_u8)ci_udiv(r * a + d[0] * k + oa / 2, oa);
    d[1] = (ci_u8)ci_udiv(g * a + d[1] * k + oa / 2, oa);
    d[2] = (ci_u8)ci_udiv(b * a + d[2] * k + oa / 2, oa);
    d[3] = (ci_u8)oa;
}
/* 1024 * (x^2/rx^2 + y^2/ry^2), in 1/4 of pixel (x, y, rx, ry already multiplied by 4) */
static ci_u32 cit_ell(int x, int y, ci_u32 rx2, ci_u32 ry2) {
    return ci_udiv((ci_u32)(x * x) * 1024u, rx2) + ci_udiv((ci_u32)(y * y) * 1024u, ry2);
}
/* a soft ellipse of colour rgb, alpha amax in the middle falling to 0 at the edge (glow behind a car, shadow under it) */
static void cit_soft(ci_img* dst, int cx, int cy, int rx, int ry, ci_u32 r, ci_u32 g, ci_u32 b, ci_u32 amax) {
    int x, y;
    if (rx < 2 || ry < 2) return;
    for (y = -ry; y <= ry; ++y) {
        int ty = cy + y;
        if (ty < 0 || ty >= (int)dst->h) continue;
        for (x = -rx; x <= rx; ++x) {
            int tx = cx + x;
            ci_u32 d, f;
            if (tx < 0 || tx >= (int)dst->w) continue;
            d = cit_ell(x, y, (ci_u32)(rx * rx), (ci_u32)(ry * ry));
            if (d >= 1024u) continue;
            f = 1024u - d;                                          /* smooth fall: f^2 */
            cit_over(dst->px + ((ci_u32)ty * dst->w + (ci_u32)tx) * 4, r, g, b, ci_udiv(amax * ((f * f) >> 10), 1024u));
        }
    }
}
/* the light ring under a car, as the cyan ring of the circle of the home of the iDrive: an ellipse line w px thick,
   antialiased (4x4 samples per pixel); brighter in front (bottom half) than behind */
static void cit_ring(ci_img* dst, int cx, int cy, int rx, int ry, int w, ci_u32 r, ci_u32 g, ci_u32 b) {
    int x, y;
    ci_u32 ox2 = (ci_u32)((rx * 4) * (rx * 4)), oy2 = (ci_u32)((ry * 4) * (ry * 4));
    ci_u32 ix2 = (ci_u32)(((rx - w) * 4) * ((rx - w) * 4)), iy2 = (ci_u32)(((ry - w) * 4) * ((ry - w) * 4));
    if (rx <= w + 1 || ry <= w + 1) return;
    for (y = -ry - 1; y <= ry + 1; ++y) {
        int ty = cy + y;
        if (ty < 0 || ty >= (int)dst->h) continue;
        for (x = -rx - 1; x <= rx + 1; ++x) {
            int tx = cx + x, sx, sy;
            ci_u32 n = 0, a, side;
            if (tx < 0 || tx >= (int)dst->w) continue;
            for (sy = 0; sy < 4; ++sy)
                for (sx = 0; sx < 4; ++sx) {
                    int X = x * 4 + sx - 2 + 1, Y = y * 4 + sy - 2 + 1;
                    if (cit_ell(X, Y, ox2, oy2) <= 1024u && cit_ell(X, Y, ix2, iy2) > 1024u) ++n;
                }
            if (!n) continue;
            /* behind (y < 0): 35%; in front: 100%, and both fade towards the sides */
            side = 1024u - ci_udiv((ci_u32)((x < 0 ? -x : x)) * 1024u, (ci_u32)rx + 1u);   /* 1024 middle, 0 at the ends */
            a = ci_udiv((y < 0 ? 90u : 255u) * n, 16u);
            a = ci_udiv(a * (256u + ((side * 768u) >> 10)), 1024u);                     /* 25% at the ends */
            cit_over(dst->px + ((ci_u32)ty * dst->w + (ci_u32)tx) * 4, r, g, b, a);
        }
    }
}
/* a picture of straight alpha over the card */
static void cit_put(ci_img* dst, const ci_img* src, int ox, int oy) {
    ci_u32 x, y;
    for (y = 0; y < src->h; ++y) {
        int ty = oy + (int)y;
        if (ty < 0 || ty >= (int)dst->h) continue;
        for (x = 0; x < src->w; ++x) {
            int tx = ox + (int)x;
            const ci_u8* s = src->px + (y * src->w + x) * 4;
            if (tx < 0 || tx >= (int)dst->w) continue;
            cit_over(dst->px + ((ci_u32)ty * dst->w + (ci_u32)tx) * 4, s[0], s[1], s[2], s[3]);
        }
    }
}

/* ---------------------------------------------------------------------------------------------- writing the system partition */
static int g_was_ro = -1;
/* the system partition is writable when a file can really be created in the folder of the pictures: access(W_OK)
   answers yes to root also on a read-only partition (emulator, request 1935, 2.1) */
static int cit_writable(void) {
    char p[400];
    int fd;
    snprintf(p, sizeof p, "%s/.cip-probe", P_RO);
    unlink(p);
    fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return 0;
    close(fd);
    unlink(p);
    return 1;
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

/* ---------------------------------------------------------------------------------------------- busy (apply, restore) */
/* /var/opt/carimageplus/busy holds the pid of the apply or restore running: a restart asked meanwhile is refused */
static int g_busy = 0;
static void busy_path(char* p, size_t n) { snprintf(p, n, "%s/busy", P_DATA); }
static void busy_set(void) {
    char p[400], b[24];
    int n;
    busy_path(p, sizeof p);
    n = snprintf(b, sizeof b, "%d\n", getpid());
    if (cit_write_file(p, (const ci_u8*)b, (ci_u32)n) == 0) g_busy = 1;
}
static void busy_clear(void) {
    char p[400];
    if (!g_busy) return;
    busy_path(p, sizeof p);
    unlink(p);
    g_busy = 0;
}

/* ---------------------------------------------------------------------------------------------- probation */
static void probation_paths(char* p, size_t n) { snprintf(p, n, "%s/probation", P_DATA); }
static void probation_write(int pending, int healthy) {
    char p[400], b[40];
    int n;
    probation_paths(p, sizeof p);
    n = snprintf(b, sizeof b, "%d %d\n", pending, healthy);
    {
        char tmp[420];
        snprintf(tmp, sizeof tmp, "%s.new", p);
        if (cit_write_file(tmp, (const ci_u8*)b, (ci_u32)n) == 0) rename(tmp, p);
        else unlink(tmp);
    }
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


/* ---------------------------------------------------------------------------------------------- thumbnails */
/* 63x54 like the icons of the iDrive lists: the car cut out and fitted in 52x48 on the right (x 10-62), with a light
   edge so that a dark car is seen on the dark list and on the white focus bar. The first 8 columns are for the mark of
   the row with the focus: out is the icon of the row, outsel the same with the mark (a dark blue-green bar, rounded,
   seen on the white focus bar) */
static void cit_mark(ci_img* th) {
    int x, y;
    for (y = 8; y < 47; ++y)
        for (x = 0; x < 8; ++x) {
            int sx, sy, n = 0;
            for (sy = 0; sy < 4; ++sy)
                for (sx = 0; sx < 4; ++sx) {
                    int X = x * 4 + sx, Y = y * 4 + sy;                  /* quarter pixels */
                    int dt = (X - 14) * (X - 14) + (Y - 54) * (Y - 54), db = (X - 14) * (X - 14) + (Y - 162) * (Y - 162);
                    if ((X >= 4 && X < 24 && Y >= 54 && Y < 162) || dt <= 100 || db <= 100) ++n;
                }
            if (n) cit_over(th->px + ((ci_u32)y * th->w + (ci_u32)x) * 4, 0, 104, 132, (ci_u32)n * 255u / 16u);
        }
}
static int cit_thumb(const ci_img* src, const char* out, const char* outsel) {
    ci_img view, th;
    ci_u32 x, y;
    ci_u8* png = 0;
    ci_u32 pn = 0;
    int ox, oy, r;
    if (cit_car_view(src, 52, 48, &view) != CI_OK) return -1;
    th.w = 63; th.h = 54;
    th.px = (ci_u8*)ci_malloc(63 * 54 * 4);
    if (!th.px) { ci_free(view.px); return -1; }
    ci_memset(th.px, 0, 63 * 54 * 4);
    ox = 10 + (52 - (int)view.w) / 2; oy = (54 - (int)view.h) / 2;
    /* the edge: a light pixel wherever a neighbour of the car is visible and the pixel itself is not */
    for (y = 0; y < 54; ++y)
        for (x = 9; x < 63; ++x) {
            int dx, dy, best = 0;
            for (dy = -1; dy <= 1; ++dy)
                for (dx = -1; dx <= 1; ++dx) {
                    int sx = (int)x + dx - ox, sy = (int)y + dy - oy;
                    if (sx >= 0 && sy >= 0 && sx < (int)view.w && sy < (int)view.h) {
                        int a = view.px[((ci_u32)sy * view.w + (ci_u32)sx) * 4 + 3];
                        if (a > best) best = a;
                    }
                }
            if (best) { ci_u8* q = th.px + (y * 63 + x) * 4; q[0] = 220; q[1] = 232; q[2] = 240; q[3] = (ci_u8)(best * 150 / 255); }
        }
    for (y = 0; y < view.h; ++y)
        for (x = 0; x < view.w; ++x) {
            const ci_u8* s2 = view.px + (y * view.w + x) * 4;
            ci_u8* q = th.px + (((ci_u32)oy + y) * 63 + (ci_u32)ox + x) * 4;
            cit_over(q, s2[0], s2[1], s2[2], s2[3]);
        }
    ci_free(view.px);
    r = ci_png_encode(&th, &png, &pn);
    if (!r) { r = cit_write_file(out, png, pn); ci_free(png); }
    if (!r && outsel) {
        cit_mark(&th);
        r = ci_png_encode(&th, &png, &pn);
        if (!r) { r = cit_write_file(outsel, png, pn); ci_free(png); }
    }
    ci_free(th.px);
    return r ? -1 : 0;
}
/* thumbnails of the current big picture of the car (_auto.png) and of every PNG of pngdir (<name>.png), only when the
   file changed (key: length and CRC of the file in <name>.key) */
static void make_thumbs(const char* outdir, const char* pngdir) {
    char p[700], k[700], ps[700], key[40];
    int i, n = 0;
    cit_mkdirs(outdir);
    snprintf(ps, sizeof ps, "%s/sel", outdir);
    cit_mkdirs(ps);
    {   /* the car now: the big picture of the iDrive 6 tile, otherwise the first one */
        int pick = -1;
        for (i = 0; i < g_nt; ++i)
            if (cit_contains_ci(g_t[i].rel, "/id6") && !cit_contains_ci(g_t[i].rel, "small") && !cit_contains_ci(g_t[i].rel, "phev")) { pick = i; break; }
        if (pick < 0 && g_nt) pick = 0;
        if (pick >= 0) {
            ci_u32 bn = 0;
            ci_u8* b;
            ci_img im;
            snprintf(p, sizeof p, "%s/%s", P_RO, g_t[pick].rel);
            b = cit_read(p, &bn);
            snprintf(k, sizeof k, "%s/_auto.png", outdir);
            snprintf(ps, sizeof ps, "%s/sel/_auto.png", outdir);
            if (b && ci_png_decode(b, bn, &im) == CI_OK) { if (cit_thumb(&im, k, ps) == 0) kv("thumb.auto=%s", k); ci_free(im.px); }
            if (b) ci_free(b);
        }
    }
    if (pngdir) {
        void* d = opendir(pngdir);
        void* e;
        while (d && (e = readdir(d)) != 0 && n < 16) {
            const char* name = CIT_DNAME(e);
            size_t ln;
            ci_u32 bn = 0;
            ci_u8* b;
            ci_img im;
            if (!name || name[0] == '.') continue;
            ln = strlen(name);
            if (ln < 5 || ln > 63 || cit_low(name[ln - 4]) != '.' || cit_low(name[ln - 3]) != 'p' || cit_low(name[ln - 2]) != 'n' || cit_low(name[ln - 1]) != 'g') continue;
            ++n;
            snprintf(p, sizeof p, "%s/%s", pngdir, name);
            b = cit_read(p, &bn);
            if (!b) continue;
            snprintf(key, sizeof key, "%u %08x\n", bn, ci_crc(0, b, bn));
            snprintf(k, sizeof k, "%s/%s.key", outdir, name);
            {
                ci_u32 kn = 0;
                ci_u8* old = cit_read(k, &kn);
                int same = old && kn == strlen(key) && cit_memeq(old, (const ci_u8*)key, kn);
                if (old) ci_free(old);
                snprintf(p, sizeof p, "%s/%s", outdir, name);
                snprintf(ps, sizeof ps, "%s/sel/%s", outdir, name);
                if (same && access(p, F_OK) == 0 && access(ps, F_OK) == 0) { ci_free(b); kv("thumb=%s", name); continue; }
            }
            if (ci_png_decode(b, bn, &im) == CI_OK) {
                if (cit_thumb(&im, p, ps) == 0) { cit_write_file(k, (const ci_u8*)key, (ci_u32)strlen(key)); kv("thumb=%s", name); }
                ci_free(im.px);
            } else {                                     /* a PNG that is not usable has no thumbnail (an old one goes) */
                unlink(p);
                unlink(ps);
                unlink(k);
            }
            ci_free(b);
        }
        if (d) closedir(d);
    }
}

/* ---------------------------------------------------------------------------------------------- gallery */
#define CIT_MAXG 48
typedef struct { char rel[260]; char name[24]; } cit_gal;
static cit_gal g_g[CIT_MAXG];
static int g_ng = 0;
static char g_brand[8] = "";                         /* first folder of the pictures of this car: mini, bmw, bmwm, j29 */
/* "F56", "F56 BEV" from id6_f56bev_herographic.png; 0 if the name has no series */
static int cit_gal_name(const char* file, char* out, size_t n) {
    size_t i;
    for (i = 0; file[i] && file[i + 1] && file[i + 2]; ++i) {
        char c = cit_low(file[i]);
        char before = i ? cit_low(file[i - 1]) : '_';
        if ((c == 'f' || c == 'g' || c == 'i' || c == 'j') && !(before >= 'a' && before <= 'z')
            && file[i + 1] >= '0' && file[i + 1] <= '9' && file[i + 2] >= '0' && file[i + 2] <= '9') {
            size_t k = 0;
            const char* q = file + i + 3;
            out[k++] = (char)(c - 32); out[k++] = file[i + 1]; out[k++] = file[i + 2];
            if ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z')) out[k++] = ' ';
            while (((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z')) && k + 1 < n) { char d = *q++; out[k++] = (char)(d >= 'a' ? d - 32 : d); }
            out[k] = 0;
            return 1;
        }
    }
    return 0;
}
static int cit_before(const char* a, const char* b) {
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a < (unsigned char)*b;
}
static void cit_gal_walk(const char* dir, const char* rel, int depth) {
    void* d;
    void* e;
    if (depth > 12) return;
    d = opendir(dir);
    if (!d) return;
    while ((e = readdir(d)) != 0) {
        const char* name = CIT_DNAME(e);
        char full[600], r[600];
        size_t ln;
        if (!name || name[0] == '.') continue;
        if (depth == 0 && !(cit_eq(name, g_brand) || (cit_starts(g_brand, "bmw") && cit_starts(name, "bmw")))) continue;
        if (depth == 1 && !cit_starts(name, "id6")) continue;
        if (depth == 2 && !cit_eq(name, "assetDB")) continue;
        snprintf(full, sizeof full, "%s/%s", dir, name);
        snprintf(r, sizeof r, "%s%s%s", rel, rel[0] ? "/" : "", name);
        ln = strlen(name);
        if (ln > 4 && cit_eq(name + ln - 4, ".png")) {
            cit_gal g;
            int k, own = 0;
            if (!cit_contains_ci(r, "hero") || cit_contains_ci(name, "small") || cit_contains_ci(name, "phev") || cit_contains_ci(name, "cursored")) continue;
            if (strlen(r) >= sizeof g.rel || !cit_gal_name(name, g.name, sizeof g.name)) continue;
            for (k = 0; k < g_nt; ++k) if (cit_eq(g_t[k].rel, r)) own = 1;
            if (own) continue;                               /* this car: "factory pictures back" */
            cit_copy(g.rel, r, sizeof g.rel);
            if (g_ng >= CIT_MAXG && !cit_before(g.name, g_g[g_ng - 1].name)) continue;
            k = g_ng < CIT_MAXG ? g_ng++ : g_ng - 1;
            while (k > 0 && cit_before(g.name, g_g[k - 1].name)) { g_g[k] = g_g[k - 1]; --k; }
            g_g[k] = g;
        } else if (!cit_contains_ci(name, ".")) {
            cit_gal_walk(full, r, depth + 1);
        }
    }
    closedir(d);
}
static int do_gallery(const char* dir) {
    char p[700], th[700], ps[700], kf[700], key[40], stem[24];
    int i, k, n = 0;
    cit_mkdirs(dir);
    snprintf(ps, sizeof ps, "%s/sel", dir);
    cit_mkdirs(ps);
    for (i = 0; g_nt && g_t[0].rel[i] && g_t[0].rel[i] != '/' && i < 7; ++i) { g_brand[i] = g_t[0].rel[i]; g_brand[i + 1] = 0; }
    cit_gal_walk(P_RO, "", 0);
    for (i = 0; i < g_ng; ++i) {
        ci_u32 bn = 0;
        ci_u8* b = 0;
        ci_img im;
        int same = 0;
        /* the update repository's copy first: the file in use may have been changed by another program */
        for (k = 0; k < 2 && !b; ++k) {
            ci_u32 w, h; int dep, ct, il;
            snprintf(p, sizeof p, "%s/%s", k == 0 ? P_REPO : P_RO, g_g[i].rel);
            b = cit_read(p, &bn);
            if (b && ci_png_info(b, bn, &w, &h, &dep, &ct, &il) != CI_OK) { ci_free(b); b = 0; }
        }
        if (!b) continue;
        if (i && cit_eq(g_g[i].name, g_g[i - 1].name)) { ci_free(b); continue; }   /* the same car twice (two styles) */
        snprintf(key, sizeof key, "%u %08x\n", bn, ci_crc(0, b, bn));
        cit_copy(stem, g_g[i].name, sizeof stem);            /* "F56 BEV": F56_BEV.png */
        for (k = 0; stem[k]; ++k) if (stem[k] == ' ') stem[k] = '_';
        snprintf(th, sizeof th, "%s/%s.png", dir, stem);
        snprintf(ps, sizeof ps, "%s/sel/%s.png", dir, stem);
        snprintf(kf, sizeof kf, "%s/%s.key", dir, stem);
        {
            ci_u32 kn = 0;
            ci_u8* old = cit_read(kf, &kn);
            same = old && kn == strlen(key) && cit_memeq(old, (const ci_u8*)key, kn) && access(th, F_OK) == 0 && access(ps, F_OK) == 0;
            if (old) ci_free(old);
        }
        if (!same) {
            if (ci_png_decode(b, bn, &im) == CI_OK) {
                same = ci_transparent(&im) && cit_thumb(&im, th, ps) == 0;
                ci_free(im.px);
                if (same) cit_write_file(kf, (const ci_u8*)key, (ci_u32)strlen(key));
            }
        }
        ci_free(b);
        if (!same) continue;                                 /* not usable as a source: left out */
        kv("g%d.name=%s", n, g_g[i].name);
        kv("g%d.path=%s", n, p);
        ++n;
    }
    kv("gallery=%d", n);
    kv("result=ok");
    if (n) kv(TR("message=%d immagini di altre auto nella testata", "message=%d pictures of other cars in the head unit"), n);
    else kv("message=%s", TR("nessuna immagine di altre auto nella testata", "no picture of other cars in the head unit"));
    return 0;
}

/* ---------------------------------------------------------------------------------------------- commands */
static int do_restore(int automatic) {
    int i, done = 0, fails = 0;
    busy_set();
    if (!open_system()) { kv("result=error"); kv(TR("message=non riesco a rendere scrivibile la partizione di sistema (mount -uw)", "message=the system partition cannot be made writable (mount -uw)")); kv(TR("short=sistema non scrivibile", "short=system not writable")); return 14; }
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
    if (fails) kv(TR("short=non tutte rimesse: vedi il log", "short=not all restored: see the log"));
    else if (done) kv(TR("short=%d rimesse: si vedono al riavvio", "short=%d restored: show after restart"), done);
    else kv(TR("short=niente da rimettere", "short=nothing to restore"));
    kv("message=%s", fails ? TR("ripristino non riuscito per alcune immagini: vedi il log", "some pictures could not be put back: see the log") :
                     done ? (automatic ? TR("immagini di fabbrica rimesse in automatico (avvii brevi dopo il cambio)", "factory pictures put back automatically (short starts after the change)") : TR("immagini di fabbrica rimesse: riavvia la testata per vederle", "factory pictures put back: restart the head unit to see them"))
                          : TR("le immagini sono gia' quelle di fabbrica", "the pictures are the factory ones already"));
    return fails ? 16 : 0;
}

/* prepare: SRC -> DIR/t<i>.png for every target, DIR/preview.png, DIR/prepared.txt. With --small SRC2 the small
   pictures of the tile (name with "small") are made from SRC2 and all the others from SRC (Windows program, "two PNG");
   without it every picture comes from SRC (the plug-in in the car always uses one PNG) */
/* the source pictures of prepare, read and checked first: a file that is not usable is refused at once, without the
   search of the series and of the pictures (request 1935, 2.7: 16 s for a picture too big) */
typedef struct { ci_img im; ci_box box; int has_box; int transparent; } cit_src;
static cit_src g_src, g_src2;
static const char* g_small = 0;
static int load_source(const char* src, cit_src* s, const char* key, const char* who) {
    ci_u32 n = 0;
    ci_u8* b = cit_read(src, &n);
    int r;
    s->im.px = 0;
    if (!b) {
        kv("result=error");
        kv(TR("message=%snon riesco a leggere %s (al massimo 32 MB)", "message=%scannot read %s (32 MB at most)"), who, src);
        kv(TR("short=%sfile non leggibile", "short=%sfile not readable"), who);
        return 10;
    }
    r = ci_png_decode(b, n, &s->im);
    ci_free(b);
    if (r) { kv("result=error"); kv("message=%s%s", who, err_text(r)); kv("short=%s%s", who, err_short(r)); s->im.px = 0; return 11; }
    s->transparent = ci_transparent(&s->im);
    s->has_box = ci_bbox(&s->im, CI_SOLID, &s->box);
    kv("%s.size=%ux%u", key, s->im.w, s->im.h);
    kv("%s.transparent=%d", key, s->transparent);
    return 0;
}
/* the car of the source stands about where the factory car of the target stands (size and centre within 15%) */
static int cit_same_place(const ci_box* s, const ci_box* f) {
    ci_u32 sw = s->x1 - s->x0, sh = s->y1 - s->y0, fw = f->x1 - f->x0, fh = f->y1 - f->y0;
    ci_u32 scx = s->x0 + s->x1, scy = s->y0 + s->y1, fcx = f->x0 + f->x1, fcy = f->y0 + f->y1;
    ci_u32 dcx = scx > fcx ? scx - fcx : fcx - scx, dcy = scy > fcy ? scy - fcy : fcy - scy;
    if (!fw || !fh) return 0;
    if (sw * 100 < fw * 85 || sw * 100 > fw * 115) return 0;
    if (sh * 100 < fh * 85 || sh * 100 > fh * 115) return 0;
    if (dcx * 100 > fw * 30 || dcy * 100 > fh * 30) return 0;          /* centres are doubled: 15% of the size */
    return 1;
}
static int do_prepare(const char* dir, const char* mode) {
    ci_u32 i;
    int r, ok = 0, used2 = 0;
    int exact = 0, fitted = 0, first_err = 0;
    char p[700];
    char manifest[4096];
    int mn = 0;
    cit_mkdirs(dir);
    manifest[0] = 0;
    for (i = 0; i < (ci_u32)g_nt; ++i) {
        cit_target* t = &g_t[i];
        int two = g_src2.im.px && cit_contains_ci(t->rel, "small");
        const cit_src* S = two ? &g_src2 : &g_src;
        const ci_img im = S->im;
        const ci_u32 sw = im.w, sh = im.h;
        const int transparent = S->transparent;
        ci_img out;
        ci_u8* png = 0;
        ci_u32 pn = 0;
        const char* how;
        out.px = 0;
        if (!t->factory) { kv(TR("t%u.result=nessuna immagine di fabbrica: saltata", "t%u.result=no factory picture: skipped"), i); continue; }
        if (two) { kv("t%u.source=piccola", i); used2 = 1; }
        if (cit_eq(mode, "auto") && sw == t->w && sh == t->h && !transparent) {
            /* the right size but no transparent background: the tile would show a box instead of the car. Only
               --mode exact puts it in as it is */
            kv("t%u.result=%s", i, err_text(CI_E_OPAQUE));
            if (!first_err) first_err = CI_E_OPAQUE;
            continue;
        }
        if ((cit_eq(mode, "exact") || (cit_eq(mode, "auto") && S->has_box && cit_same_place(&S->box, &t->car))) && sw == t->w && sh == t->h) {
            how = "esatta";
            out.w = sw; out.h = sh; out.px = (ci_u8*)ci_malloc(sw * sh * 4);
            if (!out.px) { kv("t%u.result=%s", i, err_text(CI_E_MEMORY)); if (!first_err) first_err = CI_E_MEMORY; continue; }
            ci_memcpy(out.px, im.px, sw * sh * 4);
        } else if (cit_eq(mode, "exact")) {
            kv(TR("t%u.result=misure diverse: servono %ux%u (l'immagine e' %ux%u)", "t%u.result=wrong size: %ux%u needed (the picture is %ux%u)"), i, t->w, t->h, sw, sh);
            if (!first_err) first_err = -1;
            continue;
        } else {
            how = "adattata";
            r = ci_fit(&im, &t->car, t->w, t->h, &out);
            if (r) { kv("t%u.result=%s", i, err_text(r)); if (!first_err) first_err = r; continue; }
        }
        r = ci_png_encode(&out, &png, &pn);
        ci_free(out.px);
        if (r) { kv("t%u.result=%s", i, err_text(r)); if (!first_err) first_err = r; continue; }
        snprintf(p, sizeof p, "%s/t%u.png", dir, i);
        if (cit_write_file(p, png, pn) != 0) { ci_free(png); kv(TR("t%u.result=scrittura in %s non riuscita", "t%u.result=cannot write in %s"), i, dir); continue; }
        kv("t%u.result=ok", i);
        kv("t%u.mode=%s", i, how);
        kv("t%u.bytes=%u", i, pn);
        mn += snprintf(manifest + mn, sizeof manifest - (size_t)mn, "t%u.png %u %08x %s\n", i, pn, ci_crc(0, png, pn), t->rel);
        ci_free(png);
        ++ok;
        if (how[0] == 'e') ++exact; else ++fitted;
    }
    ci_free(g_src.im.px);
    g_src.im.px = 0;
    if (g_src2.im.px) {
        ci_free(g_src2.im.px);
        g_src2.im.px = 0;
        if (!used2) kv(TR("warning=nessuna immagine piccola in questa auto: il PNG piccolo non e' stato usato", "warning=this car has no small picture: the small PNG was not used"));
    }
    if (ok) {                                    /* nothing prepared: no prepared.txt and no preview for apply/plugin */
        snprintf(p, sizeof p, "%s/prepared.txt", dir);
        cit_write_file(p, (const ci_u8*)manifest, (ci_u32)mn);
    }
    /* the preview card for the iDrive page: the big and the small picture of the iDrive 6 tile (not the plug-in hybrid
       copies), every car cut out of its picture, standing on the same floor line on a light ring as in the circle of the
       home of the iDrive, with a soft light behind it and its shadow. The card is transparent: no box, the page shows
       through. Drawn at 1040x270, then reduced to 860x223 for the page (two rows under the card) */
    {
        ci_img pv;
        ci_u32 k, shown[2] = {0, 0}, nshown = 0;
        int pass;
        const int floor_y = 204;                 /* ring and shadow end at about 245: the last 25 rows stay empty */
        pv.w = 1040; pv.h = 270;
        pv.px = ok ? (ci_u8*)ci_malloc(pv.w * pv.h * 4) : 0;
        if (pv.px) {
            ci_memset(pv.px, 0, pv.w * pv.h * 4);
            /* first the big picture of the iDrive 6 style, then the small one, then anything else */
            for (pass = 0; pass < 3 && nshown < 2; ++pass)
                for (i = 0; i < (ci_u32)g_nt && nshown < 2; ++i) {
                    const char* r = g_t[i].rel;
                    int id6 = cit_contains_ci(r, "/id6"), small = cit_contains_ci(r, "small"), dup = 0;
                    if (cit_contains_ci(r, "phev")) continue;
                    if (pass == 0 && !(id6 && !small)) continue;
                    if (pass == 1 && !(id6 && small)) continue;
                    if (pass == 2 && id6) continue;
                    for (k = 0; k < nshown; ++k) if (shown[k] == i) dup = 1;
                    snprintf(p, sizeof p, "%s/t%u.png", dir, i);
                    if (!dup && access(p, F_OK) == 0) shown[nshown++] = i;
                }
            for (k = 0; k < nshown; ++k) {
                ci_u32 pn2 = 0;
                ci_u8* d2;
                ci_img one, view;
                snprintf(p, sizeof p, "%s/t%u.png", dir, shown[k]);
                d2 = cit_read(p, &pn2);
                if (d2 && ci_png_decode(d2, pn2, &one) == CI_OK) {
                    /* the big one larger than the small one, as on the screen of the car */
                    ci_u32 maxw = k == 0 ? 480 : 320, maxh = k == 0 ? 196 : 132;
                    if (cit_car_view(&one, maxw, maxh, &view) == CI_OK) {
                        int cx = nshown == 1 ? (int)pv.w / 2 : (k == 0 ? 300 : 780);
                        int vw = (int)view.w, vh = (int)view.h, rr = vw * 58 / 100;
                        cit_soft(&pv, cx, floor_y - vh * 45 / 100, vw * 66 / 100, vh * 72 / 100, 150, 228, 238, 70);
                        cit_ring(&pv, cx, floor_y - 2, rr, rr * 14 / 100, 3, 94, 214, 230);
                        cit_soft(&pv, cx, floor_y - 3, vw * 47 / 100, 10, 0, 0, 0, 170);
                        cit_put(&pv, &view, cx - vw / 2, floor_y - vh);
                        ci_free(view.px);
                    }
                    ci_free(one.px);
                }
                if (d2) ci_free(d2);
            }
            {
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
    if (!ok) {
        kv("result=error");
        kv(TR("message=nessuna immagine preparata", "message=no picture prepared"));
        kv("short=%s", first_err == -1 ? TR("misure diverse", "wrong size") : err_short(first_err));
        return 11;
    }
    kv("result=ok");
    kv(TR("message=%d immagini pronte", "message=%d pictures ready"), ok);
    if (!fitted) kv(TR("short=%d pronte, tenute come sono", "short=%d ready, kept as they are"), ok);
    else if (!exact) kv(TR("short=%d pronte, adattate all'auto", "short=%d ready, fitted to the car"), ok);
    else kv(TR("short=%d pronte, alcune adattate all'auto", "short=%d ready, some fitted"), ok);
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
    if (!m || !mn) { kv("result=error"); kv(TR("message=nessuna immagine preparata in %s", "message=no picture prepared in %s"), dir); kv(TR("short=niente da installare", "short=nothing to install")); if (m) ci_free(m); return 18; }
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
        if (!f) { kv("result=error"); kv(TR("message=l'immagine preparata per %s non corrisponde a questa auto", "message=the picture prepared for %s is not of this car"), rel); kv(TR("short=preparazione non valida", "short=preparation not valid")); ci_free(m); return 12; }
        snprintf(p, sizeof p, "%s/%s", dir, name);
        data[nd] = cit_read(p, &dn[nd]);
        if (!data[nd] || dn[nd] != len || ci_crc(0, data[nd], dn[nd]) != crc) {
            kv("result=error"); kv(TR("message=%s cambiato o rovinato dopo la preparazione", "message=%s changed or damaged after the preparation"), name); kv(TR("short=preparazione non valida", "short=preparation not valid"));
            ci_free(m);
            for (k = 0; k <= nd; ++k) if (data[k]) ci_free(data[k]);
            return 11;
        }
        {   /* once more the full check of the picture and its size */
            ci_img im;
            if (ci_png_decode(data[nd], dn[nd], &im) != CI_OK || im.w != g_t[t].w || im.h != g_t[t].h) {
                if (im.px) ci_free(im.px);
                kv("result=error"); kv(TR("message=%s non e' un PNG valido delle misure giuste", "message=%s is not a valid PNG of the right size"), name); kv(TR("short=preparazione non valida", "short=preparation not valid"));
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
            kv("result=error"); kv(TR("message=copia di sicurezza dell'immagine di fabbrica non riuscita: non cambio niente", "message=the safety copy of the factory picture failed: nothing changed")); kv(TR("short=copia di sicurezza non riuscita", "short=safety copy failed"));
            for (k = 0; k < nd; ++k) ci_free(data[k]);
            return 13;
        }
    }
    probation_write(0, 0);
    busy_set();
    if (!open_system()) {
        kv("result=error"); kv(TR("message=non riesco a rendere scrivibile la partizione di sistema (mount -uw): non cambio niente", "message=the system partition cannot be made writable (mount -uw): nothing changed")); kv(TR("short=sistema non scrivibile", "short=system not writable"));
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
    if (fails) { kv("result=error"); kv(TR("message=%d immagini non scritte: vedi il log (le altre sono cambiate)", "message=%d pictures not written: see the log (the others are changed)"), fails); kv(TR("short=non tutte scritte: vedi il log", "short=not all written: see the log")); return 15; }
    kv("result=ok");
    kv(TR("message=%d immagini cambiate: riavvia la testata per vederle", "message=%d pictures changed: restart the head unit to see them"), done);
    kv(TR("short=%d cambiate: si vedono al riavvio", "short=%d changed: show after restart"), done);
    return 0;
}

/* ---------------------------------------------------------------------------------------------- reboot */
static const char* const k_reset_tools[2] = {"/opt/car/bin/OnOffDSICommander", "/opt/core/bin/OnOffDSICommander"};
/* the whole small file (at most n-1 bytes) into b, 0-terminated; 0 if it cannot be opened */
static int cit_read_small(const char* path, char* b, int n) {
    int fd = open(path, O_RDONLY), tot = 0;
    if (fd < 0) return 0;
    while (tot < n - 1) {
        ssize_t r = read(fd, b + tot, (size_t)(n - 1 - tot));
        if (r <= 0) break;
        tot += (int)r;
    }
    close(fd);
    b[tot] = 0;
    return 1;
}
static int cit_number(const char* s) {
    int v = 0;
    while (*s >= '0' && *s <= '9' && v < 100000000) v = v * 10 + (*s++ - '0');
    return v;
}
/* a software update owns the unit: SwdlMaster or SwdlSlave running (as NBT-AAD checks it) */
static int swdl_running(void) {
    char d[340];
    void* dir;
    void* e;
    int found = 0;
    snprintf(d, sizeof d, "%s/proc", g_root);
    dir = opendir(d);
    if (!dir) { lg("reboot: %s not readable, update check skipped", d); return 0; }
    while (!found && (e = readdir(dir)) != 0) {
        const char* n = CIT_DNAME(e);
        char p[640], exe[256];
        if (!n || n[0] < '1' || n[0] > '9') continue;
        snprintf(p, sizeof p, "%s/%s/exefile", d, n);
        if (!cit_read_small(p, exe, sizeof exe)) continue;
        if (cit_contains_ci(exe, "SwdlMaster") || cit_contains_ci(exe, "SwdlSlave")) { lg("reboot: software update running (%s, pid %s)", exe, n); found = 1; }
    }
    closedir(dir);
    return found;
}
static int do_reboot(void) {
    char p[400], tool[400] = "", b[32];
    char a0[400], a1[] = "appreset";
    char* argv[3];
    char mark[360];
    int i, r, fd, pending = 0, healthy = 0, prob;
    /* 1. a change of the pictures running (its pid alive) */
    busy_path(p, sizeof p);
    if (cit_read_small(p, b, sizeof b)) {
        int pid = cit_number(b);
        char q[360];
        snprintf(q, sizeof q, "%s/proc/%d", g_root, pid);
        if (pid > 0 && pid != getpid() && access(q, F_OK) == 0) {
            lg("reboot refused: apply/restore running (pid %d)", pid);
            kv("result=error");
            kv(TR("message=le immagini si stanno cambiando: riavvia quando ha finito", "message=the pictures are being changed: restart when it has finished"));
            kv(TR("short=aspetta: cambio immagini in corso", "short=wait: pictures being changed"));
            return 21;
        }
    }
    /* 2. a software update */
    if (swdl_running()) {
        kv("result=error");
        kv(TR("message=c'e' un aggiornamento software in corso: niente riavvio", "message=a software update is running: no restart"));
        kv(TR("short=aggiornamento software in corso", "short=software update running"));
        return 22;
    }
    /* 3. the unit's own command */
    for (i = 0; i < 2 && !tool[0]; ++i) {
        snprintf(p, sizeof p, "%s%s", g_root, k_reset_tools[i]);
        if (access(p, X_OK) == 0) cit_copy(tool, p, sizeof tool);
    }
    if (!tool[0]) {
        lg("reboot: no OnOffDSICommander in /opt/car/bin or /opt/core/bin");
        kv("result=error");
        kv(TR("message=OnOffDSICommander non trovato in /opt/car/bin ne' in /opt/core/bin: niente riavvio", "message=OnOffDSICommander not found in /opt/car/bin or /opt/core/bin: no restart"));
        kv(TR("short=comando di riavvio non trovato", "short=restart command not found"));
        return 23;
    }
    /* 4. this start of the HMI ends on purpose: not a short start for the probation */
    prob = probation_read(&pending, &healthy);
    if (prob && pending > 0) {
        probation_write(pending - 1, healthy);
        lg("reboot: probation short starts %d -> %d (restart on purpose)", pending, pending - 1);
    }
    /* 5. its output into reboot-out.txt (then into the log): fd 1 and 2 closed and opened again on the file (open gives
          the lowest free number; fd 0 stays open), so the command started inherits them */
    cit_copy(a0, tool, sizeof a0);
    argv[0] = a0; argv[1] = a1; argv[2] = 0;
    snprintf(p, sizeof p, "%s/reboot-out.txt", P_DATA);
    close(1);
    fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0 && fd != 1) close(fd);
    close(2);
    fd = open(p, O_WRONLY | O_APPEND);
    if (fd >= 0 && fd != 2) close(fd);
    lg("reboot: %s appreset, filesystems synced first", tool);
    snprintf(mark, sizeof mark, "%s/tmp/carimageplus-reset", g_root);
    if (cit_write_file(mark, (const ci_u8*)"1\n", 2) == 0) kv("marker=%s", mark);
    sync();
    r = spawnv(P_WAIT, tool, argv);
    lg("reboot: %s appreset -> %d", tool, r);
    {
        ci_u32 n = 0, s0 = 0, k;
        ci_u8* out = cit_read(p, &n);
        int lines = 0;
        for (k = 0; out && k <= n && lines < 40; ++k) {
            if (k == n || out[k] == '\n') {
                if (k > s0) { char ln[300]; ci_u32 m = k - s0 < sizeof ln - 1 ? k - s0 : (ci_u32)sizeof ln - 1; ci_memcpy(ln, out + s0, m); ln[m] = 0; lg("OnOffDSICommander: %s", ln); ++lines; }
                s0 = k + 1;
            }
        }
        if (out) ci_free(out);
    }
    if (r != 0) {
        unlink(mark);
        if (prob && pending > 0) probation_write(pending, healthy);       /* no restart: the count as it was */
        kv("result=error");
        kv("rc=%d", r);
        kv(TR("message=OnOffDSICommander appreset ha risposto %d: la testata non si riavvia, vedi il log", "message=OnOffDSICommander appreset answered %d: no restart, see the log"), r);
        kv(TR("short=riavvio non partito: vedi il log", "short=not restarted: see the log"));
        return 24;
    }
    kv("result=ok");
    kv("rc=0");
    kv(TR("message=riavvio della testata chiesto: lo schermo si spegne e la testata riparte da sola", "message=restart asked: the iDrive turns off and starts again by itself"));
    kv(TR("short=riavvio in corso...", "short=restarting..."));
    return 0;
}

static int fine(int r) {
    busy_clear();
    kv("exit=%d", r);
    kv("done=1");
    if (g_out >= 0) close(g_out);
    g_out = -1;
    return r;
}

static const char* g_thumbs = 0;
static const char* g_pngdir = 0;
static int parse_args(int argc, char** argv, const char** a1, const char** a2, const char** mode, const char** out) {
    int i, pos = 0;
    for (i = 2; i < argc; ++i) {
        if (cit_eq(argv[i], "--series") && i + 1 < argc) { cit_copy(g_series, argv[++i], sizeof g_series); cit_copy(g_series_from, "--series", sizeof g_series_from); }
        else if (cit_eq(argv[i], "--mode") && i + 1 < argc) *mode = argv[++i];
        else if (cit_eq(argv[i], "--out") && i + 1 < argc) *out = argv[++i];
        else if (cit_eq(argv[i], "--thumbs") && i + 1 < argc) g_thumbs = argv[++i];
        else if (cit_eq(argv[i], "--lang") && i + 1 < argc) g_en = cit_eq(argv[++i], "en");
        else if (cit_eq(argv[i], "--pngdir") && i + 1 < argc) g_pngdir = argv[++i];
        else if (cit_eq(argv[i], "--small") && i + 1 < argc) g_small = argv[++i];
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

    if (cit_eq(cmd, "reboot")) {
        r = do_reboot();
        lg("end reboot: %d", r);
        return fine(r);
    }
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
    if (cit_eq(cmd, "prepare")) {
        if (!a1 || !a2) { kv("result=error"); kv(TR("message=comando sconosciuto", "message=unknown command")); return fine(2); }
        {   /* what an earlier prepare left in DIR goes first: a refused source never leaves the pictures of another
               PNG ready for apply (emulator, request 2026-12-17_0930: b-opaca installed the pictures of a-mia) */
            char q[700];
            int k;
            snprintf(q, sizeof q, "%s/prepared.txt", a2);
            unlink(q);
            snprintf(q, sizeof q, "%s/preview.png", a2);
            unlink(q);
            for (k = 0; k < 64; ++k) {
                snprintf(q, sizeof q, "%s/t%d.png", a2, k);
                unlink(q);
            }
        }
        r = load_source(a1, &g_src, "src", "");
        if (r) { lg("source refused: %d", r); return fine(r); }
        if (g_small) {
            r = load_source(g_small, &g_src2, "src2", TR("piccola: ", "small one: "));
            if (r) { ci_free(g_src.im.px); g_src.im.px = 0; lg("small source refused: %d", r); return fine(r); }
        }
    }
    if (!g_series[0] && !cit_series_from_ini(P_INI1) && !cit_series_from_ini(P_INI2)) {
        kv("result=error");
        kv(TR("message=telaio dell'auto non trovato in carplay.ini (riga Model=)", "message=model of the car not found in carplay.ini (line Model=)"));
        kv(TR("short=auto non riconosciuta", "short=car not recognised"));
        lg("series not found");
        return fine(12);
    }
    scan_targets();
    report_targets();
    lg("series %s (%s), %d pictures", g_series, g_series_from, g_nt);
    if (g_nt == 0) {
        kv("result=error");
        kv(TR("message=nessuna immagine dell'auto %s trovata nell'HMI", "message=no picture of the car %s found in the HMI"), g_series);
        kv(TR("short=immagini dell'auto non trovate", "short=pictures of the car not found"));
        return fine(12);
    }
    if (cit_eq(cmd, "scan")) {
        if (g_thumbs) make_thumbs(g_thumbs, g_pngdir);
        kv("result=ok");
    } else if (cit_eq(cmd, "gallery") && a1) {
        r = do_gallery(a1);
    } else if (cit_eq(cmd, "started")) {
        r = do_restore(1);
        r = r ? r : 20;
    } else if (cit_eq(cmd, "prepare")) {
        r = do_prepare(a2, mode);
    } else if (cit_eq(cmd, "apply") && a1) {
        r = do_apply(a1);
    } else if (cit_eq(cmd, "restore")) {
        r = do_restore(0);
    } else {
        kv("result=error");
        kv(TR("message=comando sconosciuto", "message=unknown command"));
        r = 2;
    }
    lg("end %s: %d", cmd, r);
    return fine(r);
}
