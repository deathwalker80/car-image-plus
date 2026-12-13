// Car Image Plus - the whole plugin (car_image_plus.cpp) run on the PC against a stand-in of the HMI framework
// (test/hmi_finta.cpp) and of the libc of QNX (test/sys_finto.c: spawn, opendir/readdir), starting the PC build of
// carimage-tool as the plugin does in the car. Build and run: sh plugin/test/plugin_host.sh (it writes /opt/hmi,
// /fs/sda0, /var/opt, /mnt/umass0 and /dev/shmem as the head unit has them: run it only in a throw-away container).
//
// The HMI is played as in the car: create, onInit through the vtable, the posted runnable every tick (250 ms of
// simulated time, 20 ms of real time so that carimage-tool can work), the focus event of every page (state, event 1,
// key 4) and the selectAction of its first row, the press of the checkboxes (raAction).
// Scenarios: menu (car and files of the stick); a 512x256 picture kept as it is, installed, the live files new and the
// repository copies untouched; a 1200x600 picture fitted; an opaque PNG refused with its message; a broken file
// refused; the factory pictures put back; "healthy" after the minute; disable file; 3 short starts.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>

typedef unsigned int u32;

extern "C" {
int finta_avvia();
void finta_tick();
u32 finta_byte(u32 modello);
const char* finta_testo(u32 modello);
int finta_bool(u32 modello);
int finta_premi(u32 azione);
int finta_evento(u32 stato, u32 evento, u32 chiave, bool valore);
void finto_raccogli(void);
extern int g_spawn_count;
}

static int g_ok = 0, g_ko = 0;
static void verifica(bool c, const std::string& cosa) {
    if (c) { ++g_ok; printf("  OK  %s\n", cosa.c_str()); } else { ++g_ko; printf("  KO  %s\n", cosa.c_str()); }
}
static std::string leggi(const std::string& p) {
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return "";
    std::string s;
    char b[65536];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}
static std::string testo(u32 m) { return finta_testo(m); }
static bool contiene(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }

static void tick() {
    finta_tick();
    finto_raccogli();
    usleep(20000);
}
// ticks until cond() or n ticks
template <class F> static bool aspetta(F cond, int n) {
    for (int i = 0; i < n; ++i) { if (cond()) return true; tick(); }
    return cond();
}
static void apri(u32 stato, u32 selPrimaRiga) {
    finta_evento(stato, 1, 4, true);
    if (selPrimaRiga) finta_premi(selPrimaRiga);
}

static const char* RO = "/opt/hmi/ID5/data/ro/mini/id6l/assetDB/2DWidgets/Hero/512x256/Hero_ID6_F60/";
static const char* REPO = "/fs/sda0/repository/istep/opt/hmi/ID5/data/ro/mini/id6l/assetDB/2DWidgets/Hero/512x256/Hero_ID6_F60/";
static const char* NOMI[] = {"id6_f60_herographic.png", "id6_f60_smallherographic.png", "id6_f60phev_herographic.png",
                             "id6_f60phev_smallherographic.png"};

int main(int argc, char** argv) {
    const char* modo = argc > 1 ? argv[1] : "tutto";
    if (strcmp(modo, "spento") == 0) {           // the disable file: create returns nothing
        verifica(finta_avvia() == 0, "disable file: the plugin does not start");
        printf("%d OK, %d KO\n", g_ok, g_ko);
        return g_ko ? 1 : 0;
    }
    if (strcmp(modo, "avvii") == 0) {            // 3 starts that never reached 30 s
        verifica(finta_avvia() == 0, "3 short starts: the plugin stays off");
        printf("%d OK, %d KO\n", g_ok, g_ko);
        return g_ko ? 1 : 0;
    }
    std::vector<std::string> fabbrica, repo0;
    for (const char* n : NOMI) { fabbrica.push_back(leggi(std::string(RO) + n)); repo0.push_back(leggi(std::string(REPO) + n)); }

    puts("== start");
    verifica(finta_avvia() == 1, "create + onInit, tick posted");
    verifica(testo(452) == "Installa questa immagine", "row 452 written at start");
    verifica(aspetta([] { return access("/var/opt/carimageplus/carimage-tool", X_OK) == 0; }, 8), "carimage-tool copied to /var/opt/carimageplus, executable");
    verifica(aspetta([] { return contiene(leggi("/var/opt/carimageplus/started.txt"), "done=1"); }, 200), "started run at the start");

    puts("== menu");
    apri(100, 20);
    verifica(aspetta([] { return contiene(testo(441), "Auto F60"); }, 400), "row 0: " + testo(441));
    verifica(contiene(testo(441), "4 immagini") && contiene(testo(441), "tutte di fabbrica"), "4 pictures, all factory");
    verifica(testo(442) == "a-mia-f60.png" && testo(443) == "b-opaca.png" && testo(444) == "c-grande.png" && testo(445) == "d-rotta.png",
             "files of the stick in name order: " + testo(442) + " | " + testo(443) + " | " + testo(444) + " | " + testo(445));
    verifica(testo(447) == "Rimetti le immagini di fabbrica", "row 6: restore");

    puts("== 512x256 picture: preview, install");
    finta_premi(21);                             // focus on a-mia-f60.png
    apri(110, 30);
    verifica(aspetta([] { return contiene(testo(451), "pronte"); }, 600), "row 451: " + testo(451));
    verifica(contiene(testo(451), "tenute come sono"), "kept as they are (512x256)");
    verifica(finta_byte(71) > 1000, "preview picture sent (" + std::to_string(finta_byte(71)) + " bytes)");
    int prima = g_spawn_count;
    apri(110, 30);                               // reported again (back from 115): no new preparation
    for (int i = 0; i < 8; ++i) tick();
    verifica(g_spawn_count == prima, "same file opened again: no new preparation");
    apri(115, 32);
    verifica(finta_bool(81) == 0, "checkbox off when the page opens");
    finta_premi(40);
    verifica(finta_bool(81) == 1, "checkbox on after the press");
    verifica(aspetta([] { return contiene(testo(453), "cambiate") || contiene(testo(453), "non riuscit"); }, 600), "row 453: " + testo(453));
    std::string nuovo = leggi("/mnt/umass0/car-image/a-mia-f60.png");
    verifica(leggi(std::string(RO) + NOMI[0]) != fabbrica[0], "live big picture changed");
    bool repoUguale = true;
    for (size_t i = 0; i < 4; ++i) repoUguale = repoUguale && leggi(std::string(REPO) + NOMI[i]) == repo0[i];
    verifica(repoUguale, "repository copies byte-for-byte the same");
    verifica(aspetta([] { return contiene(testo(441), "cambiate"); }, 400), "menu after the install: " + testo(441));

    puts("== 1200x600 picture: fitted");
    apri(100, 20);
    for (int i = 0; i < 20; ++i) tick();
    finta_premi(23);
    apri(110, 30);
    verifica(aspetta([] { return contiene(testo(451), "c-grande.png") && contiene(testo(451), "pronte"); }, 600), "row 451: " + testo(451));
    verifica(contiene(testo(451), "adattate"), "fitted to the place of the factory car");

    puts("== opaque PNG");
    apri(100, 20);
    for (int i = 0; i < 20; ++i) tick();
    finta_premi(22);
    apri(110, 30);
    verifica(aspetta([] { return contiene(testo(451), "b-opaca.png") && !contiene(testo(451), "preparo"); }, 600), "row 451: " + testo(451));
    verifica(contiene(testo(451), "trasparente"), "refused: background not transparent");
    apri(115, 32);
    finta_premi(40);
    for (int i = 0; i < 4; ++i) tick();
    verifica(finta_bool(81) == 0 && contiene(testo(453), "Niente da installare"), "install refused: " + testo(453));

    puts("== broken file");
    apri(100, 20);
    for (int i = 0; i < 20; ++i) tick();
    finta_premi(24);
    apri(110, 30);
    verifica(aspetta([] { return contiene(testo(451), "d-rotta.png") && !contiene(testo(451), "preparo"); }, 600), "row 451: " + testo(451));
    verifica(!contiene(testo(451), "pronte"), "refused");

    puts("== factory pictures back");
    apri(120, 33);
    verifica(aspetta([] { return contiene(testo(461), "cambiate su"); }, 400), "row 461: " + testo(461));
    finta_premi(41);
    verifica(finta_bool(82) == 1, "checkbox on");
    verifica(aspetta([] { return contiene(testo(462), "rimesse") || contiene(testo(462), "non riuscit"); }, 600), "row 462: " + testo(462));
    bool tutte = true;
    for (size_t i = 0; i < 4; ++i) tutte = tutte && leggi(std::string(RO) + NOMI[i]) == fabbrica[i];
    verifica(tutte, "the 4 live pictures are the factory ones again");
    apri(100, 20);
    verifica(aspetta([] { return contiene(testo(441), "tutte di fabbrica"); }, 400), "menu: " + testo(441));
    apri(120, 33);
    verifica(aspetta([] { return contiene(testo(461), "quelle di fabbrica"); }, 400), "row 461: " + testo(461));
    finta_premi(41);
    verifica(finta_bool(82) == 0 && contiene(testo(462), "Niente da rimettere"), "nothing to put back: " + testo(462));

    puts("== healthy after the minute");
    verifica(aspetta([] { return contiene(leggi("/var/opt/carimageplus/healthy.txt"), "done=1"); }, 400), "healthy run");
    verifica(contiene(leggi("/dev/shmem/CarImagePlus.avvii"), "0"), "start counted as good");

    printf("%d OK, %d KO\n", g_ok, g_ko);
    return g_ko ? 1 : 0;
}
