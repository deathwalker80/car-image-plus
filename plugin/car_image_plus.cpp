// Car Image Plus - plugin for MINI Connected (MINI) / ConnectedDrive (BMW) on NBT EVO (ID6), hu-omap.
// Changes the picture of the car ("La mia MINI" tile, BMW "My vehicle") with a PNG of a USB stick, or puts the factory
// one back. The plugin only shows and asks: every check and every write is done by carimage-tool (tool/), started with
// spawn() (system() does not start anything from the HMI process: App da USB t0 in the F60, 12/11/2026), the very same
// program the Windows Car Image Plus starts over SSH.
//
// Pages (states of CarImagePlus.xml, made by plugin/make.py; ids as AppUsb and Velox, which ran in the F60):
//   100 menu (native rows): the car and the state of its pictures; the PNG files of <stick>/car-image/ (5 at most);
//       "Pictures in the head unit"; "Put the factory ones back"
//   130 pictures in the head unit: the factory pictures of the other cars of the brand (carimage-tool gallery), 7 at a
//       time; the last row shows the next 7 when there are more
//   110 preview of the chosen file: the new pictures as the HMI will show them (made by carimage-tool prepare), what was
//       done to them (kept as they are, or fitted to the place of the factory car), row "Install this picture"
//   115 install: checkbox "Install this picture", result row, row "Restart iDrive"
//   120 factory pictures back: checkbox "Put the factory pictures back", how many are changed, result row, row
//       "Restart iDrive"
// "Restart iDrive" (both pages, the same state): two presses within 10 s, then carimage-tool reboot (the unit's own
// OnOffDSICommander appreset, as MTools), refused while the pictures are being changed and while the car moves
// (driving.speedActual over 0; the gear says nothing on a manual car, parked with a gear in).
// The texts on the screen are in English.
// A press reaches the plugin as the raAction of a checkbox (as the settings of Velox); the focus on a row as its
// selectAction (as App da USB); a page that opens as the focus event of its state (handleEventWithMap, as Velox) and
// as the selectAction of its first row with the focus (as App da USB; on 110 the install row, the state above it is a
// label), counted once. The row of the menu with the focus shows a mark at the left of its icon.
// Files:
//   /opt/aa/carimageplus.disable          exists: the plugin stays off
//   /dev/shmem/CarImagePlus.avvii         starts that did not reach 30 s; at 3 the plugin stays off
//   /dev/shmem/CarImagePlus.log           log of the plugin; carimage-tool logs in /var/opt/carimageplus/carimage.log
//   /var/opt/carimageplus/                carimage-tool (copied there from the plugin folder: it must be executable,
//                                         a stick does not keep that), the reports of the jobs, work/ (prepared
//                                         pictures), factory/ (factory copies), probation
// Probation: "started" at every start of the HMI, "healthy" after 60 s (carimage-tool puts the factory pictures back
// after 3 starts in a row that never reach the minute after a change).
// No division by a variable anywhere (no compiler helper: libc.so.3 does not export them).
#include "framework/bmw_plugin.h"

#define NOME_PLUGIN "CarImagePlus"
#define VERSIONE "0.1.1"

extern "C" {
int spawn(const char* path, int fd_count, const int fd_map[], const void* inherit, char* const argv[], char* const envp[]);
int sigfillset(void*);
int chmod(const char*, unsigned);
int write(int, const void*, u32);
int rename(const char*, const char*);
extern char** environ;
}

namespace {

// ---- constants ---------------------------------------------------------------------------------------------
const char* const kDisable   = "/opt/aa/carimageplus.disable";
const char* const kAvvii     = "/dev/shmem/" NOME_PLUGIN ".avvii";
const char* const kLogShmem  = "/dev/shmem/" NOME_PLUGIN ".log";
const char* const kDirPlugin = "/opt/hmi/ID5/data/ro/Plugins/" NOME_PLUGIN;
const char* const kDati      = "/var/opt/carimageplus";
const char* const kTool      = "/var/opt/carimageplus/carimage-tool";
const char* const kWork      = "/var/opt/carimageplus/work";
const char* const kCartella  = "car-image";       // folder of the pictures on the stick
const char* const kMiniature = "/var/opt/carimageplus/thumbs";   // 63x54 thumbnails made by carimage-tool scan --thumbs
const u32 kTickMs       = 250;
const u32 kSecondiSano  = 30;
const u32 kMaxAvvii     = 3;
const u32 kSanoMs       = 60000;                  // "healthy" for the probation of carimage-tool
const u32 kMaxJobMs     = 120000;                 // a job that has not finished in 2 minutes is given up
const u32 kMaxFile      = 5;                      // PNG files listed in the menu
enum { kSlotOnError = 21, kSlotOnInit = 22, kSlotOnFinalize = 23, kSlotEventoMappa = 29, kVtblSlots = 34 };
enum { W_OK_Q = 2, O_WRONLY_Q = 1, O_CREAT_Q = 0x100, O_TRUNC_Q = 0x200, O_RDWR_Q = 2 };

// ids of CarImagePlus.xml (plugin/make.py: the same numbers)
const u32 kStatoMenu = 100, kStatoAnteprima = 110, kStatoInstalla = 115, kStatoRipristino = 120, kStatoGalleria = 130;
const u32 kModMenu0 = 441;                        // 441 car, 442-446 files, 447 gallery, 448 restore; icons 541-548
const u32 kModAnte0 = 451;                        // 451 file and result of the preparation, 452 "Installa..." row,
                                                  // 453 result of the install (page 115)
const u32 kModRipr0 = 461;                        // 461 state, 462 result
const u32 kModAnteprima = 71;                     // raImageModel of the preview picture
const u32 kModInstalla = 81, kModRimetti = 82;    // raBoolModel of the two checkboxes
const u32 kSelMenu0 = 20;                         // selectAction of the menu rows 20..27
const u32 kRigheMenu = 8, kRigaGalleria = 6, kRigaRipristino = 7;
const u32 kModGalleria0 = 471;                    // 471-478 rows of the gallery; icons 571-578
const u32 kSelGalleria0 = 50, kRigheGalleria = 8, kPerPagina = 7;   // selectAction 50..57; the last row: next pictures
const u32 kAzAltre = 43;                          // raAction of the last row of the gallery
// the rows of the pages 110, 115 and 120 have selectAction 31-36 too, but a page is known open only by the focus event
// of its state: in the menu the HMI draws the page of the row with the focus at the right and that sends 31 too
// (emulator, request 2026-12-17_0930: action 31 with the focus on a-mia started its preview)
const u32 kAzInstalla = 40, kAzRimetti = 41;      // raAction of the checkboxes
const u32 kAzRiavvia = 42;                        // raAction of the rows "Restart iDrive" (pages 115 and 120)
const u32 kModRiavvia115 = 454, kModRiavvia120 = 463;   // their texts
const u32 kConfermaMs = 10000;                    // the second press within this
const u32 kAttesaRiavvioMs = 60000;               // the unit should be down within this after the command answered
const u32 kNoOp = 59;

bmw::PluginApp* g_app = 0;
void* g_vtbl[2 + kVtblSlots];
volatile bool g_finito = false;

// ---- time and log ------------------------------------------------------------------------------------------------
u32 udiv32(u32 n, u32 d) {
    u32 q = 0, r = 0;
    if (!d) return 0;
    for (int i = 31; i >= 0; --i) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    return q;
}
u32 adessoMs() {
    long ts[2] = {0, 0};
    if (clock_gettime(CLOCK_MONOTONIC_Q, ts) == 0) return (u32)ts[0] * 1000u + udiv32((u32)ts[1], 1000000u);
    return (u32)time(0) * 1000u;
}
void scriviRiga(const char* path, const char* riga) {
    void* f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "%s\n", riga);
    fclose(f);
}
void scriviLog(const char* fmt, ...) {
    char msg[700];
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    __builtin_va_end(ap);
    int tmv[16];
    memset(tmv, 0, sizeof(tmv));
    time_t_q t = time(0);
    localtime_r(&t, tmv);
    char riga[800];
    snprintf(riga, sizeof(riga), "%02d:%02d:%02d UTC [%d] %s", tmv[2], tmv[1], tmv[0], getpid(), msg);
    scriviRiga(kLogShmem, riga);
}
const char* nomeDirent(void* ent) {               // QNX 6.5 struct dirent: name at 20 (64-bit ino) or 12
    const char* p = (const char*)ent;
    short len20 = *(const short*)(p + 18);
    if (len20 > 0 && len20 < 256 && strlen(p + 20) == (u32)len20) return p + 20;
    short len12 = *(const short*)(p + 10);
    if (len12 > 0 && len12 < 256 && strlen(p + 12) == (u32)len12) return p + 12;
    return 0;
}

// ---- small files ---------------------------------------------------------------------------------------------------
// the whole file (at most n-1 bytes) into b, 0-terminated; false if missing
bool leggiTesto(const char* path, char* b, u32 n) {
    int fd = open(path, O_RDONLY_Q);
    if (fd < 0) return false;
    u32 tot = 0;
    while (tot < n - 1) {
        ssize_t_q r = read(fd, b + tot, n - 1 - tot);
        if (r <= 0) break;
        tot += (u32)r;
    }
    close(fd);
    b[tot] = 0;
    return true;
}
unsigned char* leggiFile(const char* path, u32 max, u32* lunghezza) {
    int fd = open(path, O_RDONLY_Q);
    if (fd < 0) return 0;
    u32 cap = 64u * 1024u, tot = 0;
    unsigned char* b = (unsigned char*)malloc(cap);
    if (!b) { close(fd); return 0; }
    for (;;) {
        if (tot == cap) {
            if (cap >= max) { close(fd); free(b); return 0; }
            unsigned char* nb = (unsigned char*)malloc(cap * 2u);
            if (!nb) { close(fd); free(b); return 0; }
            memcpy(nb, b, tot);
            free(b);
            b = nb;
            cap *= 2u;
        }
        ssize_t_q r = read(fd, b + tot, cap - tot);
        if (r < 0) { close(fd); free(b); return 0; }
        if (r == 0) break;
        tot += (u32)r;
    }
    close(fd);
    *lunghezza = tot;
    return b;
}
int leggiNumero(const char* path) {
    char b[32];
    if (!leggiTesto(path, b, sizeof(b))) return 0;
    int v = 0;
    for (int i = 0; b[i] >= '0' && b[i] <= '9' && v < 100000; ++i) v = v * 10 + (b[i] - '0');
    return v;
}
void scriviNumero(const char* path, int v) {
    void* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%d\n", v);
    fclose(f);
}
// value of "key=" in a report of carimage-tool ("" if missing)
void campo(const char* testo, const char* chiave, char* out, u32 n) {
    out[0] = 0;
    u32 lc = strlen(chiave);
    const char* p = testo;
    while (*p) {
        if (strncmp(p, chiave, lc) == 0 && p[lc] == '=') {
            p += lc + 1;
            u32 k = 0;
            while (*p && *p != '\n' && *p != '\r' && k < n - 1) out[k++] = *p++;
            out[k] = 0;
            return;
        }
        while (*p && *p != '\n') ++p;
        if (*p) ++p;
    }
}
int numeroCampo(const char* testo, const char* chiave) {
    char v[16];
    campo(testo, chiave, v, sizeof(v));
    int n = 0;
    for (int i = 0; v[i] >= '0' && v[i] <= '9' && n < 100000; ++i) n = n * 10 + (v[i] - '0');
    return n;
}
bool uguali(const char* a, const char* b) { return strncmp(a, b, 256) == 0; }
void copia(char* d, const char* s, u32 n) {
    u32 i = 0;
    for (; s[i] && i + 1 < n; ++i) d[i] = s[i];
    d[i] = 0;
}
// ASCII only on the screen (the texts of plugins are ASCII: Velox)
void soloAscii(char* s) {
    for (; *s; ++s) if ((unsigned char)*s < 32 || (unsigned char)*s > 126) *s = '?';
}

// ---- screen -----------------------------------------------------------------------------------------------------
const u32 kPrimoModello = 441, kNumModelli = 40;
char g_testo[kNumModelli][128];

void riga(u32 modello, const char* fmt, ...) {
    char t[128];
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    vsnprintf(t, sizeof(t), fmt, ap);
    __builtin_va_end(ap);
    if (!t[0]) { t[0] = ' '; t[1] = 0; }
    soloAscii(t);
    if (modello < kPrimoModello || modello - kPrimoModello >= kNumModelli) return;
    char* prima = g_testo[modello - kPrimoModello];
    if (strncmp(prima, t, sizeof(t)) == 0) return;
    memcpy(prima, t, sizeof(t));
    g_app->updateModel(modello, t);
}
void mostraImmagine(u32 modello, const unsigned char* dati, u32 n) {
    unsigned char spazio[64] __attribute__((aligned(8)));
    memset(spazio, 0, sizeof(spazio));
    bmw::Image* img = new (spazio) bmw::Image(dati, n);
    g_app->updateModel(modello, *img);
    // bmw::Image exports no destructor: its two members are destroyed by hand (as MINI Sport, Velox)
    reinterpret_cast<bmw::BufferStream*>(spazio + 4)->~BufferStream();
    reinterpret_cast<bmw::BasicString<char>*>(spazio)->~BasicString();
}

// ---- rows without a text are hidden (properties 2 selectable and 3 visible of the row, as MTools and SportTest set
// them): an empty row in the middle of a list took the focus (emulator, request 2026-12-22_1935)
const u32 kRigaVista0 = 200, kNumViste = 48;       // component ids 200-247 (plugin/make.py)
signed char g_vista[kNumViste];                    // what the HMI was told: 0 not told, 1 shown, -1 hidden
void proprietaBool(u32 componente, u32 proprieta, bool v) {
    unsigned char spazio[256] __attribute__((aligned(8)));
    memset(spazio, 0, sizeof(spazio));
    bmw::Parcel* p = new (spazio) bmw::Parcel(v);
    g_app->setProperty(componente, proprieta, *p);
    parcelDistruggi(spazio);
}
void vista(u32 componente, bool si) {
    signed char v = si ? 1 : -1;
    if (componente < kRigaVista0 || componente >= kRigaVista0 + kNumViste || g_vista[componente - kRigaVista0] == v) return;
    g_vista[componente - kRigaVista0] = v;
    proprietaBool(componente, 2, si);
    proprietaBool(componente, 3, si);
}

// ---- icons of the rows of the menu (raImageModel of every button: model + 100) ----------------------------------------
// a transparent 1x1 PNG clears an icon (a row without a file)
const unsigned char kVuoto[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x44, 0x41,
    0x54, 0x78, 0xDA, 0x63, 0x60, 0x60, 0x60, 0x60, 0x00, 0x00, 0x00, 0x05, 0x00, 0x01, 0x7A, 0xA8, 0x57, 0x50, 0x00, 0x00,
    0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
char g_icona[16][160];                  // file shown as icon of each row ("" none): sent again only when it changes
void iconaRiga(u32 riga, const char* path) {        // 0-7 rows of the menu, 8-15 of the gallery
    if (riga >= 16) return;
    const u32 modello = riga < 8 ? kModMenu0 + 100 + riga : kModGalleria0 + 100 + riga - 8;
    if (uguali(g_icona[riga], path ? path : "")) return;
    copia(g_icona[riga], path ? path : "", sizeof(g_icona[riga]));
    u32 n = 0;
    unsigned char* b = (path && path[0]) ? leggiFile(path, 256u * 1024u, &n) : 0;
    if (b) { mostraImmagine(modello, b, n); free(b); }
    else mostraImmagine(modello, kVuoto, sizeof(kVuoto));
}

// ---- the stick ------------------------------------------------------------------------------------------------------
char g_file[kMaxFile][200];           // full paths of the PNG files listed
char g_nomeFile[kMaxFile][64];        // their names
u32 g_nFile = 0, g_totFile = 0;
char g_cartellaTrovata[160] = "";

bool finisceConPng(const char* n) {
    u32 l = strlen(n);
    if (l < 5) return false;
    const char* e = n + l - 4;
    return e[0] == '.' && (e[1] == 'p' || e[1] == 'P') && (e[2] == 'n' || e[2] == 'N') && (e[3] == 'g' || e[3] == 'G');
}
bool prima(const char* a, const char* b) {      // a before b (bytewise)
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a < (unsigned char)*b;
}
void leggiChiavetta() {
    g_nFile = 0; g_totFile = 0; g_cartellaTrovata[0] = 0;
    void* d = opendir("/mnt");
    if (!d) return;
    void* e;
    while ((e = readdir(d)) != 0 && !g_cartellaTrovata[0]) {
        const char* n = nomeDirent(e);
        if (!n || strncmp(n, "umass", 5) != 0) continue;
        char c[160];
        snprintf(c, sizeof(c), "/mnt/%s/%s", n, kCartella);
        void* dc = opendir(c);
        if (!dc) continue;
        copia(g_cartellaTrovata, c, sizeof(g_cartellaTrovata));
        void* f;
        while ((f = readdir(dc)) != 0) {
            const char* fn = nomeDirent(f);
            if (!fn || fn[0] == '.' || !finisceConPng(fn) || strlen(fn) >= 64) continue;
            ++g_totFile;
            // keep the first kMaxFile in name order
            u32 pos = g_nFile;
            while (pos > 0 && prima(fn, g_nomeFile[pos - 1])) --pos;
            if (pos >= kMaxFile) continue;
            u32 ultimo = g_nFile < kMaxFile ? g_nFile : kMaxFile - 1;
            for (u32 k = ultimo; k > pos; --k) { copia(g_nomeFile[k], g_nomeFile[k - 1], 64); copia(g_file[k], g_file[k - 1], 200); }
            copia(g_nomeFile[pos], fn, 64);
            snprintf(g_file[pos], sizeof(g_file[pos]), "%s/%s", c, fn);
            if (g_nFile < kMaxFile) ++g_nFile;
        }
        closedir(dc);
    }
    closedir(d);
}

// ---- carimage-tool jobs ---------------------------------------------------------------------------------------------
enum Lavoro { L_NIENTE = 0, L_STARTED, L_HEALTHY, L_SCAN, L_PREPARE, L_APPLY, L_RESTORE, L_REBOOT, L_GALLERY };
const char* const kNomeLavoro[] = {"", "started", "healthy", "scan", "prepare", "apply", "restore", "reboot", "gallery"};
Lavoro g_lavoro = L_NIENTE;
u32 g_inizioLavoro = 0;
char g_rapporto[200] = "";
char g_testoRapporto[24576];         // the gallery of a BMW: about 40 pictures, 200 bytes each

bool stessiByte(const unsigned char* a, const unsigned char* b, u32 n) {
    for (u32 i = 0; i < n; ++i) if (a[i] != b[i]) return false;
    return true;
}

// copies carimage-tool of the plugin folder into /var/opt/carimageplus (executable) when missing or different
bool preparaTool() {
    char src[200];
    snprintf(src, sizeof(src), "%s/carimage-tool", kDirPlugin);
    u32 n = 0, m = 0;
    unsigned char* a = leggiFile(src, 1u << 20, &n);
    if (!a) { scriviLog("ERROR: %s missing", src); return false; }
    unsigned char* b = leggiFile(kTool, 1u << 20, &m);
    bool uguale = b && m == n && stessiByte(a, b, n);
    if (b) free(b);
    if (!uguale) {
        mkdir(kDati, 0755);
        char tmp[200];
        snprintf(tmp, sizeof(tmp), "%s.new", kTool);
        int fd = open(tmp, O_WRONLY_Q | O_CREAT_Q | O_TRUNC_Q, 0755);
        u32 fatti = 0;
        if (fd >= 0) {
            while (fatti < n) {
                int w = write(fd, a + fatti, n - fatti);
                if (w <= 0) break;
                fatti += (u32)w;
            }
            close(fd);
        }
        if (fd < 0 || fatti != n || chmod(tmp, 0755) != 0 || rename(tmp, kTool) != 0) {
            unlink(tmp);
            free(a);
            scriviLog("ERROR: cannot copy carimage-tool to %s", kTool);
            return false;
        }
        scriviLog("carimage-tool (%u bytes) copied to %s", n, kTool);
    }
    free(a);
    return true;
}

// starts carimage-tool <cmd> [a1] [a2] --out <report>; false if a job is running or the start failed
bool avvia(Lavoro l, const char* a1, const char* a2, const char* a3 = 0, const char* a4 = 0) {
    if (g_lavoro != L_NIENTE) return false;
    snprintf(g_rapporto, sizeof(g_rapporto), "%s/%s.txt", kDati, kNomeLavoro[l]);
    unlink(g_rapporto);
    char c0[] = "carimage-tool", c1[16], c2[200] = "", c3[200] = "", c4[200] = "", c5[200] = "", cOut[] = "--out", cRap[200];
    copia(c1, kNomeLavoro[l], sizeof(c1));
    copia(cRap, g_rapporto, sizeof(cRap));
    char* argv[12];
    int k = 0;
    argv[k++] = c0; argv[k++] = c1;
    if (a1) { copia(c2, a1, sizeof(c2)); argv[k++] = c2; }
    if (a2) { copia(c3, a2, sizeof(c3)); argv[k++] = c3; }
    if (a3) { copia(c4, a3, sizeof(c4)); argv[k++] = c4; }
    if (a4) { copia(c5, a4, sizeof(c5)); argv[k++] = c5; }
    char cLang[] = "--lang", cEn[] = "en";
    argv[k++] = cLang; argv[k++] = cEn;
    argv[k++] = cOut; argv[k++] = cRap; argv[k] = 0;
    char e0[] = "PATH=/bin:/usr/bin:/sbin:/usr/sbin";
    char e1[] = "LD_LIBRARY_PATH=/lib:/usr/lib:/proc/boot:/opt/sys/lib";
    char* envp[96] = {e0, e1, 0};
    if (l == L_REBOOT) {
        // OnOffDSICommander gets the environment of the HMI without LD_PRELOAD (it breaks the tools without graphics:
        // NBT-AAD), with the library folders MTools gives it (its author ran the restart in his car with them) and
        // /opt/car/lib after them (nbt-evo-toolkit); carimage-tool passes it on unchanged
        static char r0[] = "PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/sys/bin:/opt/car/bin:/opt/core/bin";
        static char r1[] = "LD_LIBRARY_PATH=/lib:/usr/lib:/boot/lib:/opt/sys/lib:/fs/sda0/lib:/lib/graphics/omap5430:/opt/car/lib:/opt/core/lib";
        static char r2[] = "GRAPHICS_ROOT=/lib/graphics/omap5430";
        int ne = 0;
        envp[ne++] = r0;
        envp[ne++] = r1;
        envp[ne++] = r2;
        for (char** e = environ; e && *e && ne < 94; ++e) {
            if (!strncmp(*e, "LD_PRELOAD=", 11) || !strncmp(*e, "PATH=", 5) || !strncmp(*e, "LD_LIBRARY_PATH=", 16)
                || !strncmp(*e, "GRAPHICS_ROOT=", 14)) continue;
            envp[ne++] = *e;
        }
        envp[ne] = 0;
    }
    int nulla = open("/dev/null", O_RDWR_Q);
    int fds[3] = {nulla, nulla, nulla};
    // struct inheritance of QNX 6.5 (spawn.h): flags +0, pgroup +4, sigmask +8, sigdefault +16 (sigset_t = 2 longs)
    unsigned char eredita[256] __attribute__((aligned(8)));
    memset(eredita, 0, sizeof(eredita));
    u32 flag = 0x00000002u | 0x00000004u | 0x00002000u;   // SPAWN_SETSIGMASK | SPAWN_SETSIGDEF | SPAWN_NOZOMBIE
    memcpy(eredita, &flag, 4);
    sigfillset(eredita + 16);                              // every signal at its default in the child; mask empty
    int pid = spawn(kTool, nulla >= 0 ? 3 : 0, nulla >= 0 ? fds : 0, eredita, argv, envp);
    if (nulla >= 0) close(nulla);
    if (pid <= 0) { scriviLog("spawn %s %s: FAILED (%d)", kTool, c1, pid); return false; }
    g_lavoro = l;
    g_inizioLavoro = adessoMs();
    scriviLog("job %s started (pid %d)%s%s", c1, pid, a1 ? " " : "", a1 ? a1 : "");
    return true;
}

// ---- what the pages show --------------------------------------------------------------------------------------
char g_serie[8] = "";
int g_bersagli = 0, g_modificate = 0;
bool g_scanFatto = false;
char g_erroreScan[128] = "";
char g_scelto[200] = "", g_nomeScelto[64] = "";   // picture of the row with the focus (menu or gallery): path and name
u32 g_pagina = 0;                       // page on the screen (focus event of its state)
char g_aperto[200] = "";                // file of the preview page now open (path), fixed when the page opens
char g_preparato[200] = "";             // file whose preparation is running or is in work/ (path), "" none
int g_esito = 0;                        // preparation of g_preparato: 0 running/none, 1 ready, -1 refused
char g_breve[64] = "";                  // its short text
bool g_pronto = false;                  // work/ holds the pictures of g_preparato, ready to install
char g_installato[200] = "";            // file installed last (path): its page does not prepare it again
bool g_rimesseDaSole = false;           // carimage-tool put the factory pictures back at this start (3 short starts)
u32 g_oraScan = 0;                      // end of the last scan (ms); a page reopened within kScanValidoMs reads no again
const u32 kScanValidoMs = 20000;
// what to do when the running job ends
bool g_vuoleGalleria = false, g_vuoleScan = false, g_vuolePrepare = false, g_vuoleApply = false, g_vuoleRestore = false, g_vuoleRiavvio = false;
// "Restart iDrive": first press (ms, 0 none), command answered ok (ms, 0 none), its row back to its label (ms)
u32 g_primaPressione = 0, g_oraRiavvio = 0, g_rigaRiavvioFino = 0;
void rigaRiavvio(const char* t) {
    riga(kModRiavvia115, "%s", t);
    riga(kModRiavvia120, "%s", t);
}
// a text for 10 s, then the label again
void rigaRiavvioPer10s(const char* t) {
    rigaRiavvio(t);
    g_rigaRiavvioFino = adessoMs() + kConfermaMs;
    if (!g_rigaRiavvioFino) g_rigaRiavvioFino = 1;
}

// ---- the car moves: no restart (driving.speedActual of the car data, {"speedActual":N}, as MINI Sport reads it)
volatile int g_velocita = -1;           // km/h, -1 not known
bool cambioVelocita(void*, const bmw::BasicString<u16>& valore) {
    const u16* p = valore.raw();
    static const char chiave[] = "speedActual\":";
    for (u32 i = 0; p && p[i] && i < 512; ++i) {
        u32 k = 0;
        while (chiave[k] && p[i + k] == (u16)chiave[k]) ++k;
        if (chiave[k]) continue;
        const u16* q = p + i + k;
        while (*q == ' ') ++q;
        if (*q < '0' || *q > '9') return true;                   // null, negative: not a speed
        int v = 0;
        while (*q >= '0' && *q <= '9' && v < 1000) v = v * 10 + (*q++ - '0');
        if (*q == '.' && !v) for (++q; *q >= '0' && *q <= '9'; ++q) if (*q != '0') v = 1;    // 0.5: it moves
        g_velocita = v;
        return true;
    }
    return true;
}

// the short text of a carimage-tool report ("short="), with a capital first letter; "" if the report has none
void testoBreve(const char* t, char* out, u32 n) {
    campo(t, "short", out, n);
    if (out[0] >= 'a' && out[0] <= 'z') out[0] = (char)(out[0] - 'a' + 'A');
}
// files shown in the menu: all when they are 5 at most, otherwise 4 and a row that says how many are left out
u32 fileMostrati() { return g_totFile > kMaxFile ? kMaxFile - 1 : g_nFile; }
// the icons of the menu: row 0 the thumbnail of the car now, rows 1-5 those of the PNG files, row 6 none (the gallery),
// row 7 the round arrow. The row with the focus (g_fuoco, from its selectAction) shows its icon with the mark at the left
// (sel/ of the thumbnails, made by carimage-tool; ripristina-sel.png); a row without a thumbnail shows the mark alone
// (segno.png)
int g_fuoco = 0;
void iconaMenu(u32 r, const char* dir, const char* nome, bool sel) {
    char p[200];
    if (dir && nome) {
        snprintf(p, sizeof(p), sel ? "%s/sel/%s" : "%s/%s", dir, nome);
        if (access(p, F_OK_Q) == 0) { iconaRiga(r, p); return; }
    }
    if (!sel) { iconaRiga(r, 0); return; }
    snprintf(p, sizeof(p), "%s/segno.png", kDirPlugin);
    iconaRiga(r, p);
}
void iconeMenu() {
    u32 mostrati = fileMostrati();
    iconaMenu(0, g_scanFatto ? kMiniature : 0, "_auto.png", g_fuoco == 0);
    for (u32 i = 0; i < kMaxFile; ++i)
        iconaMenu(1 + i, g_scanFatto && i < mostrati ? kMiniature : 0, i < mostrati ? g_nomeFile[i] : 0, g_fuoco == 1 + (int)i);
    iconaMenu(kRigaGalleria, 0, 0, g_fuoco == (int)kRigaGalleria);
    char p[200];
    snprintf(p, sizeof(p), "%s/%s", kDirPlugin, g_fuoco == (int)kRigaRipristino ? "ripristina-sel.png" : "ripristina.png");
    iconaRiga(kRigaRipristino, p);
}
// ---- the pictures in the head unit (page 130) ------------------------------------------------------------------------
const u32 kMaxGalleria = 48;
char g_galNome[kMaxGalleria][24];
char g_galPath[kMaxGalleria][200];
u32 g_nGal = 0, g_galInizio = 0;        // pictures; the first one on the page
int g_galStato = 0;                     // 0 not read, 1 read, -1 failed
int g_galFuoco = 0;
const char* const kGalleria = "/var/opt/carimageplus/gallery";      // 63x54 thumbnails made by carimage-tool gallery
void mostraGalleria() {
    for (u32 i = 0; i < kRigheGalleria; ++i) {
        char nome[40] = "";
        bool vuota = false;
        u32 k = g_galInizio + i;
        bool c = i < kPerPagina && g_galStato > 0 && k < g_nGal;
        if (c) {
            riga(kModGalleria0 + i, "%s", g_galNome[k]);
            snprintf(nome, sizeof(nome), "%s.png", g_galNome[k]);
            for (char* q = nome; *q; ++q) if (*q == ' ') *q = '_';           // as carimage-tool names them
        } else if (i == 0) {
            riga(kModGalleria0, g_galStato == 0 ? "Reading the pictures..." : g_galStato < 0 ? "Not readable: see the log" : "No other pictures here");
        } else if (i == kPerPagina && g_nGal > kPerPagina) {
            u32 da = g_galInizio + kPerPagina < g_nGal ? g_galInizio + kPerPagina : 0;
            u32 a = da + kPerPagina < g_nGal ? da + kPerPagina : g_nGal;
            riga(kModGalleria0 + i, "Show %u-%u of %u", da + 1, a, g_nGal);
        } else {
            riga(kModGalleria0 + i, " ");
            vuota = true;
        }
        vista(240 + i, !vuota || (int)i == g_galFuoco);          // never the row with the focus
        iconaMenu(8 + i, c ? kGalleria : 0, c ? nome : 0, (int)i == g_galFuoco);
    }
}
void scegli(const char* path, const char* nome) {
    copia(g_scelto, path, sizeof(g_scelto));
    copia(g_nomeScelto, nome, sizeof(g_nomeScelto));
}
// the picture of the row of the gallery with the focus becomes the chosen one ("" none)
void scegliGalleria() {
    u32 k = g_galInizio + (u32)g_galFuoco;
    if ((u32)g_galFuoco < kPerPagina && g_galStato > 0 && k < g_nGal) scegli(g_galPath[k], g_galNome[k]);
    else scegli("", "");
}
void finitoGalleria(const char* t) {
    char r[16];
    campo(t, "result", r, sizeof(r));
    if (!uguali(r, "ok")) { g_galStato = -1; mostraGalleria(); return; }
    int n = numeroCampo(t, "gallery");
    g_nGal = 0;
    for (int i = 0; i < n && g_nGal < kMaxGalleria; ++i) {
        char k[24];
        snprintf(k, sizeof(k), "g%d.name", i);
        campo(t, k, g_galNome[g_nGal], sizeof(g_galNome[0]));
        snprintf(k, sizeof(k), "g%d.path", i);
        campo(t, k, g_galPath[g_nGal], sizeof(g_galPath[0]));
        if (g_galNome[g_nGal][0] && g_galPath[g_nGal][0]) ++g_nGal;
    }
    g_galStato = 1;
    g_galInizio = 0;
    if (g_pagina == kStatoGalleria) scegliGalleria();       // the focus came on its row while the pictures were read
    mostraGalleria();
}

// the file of the row of the menu with the focus becomes the chosen one ("" none)
void scegliMenu() {
    u32 i = (u32)(g_fuoco - 1);
    if (g_fuoco > 0 && i < fileMostrati()) scegli(g_file[i], g_nomeFile[i]);
    else scegli("", "");
}
// the rows of the files with no text are hidden, never the one with the focus
void righeMenu() {
    u32 usate = fileMostrati() + (!g_nFile || g_totFile > kMaxFile ? 1 : 0);
    for (u32 i = 0; i < kMaxFile; ++i) vista(201 + i, i < usate || g_fuoco == 1 + (int)i);
}

// the menu is a list of the iDrive (as MINI Connected): a row is cut after about 34 characters, so every text is shorter
// row 0 the car now (its thumbnail), rows 1-5 the PNG files of the stick (their thumbnails), row 6 the pictures in
// the head unit, row 7 factory pictures back
void mostraMenu() {
    if (g_erroreScan[0]) riga(kModMenu0, "%s", g_erroreScan);
    else if (g_rimesseDaSole) riga(kModMenu0, "Factory: show after restart");
    else if (!g_scanFatto) riga(kModMenu0, "Reading the car...");
    else if (!g_modificate) riga(kModMenu0, "%s: factory pictures", g_serie);
    else if (g_modificate == g_bersagli) riga(kModMenu0, "%s: pictures changed", g_serie);
    else riga(kModMenu0, "%s: %d of %d changed", g_serie, g_modificate, g_bersagli);
    u32 mostrati = fileMostrati();
    for (u32 i = 0; i < kMaxFile; ++i) {
        if (i < mostrati) {
            riga(kModMenu0 + 1 + i, "%s", g_nomeFile[i]);
            continue;
        }
        if (i == 0) riga(kModMenu0 + 1, g_cartellaTrovata[0] ? "No PNG in %s" : "Put the PNG files in %s", kCartella);
        else if (i == mostrati && g_totFile > kMaxFile) riga(kModMenu0 + 1 + i, "+%u more PNG: %u shown", g_totFile - mostrati, mostrati);
        else riga(kModMenu0 + 1 + i, " ");
    }
    riga(kModMenu0 + kRigaGalleria, "Pictures in the head unit");
    riga(kModMenu0 + kRigaRipristino, "Put the factory ones back");
    righeMenu();
    iconeMenu();
}
void mostraRipristino() {
    if (g_rimesseDaSole) riga(kModRipr0, "Put back automatically");
    else if (!g_scanFatto) riga(kModRipr0, "Reading the pictures...");
    else if (g_modificate) riga(kModRipr0, "%d of %d pictures changed", g_modificate, g_bersagli);
    else riga(kModRipr0, "All factory (%d pictures)", g_bersagli);
}

void finitoScan(const char* t) {
    char r[16];
    campo(t, "result", r, sizeof(r));
    if (!uguali(r, "ok")) {
        testoBreve(t, g_erroreScan, sizeof(g_erroreScan));
        if (!g_erroreScan[0]) copia(g_erroreScan, "Not readable: see the log", sizeof(g_erroreScan));
        g_scanFatto = false;
        return;
    }
    g_erroreScan[0] = 0;
    campo(t, "series", g_serie, sizeof(g_serie));
    g_bersagli = numeroCampo(t, "targets");
    g_modificate = 0;
    for (int i = 0; i < g_bersagli && i < 16; ++i) {
        char k[24], v[24];
        snprintf(k, sizeof(k), "t%d.state", i);
        campo(t, k, v, sizeof(v));
        if (!uguali(v, "originale")) ++g_modificate;
    }
    g_scanFatto = true;
    g_oraScan = adessoMs();
}
// the preview page shows the result of the preparation only of its own file: the picture and the short text, or why
// the PNG is not usable; nothing of another file
void mostraEsito() {
    if (g_esito > 0) {
        char p[200];
        snprintf(p, sizeof(p), "%s/preview.png", kWork);
        u32 n = 0;
        unsigned char* b = leggiFile(p, 2u << 20, &n);
        if (b) { mostraImmagine(kModAnteprima, b, n); free(b); }
        else mostraImmagine(kModAnteprima, kVuoto, sizeof(kVuoto));
        riga(kModAnte0, "%s", g_breve[0] ? g_breve : "Ready");
    } else {
        mostraImmagine(kModAnteprima, kVuoto, sizeof(kVuoto));
        // the reason alone: with "Not usable: " it was cut at the right of the menu
        riga(kModAnte0, "%s", g_breve[0] ? g_breve : "Not usable: see the log");
    }
}
void finitoPrepare(const char* t) {
    char r[16];
    campo(t, "result", r, sizeof(r));
    if (uguali(r, "ok")) { testoBreve(t, g_breve, sizeof(g_breve)); g_esito = 1; g_pronto = true; }
    else { testoBreve(t, g_breve, sizeof(g_breve)); g_esito = -1; g_pronto = false; }
    if (g_pagina == kStatoAnteprima && uguali(g_aperto, g_preparato)) mostraEsito();
}
void finitoApply(const char* t) {
    char r[16], breve[64];
    campo(t, "result", r, sizeof(r));
    testoBreve(t, breve, sizeof(breve));
    riga(kModAnte0 + 2, "%s", breve[0] ? breve : (uguali(r, "ok") ? "Done" : "Failed: see the log"));
    if (uguali(r, "ok")) { copia(g_installato, g_preparato, sizeof(g_installato)); g_rimesseDaSole = false; }
    g_pronto = false;
    g_app->updateModel(kModInstalla, false);
    g_vuoleScan = true;
}
void finitoRestore(const char* t) {
    char r[16], breve[64];
    campo(t, "result", r, sizeof(r));
    testoBreve(t, breve, sizeof(breve));
    riga(kModRipr0 + 1, "%s", breve[0] ? breve : "Failed: see the log");
    if (uguali(r, "ok")) {                  // the page says it at once, the scan after it confirms
        g_installato[0] = 0;
        g_modificate = 0;
        g_rimesseDaSole = false;
        mostraRipristino();
    }
    g_app->updateModel(kModRimetti, false);
    g_vuoleScan = true;
}

void finitoRiavvio(const char* t) {
    char r[16], breve[64];
    campo(t, "result", r, sizeof(r));
    if (uguali(r, "ok")) {
        g_oraRiavvio = adessoMs();
        if (!g_oraRiavvio) g_oraRiavvio = 1;
        rigaRiavvio("Restarting...");
        return;
    }
    testoBreve(t, breve, sizeof(breve));
    rigaRiavvioPer10s(breve[0] ? breve : "Not restarted: see the log");
}

void controllaLavoro() {
    if (g_lavoro == L_NIENTE) return;
    u32 ora = adessoMs();
    int trascorsi = (int)(ora - g_inizioLavoro);
    bool finito = leggiTesto(g_rapporto, g_testoRapporto, sizeof(g_testoRapporto)) &&
                  (strncmp(g_testoRapporto, "done=1", 6) == 0 || (strlen(g_testoRapporto) > 7 && strncmp(g_testoRapporto + strlen(g_testoRapporto) - 7, "done=1\n", 7) == 0));
    if (!finito) {
        if (trascorsi > (int)kMaxJobMs) {
            scriviLog("job %s: no end after %u s, given up", kNomeLavoro[g_lavoro], kMaxJobMs / 1000);
            if (g_lavoro == L_PREPARE) riga(kModAnte0, "Too slow: stopped, see the log");
            if (g_lavoro == L_APPLY) riga(kModAnte0 + 2, "No answer: see the log");
            if (g_lavoro == L_RESTORE) riga(kModRipr0 + 1, "No answer: see the log");
            if (g_lavoro == L_GALLERY) { g_galStato = -1; mostraGalleria(); }
            if (g_lavoro == L_REBOOT) rigaRiavvioPer10s("No answer: see the log");
            g_lavoro = L_NIENTE;
        }
        return;
    }
    Lavoro l = g_lavoro;
    g_lavoro = L_NIENTE;
    char r[16], msg[128];
    campo(g_testoRapporto, "result", r, sizeof(r));
    campo(g_testoRapporto, "message", msg, sizeof(msg));
    scriviLog("job %s ended in %d ms: %s %s", kNomeLavoro[l], trascorsi, r, msg);
    switch (l) {
    case L_SCAN:
        finitoScan(g_testoRapporto);
        for (int i = 0; i < 6; ++i) copia(g_icona[i], "?", sizeof(g_icona[i]));   // thumbnails may have changed: send again
        mostraMenu();
        mostraRipristino();
        break;
    case L_PREPARE: finitoPrepare(g_testoRapporto); break;
    case L_APPLY: finitoApply(g_testoRapporto); break;
    case L_RESTORE: finitoRestore(g_testoRapporto); break;
    case L_REBOOT: finitoRiavvio(g_testoRapporto); break;
    case L_GALLERY: finitoGalleria(g_testoRapporto); break;
    case L_STARTED:
        if (numeroCampo(g_testoRapporto, "restored") > 0) {
            // the HMI has already read the new pictures: the factory ones show from the next start
            scriviLog("probation: factory pictures put back");
            g_rimesseDaSole = true;
            g_installato[0] = 0;
            mostraMenu();
            mostraRipristino();
        }
        break;
    default: break;
    }
}

// ---- the tick -------------------------------------------------------------------------------------------------
u32 g_inizio = 0, g_tick = 0;
bool g_sano = false, g_healthyFatto = false, g_toolOk = false, g_startedFatto = false;

void richiesteInCoda() {
    if (g_lavoro != L_NIENTE || !g_toolOk) return;
    if (g_vuoleApply) {
        g_vuoleApply = false;
        if (g_pronto && uguali(g_preparato, g_aperto) && avvia(L_APPLY, kWork, 0)) { riga(kModAnte0 + 2, "Installing..."); g_pronto = false; }
        return;
    }
    if (g_vuoleRestore) {
        g_vuoleRestore = false;
        if (avvia(L_RESTORE, 0, 0)) riga(kModRipr0 + 1, "Putting them back...");
        return;
    }
    if (g_vuoleRiavvio) {
        g_vuoleRiavvio = false;
        scriviNumero(kAvvii, 0);            // a restart on purpose is not a start that failed
        if (!avvia(L_REBOOT, 0, 0)) rigaRiavvioPer10s("Not restarted: see the log");
        return;
    }
    if (g_vuolePrepare) {
        g_vuolePrepare = false;
        // always the file of the page open now; what work/ held is gone (carimage-tool prepare empties it first)
        if (g_aperto[0] && avvia(L_PREPARE, g_aperto, kWork)) {
            copia(g_preparato, g_aperto, sizeof(g_preparato));
            g_esito = 0;
            g_pronto = false;
            g_breve[0] = 0;
            riga(kModAnte0 + 2, " ");
        }
        return;
    }
    if (g_vuoleGalleria) {
        g_vuoleGalleria = false;
        avvia(L_GALLERY, kGalleria, 0);
        return;
    }
    if (g_vuoleScan) {
        g_vuoleScan = false;
        if (g_cartellaTrovata[0]) avvia(L_SCAN, "--thumbs", kMiniature, "--pngdir", g_cartellaTrovata);
        else avvia(L_SCAN, "--thumbs", kMiniature);
        return;
    }
}

struct Giro { void** vptr; };
Giro  g_giro;
void* g_giroVtbl[5];
void giroNoop(void*) {}

void giroRun(void*) {
    if (!g_app || g_finito) return;
    u32 ora = adessoMs();
    ++g_tick;
    if (g_tick == 2) {
        g_toolOk = preparaTool();
        if (!g_toolOk) { copia(g_erroreScan, "carimage-tool missing: reinstall", sizeof(g_erroreScan)); mostraMenu(); }
    }
    if (g_toolOk && !g_startedFatto && g_tick >= 4 && g_lavoro == L_NIENTE) g_startedFatto = avvia(L_STARTED, 0, 0) || g_tick > 40;
    if (g_toolOk && g_startedFatto && !g_healthyFatto && ora - g_inizio > kSanoMs && g_lavoro == L_NIENTE) {
        g_healthyFatto = avvia(L_HEALTHY, 0, 0);
    }
    controllaLavoro();
    richiesteInCoda();
    if (g_primaPressione && (int)(ora - g_primaPressione) > (int)kConfermaMs) {
        g_primaPressione = 0;
        rigaRiavvio("Restart iDrive");
        scriviLog("restart: second press not given within %u s", kConfermaMs / 1000);
    }
    if (g_oraRiavvio && (int)(ora - g_oraRiavvio) > (int)kAttesaRiavvioMs) {
        g_oraRiavvio = 0;
        scriviLog("restart: the unit is still running %u s after the command", kAttesaRiavvioMs / 1000);
        rigaRiavvioPer10s("Not restarted: see the log");
    }
    if (g_rigaRiavvioFino && (int)(ora - g_rigaRiavvioFino) > 0) {
        g_rigaRiavvioFino = 0;
        rigaRiavvio("Restart iDrive");
    }
    if (!g_sano && ora - g_inizio > kSecondiSano * 1000) {
        g_sano = true;
        scriviNumero(kAvvii, 0);
        scriviLog("%u s running: start counted as good", kSecondiSano);
    }
    g_app->post(reinterpret_cast<bmw::Runnable*>(&g_giro), kTickMs);
}

void avviaGiro(bmw::PluginApp* app) {
    void** base = reinterpret_cast<void**>(dlsym((void*)-2 /* RTLD_DEFAULT on QNX */, "_ZTVN3bmw8RunnableE"));
    if (base) memcpy(g_giroVtbl, base, sizeof(g_giroVtbl));
    else { g_giroVtbl[0] = 0; g_giroVtbl[1] = 0; }
    g_giroVtbl[2] = reinterpret_cast<void*>(&giroNoop);
    g_giroVtbl[3] = reinterpret_cast<void*>(&giroNoop);
    g_giroVtbl[4] = reinterpret_cast<void*>(&giroRun);
    g_giro.vptr = g_giroVtbl + 2;
    app->post(reinterpret_cast<bmw::Runnable*>(&g_giro), kTickMs);
}

// ---- state events of the HMI (as Velox: handleEventWithMap, slot 29; event 1 focus key 4, event 11 visible key 23) --
void* g_eventoBase = 0;
u32 restoDivisione(u32 n, u32 d) {
    u32 r = 0;
    for (int i = 31; i >= 0; --i) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) r -= d;
    }
    return r;
}
struct NodoMappa { const NodoMappa* prossimo; const void* ignoto; u32 chiave; const unsigned char* valore; };
struct MappaHmi { const NodoMappa* const* secchi; u32 quanti; };
int boolDellaMappa(const void* mappa, u32 chiave) {
    if (!mappa) return -1;
    const MappaHmi* m = static_cast<const MappaHmi*>(mappa);
    if (!m->secchi || !m->quanti || m->quanti >= 0x80000000u) return -1;
    const NodoMappa* nodo = m->secchi[restoDivisione((chiave >> 4) | (chiave << 28), m->quanti)];
    for (u32 giri = 0; nodo && giri < 64; nodo = nodo->prossimo, ++giri) {
        if (nodo->chiave != chiave) continue;
        return nodo->valore ? (nodo->valore[4] ? 1 : 0) : -1;
    }
    return -1;
}
// a page that opens: the menu reads the stick and the car, the preview prepares the chosen file, the restore page
// reads the car (the work starts in the tick, in the plugin thread)
u32 g_ultimaPagina = 0, g_oraUltimaPagina = 0;
void paginaAperta(u32 stato) {
    u32 ora = adessoMs();
    g_pagina = stato;
    // the same page reported twice (focus event of the state and selectAction of its first row): once
    if (stato == g_ultimaPagina && ora - g_oraUltimaPagina < 1500) return;
    g_ultimaPagina = stato;
    g_oraUltimaPagina = ora;
    for (u32 i = 0; i < kNumViste; ++i) g_vista[i] = 0;      // told again for the page that opens
    bool scanVecchio = !g_scanFatto || (int)(ora - g_oraScan) > (int)kScanValidoMs;
    if (stato == kStatoMenu) {
        leggiChiavetta();
        scegliMenu();                       // the focus comes before the page: the files may be others now
        mostraMenu();
        if (scanVecchio) g_vuoleScan = true;
    } else if (stato == kStatoAnteprima) {
        // the file of the page is the row pressed in the menu (the last row with the focus), fixed now: what the page
        // shows and installs is only of this file
        riga(kModAnte0 + 1, "Install this picture");
        if (!g_scelto[0]) {
            g_aperto[0] = 0;
            mostraImmagine(kModAnteprima, kVuoto, sizeof(kVuoto));
            riga(kModAnte0, g_vuoleGalleria || g_lavoro == L_GALLERY ? "Still reading: go back" : "No picture chosen: go back");
            return;
        }
        copia(g_aperto, g_scelto, sizeof(g_aperto));
        bool suo = uguali(g_preparato, g_aperto);
        bool inCorso = suo && g_lavoro == L_PREPARE;
        if (!inCorso && !g_pronto && uguali(g_installato, g_aperto)) {
            if (suo && g_esito > 0) mostraEsito();          // its cars, from work/
            else mostraImmagine(kModAnteprima, kVuoto, sizeof(kVuoto));
            riga(kModAnte0, "Installed: shows after restart");
            return;
        }
        if (suo && !inCorso && g_esito != 0) { mostraEsito(); return; }   // prepared already: the same result
        mostraImmagine(kModAnteprima, kVuoto, sizeof(kVuoto));
        riga(kModAnte0, "Preparing the preview...");
        if (!inCorso) g_vuolePrepare = true;    // after the job running now, if any (it may be another file's)
    } else if (stato == kStatoGalleria) {
        if (g_galStato <= 0) { g_galStato = 0; if (g_lavoro != L_GALLERY) g_vuoleGalleria = true; }
        scegliGalleria();                   // the focus comes before the page: its row pressed at once is chosen
        mostraGalleria();
    } else if (stato == kStatoInstalla) {
        g_app->updateModel(kModInstalla, false);
        bool pronto = g_pronto && uguali(g_preparato, g_aperto);
        if (!pronto && g_lavoro != L_APPLY) riga(kModAnte0 + 2, g_lavoro == L_PREPARE || g_vuolePrepare ? "Wait for the preview" : " ");
    } else if (stato == kStatoRipristino) {
        riga(kModRipr0 + 1, " ");
        vista(232, false);                  // the result row: shown with its text
        mostraRipristino();
        g_app->updateModel(kModRimetti, false);
        if (scanVecchio) g_vuoleScan = true;
    }
}
bool appEventoMappa(bmw::PluginApp* self, unsigned stato, unsigned evento, const void* mappa) {
    if (evento == 1) {
        int valore = boolDellaMappa(mappa, 4);
        scriviLog("HMI: state %u focus %d", stato, valore);
        if (valore == 1) paginaAperta(stato);
    }
    typedef bool (*Base)(bmw::PluginApp*, unsigned, unsigned, const void*);
    return g_eventoBase ? reinterpret_cast<Base>(g_eventoBase)(self, stato, evento, mappa) : false;
}

// ---- actions --------------------------------------------------------------------------------------------------
// the object of the delegate is the action id (never 0: in MINI Sport s1 an object 0 never reached the plugin)
bool azione(void* oggetto, const bmw::Parcel&) {
    u32 id = (u32)(unsigned long)oggetto;
    scriviLog("action %u", id);
    if (id >= kSelMenu0 && id < kSelMenu0 + kRigheMenu) {                       // focus on a row of the menu: its mark
        g_fuoco = (int)(id - kSelMenu0);
        righeMenu();
        iconeMenu();
        // the HMI draws at the right of the menu the page of the row with the focus (110 for a file): its name there,
        // never the result of another file; nothing for the other rows
        u32 riga0 = id - kSelMenu0 - 1;
        bool file = id > kSelMenu0 && riga0 < fileMostrati();
        scegliMenu();
        if (g_pagina != kStatoAnteprima && g_pagina != kStatoInstalla) {
            mostraImmagine(kModAnteprima, kVuoto, sizeof(kVuoto));
            if (file) { riga(kModAnte0, "%s", g_nomeFile[riga0]); riga(kModAnte0 + 1, "Install this picture"); }
            else { riga(kModAnte0, " "); riga(kModAnte0 + 1, " "); }
        }
    }
    // focus on a row of the gallery: always noted (it comes before its page opens); it chooses only with the page open
    // (the HMI draws the gallery at the right of the menu too)
    if (id >= kSelGalleria0 && id < kSelGalleria0 + kRigheGalleria) g_galFuoco = (int)(id - kSelGalleria0);
    if (id >= kSelGalleria0 && id < kSelGalleria0 + kRigheGalleria && g_pagina == kStatoGalleria) {
        scegliGalleria();
        bool c = g_scelto[0] != 0;
        mostraGalleria();
        mostraImmagine(kModAnteprima, kVuoto, sizeof(kVuoto));
        riga(kModAnte0, "%s", c ? g_nomeScelto : " ");
        riga(kModAnte0 + 1, c ? "Install this picture" : " ");
    }
    if (id == kAzAltre) {
        if (g_galStato > 0 && g_nGal > kPerPagina) {
            g_galInizio = g_galInizio + kPerPagina < g_nGal ? g_galInizio + kPerPagina : 0;
            mostraGalleria();
        }
    } else if (id == kSelMenu0) {                                       // first row of the menu: the menu opened
        paginaAperta(kStatoMenu);
    } else if (id == kAzInstalla) {
        if (g_pronto && uguali(g_preparato, g_aperto)) {
            g_vuoleApply = true;
            g_app->updateModel(kModInstalla, true);
            riga(kModAnte0 + 2, "Installing...");
        } else {
            g_app->updateModel(kModInstalla, false);
            riga(kModAnte0 + 2, g_lavoro == L_PREPARE || g_vuolePrepare ? "Wait for the preview" : "Nothing to install");
        }
    } else if (id == kAzRiavvia) {
        u32 ora = adessoMs();
        if (g_vuoleRiavvio || g_lavoro == L_REBOOT || g_oraRiavvio) {
            scriviLog("restart: already asked");
        } else if (g_lavoro == L_APPLY || g_lavoro == L_RESTORE || g_vuoleApply || g_vuoleRestore) {
            g_primaPressione = 0;
            rigaRiavvioPer10s("Wait: pictures being changed");
        } else if (g_velocita > 0) {
            g_primaPressione = 0;
            rigaRiavvioPer10s("Stop the car first");
            scriviLog("restart refused: %d km/h", g_velocita);
        } else if (!g_primaPressione) {
            g_primaPressione = ora ? ora : 1;
            g_rigaRiavvioFino = 0;
            rigaRiavvio("Press again to restart");
            scriviLog("restart: first press, the second within %u s restarts the head unit", kConfermaMs / 1000);
        } else {
            g_primaPressione = 0;
            g_vuoleRiavvio = true;
            g_rigaRiavvioFino = 0;
            rigaRiavvio("Restarting...");
            scriviLog("restart: confirmed");
        }
    } else if (id == kAzRimetti) {
        vista(232, true);
        if (g_scanFatto && g_modificate == 0) { g_app->updateModel(kModRimetti, false); riga(kModRipr0 + 1, "Nothing to restore"); }
        else { g_vuoleRestore = true; g_app->updateModel(kModRimetti, true); riga(kModRipr0 + 1, "Putting them back..."); }
    }
    return true;
}

// ---- life cycle ------------------------------------------------------------------------------------------------
const u32 kAzioni[] = {20, 21, 22, 23, 24, 25, 26, 27, 31, 32, 33, 34, 35, 36, 50, 51, 52, 53, 54, 55, 56, 57,
                       kAzInstalla, kAzRimetti, kAzRiavvia, kAzAltre, kNoOp};

bool appOnInit(bmw::PluginApp* self) {
    for (u32 i = 0; i < sizeof(kAzioni) / sizeof(kAzioni[0]); ++i) {
        bmw::DelegatoAzione d;
        d.oggetto = (void*)(unsigned long)kAzioni[i];
        d.funzione = &azione;
        self->addHandler(kAzioni[i], d);
    }
    {
        bmw::BasicString<char> nome("driving.speedActual");
        bmw::DelegatoCds d;
        d.oggetto = (void*)1;
        d.funzione = &cambioVelocita;
        self->cdsAddPropertyChangedEventHandler(nome, 0, d);
    }
    bool ok = self->onInit();
    scriviLog("onInit base -> %d", (int)ok);
    g_inizio = adessoMs();
    for (u32 i = 0; i < kNumModelli; ++i) g_testo[i][0] = 0;
    for (int i = 0; i < 16; ++i) copia(g_icona[i], "?", sizeof(g_icona[i]));      // every icon sent once
    mostraMenu();
    mostraGalleria();
    riga(kModAnte0, " ");
    riga(kModAnte0 + 1, "Install this picture");
    riga(kModAnte0 + 2, " ");
    riga(kModRipr0 + 1, " ");
    rigaRiavvio("Restart iDrive");
    g_app->updateModel(kModInstalla, false);
    g_app->updateModel(kModRimetti, false);
    avviaGiro(self);
    return ok;
}
void appOnError(bmw::PluginApp*, u32 code, const bmw::BasicString<char>& text) {
    const char* s = text.raw();
    scriviLog("onError %u: %s", code, s ? s : "(null)");
}
void appOnFinalize(bmw::PluginApp* self) {
    scriviLog("onFinalize");
    g_finito = true;
    self->onFinalize();
}

bmw::PluginApp* creaApp(bmw::IDispatcher& dispatcher, const char* name, const bmw::Bundle& params, const bmw::Bundle& config) {
    scriviLog("create(%s) %s %s", name ? name : "(null)", NOME_PLUGIN, VERSIONE);
    if (access(kDisable, F_OK_Q) == 0) { scriviLog("off: %s exists", kDisable); return 0; }
    int avvii = leggiNumero(kAvvii);
    if (avvii >= (int)kMaxAvvii) {
        scriviLog("off: %d starts without reaching %u s (delete %s to try again)", avvii, kSecondiSano, kAvvii);
        return 0;
    }
    scriviNumero(kAvvii, avvii + 1);
    if (g_app) { scriviLog("create: already created"); return 0; }
    void* mem = malloc(bmw::kPluginAppStorage);
    if (!mem) return 0;
    memset(mem, 0, bmw::kPluginAppStorage);
    bmw::PluginApp* app = new (mem) bmw::PluginApp(dispatcher, bmw::BasicString<char>(name ? name : NOME_PLUGIN), 1, 0,
                                                   bmw::RHMI_INTERFACE_VERSION_1, params, config);
    void** base = *reinterpret_cast<void***>(app);
    memcpy(g_vtbl, base - 2, sizeof(g_vtbl));
    g_vtbl[2 + kSlotOnInit]     = reinterpret_cast<void*>(&appOnInit);
    g_vtbl[2 + kSlotOnError]    = reinterpret_cast<void*>(&appOnError);
    g_vtbl[2 + kSlotOnFinalize] = reinterpret_cast<void*>(&appOnFinalize);
    g_eventoBase = g_vtbl[2 + kSlotEventoMappa];
    g_vtbl[2 + kSlotEventoMappa] = reinterpret_cast<void*>(&appEventoMappa);
    *reinterpret_cast<void***>(app) = g_vtbl + 2;
    g_app = app;
    scriviLog("create: app %p, start no. %d", (void*)app, avvii + 1);
    return app;
}

void distruggiApp(void* app) {
    scriviLog("destroy(%p)", app);
    if (!app) return;
    g_finito = true;
    void** vt = *reinterpret_cast<void***>(app);
    reinterpret_cast<void (*)(void*)>(vt[1])(app);
    if (app == g_app) g_app = 0;
}

} // namespace

extern "C" {
struct InfoPlugin {
    u16 versionMajor;
    u16 versionMinor;
    const char* name;
    const char* vendor;
    u32 rhmiInterfaceVersion;
    bmw::PluginApp* (*create)(bmw::IDispatcher&, const char*, const bmw::Bundle&, const bmw::Bundle&);
    void (*destroy)(void*);
};
__attribute__((visibility("default"))) InfoPlugin pluginAppInfo = {
    1, 0, NOME_PLUGIN, "DeathWalkeR", 1, &creaApp, &distruggiApp
};
}
