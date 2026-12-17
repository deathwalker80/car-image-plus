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
    verifica(aspetta([] { return testo(441) == "F60: immagini di fabbrica"; }, 400), "row 0: " + testo(441));
    verifica(finta_byte(541) > 500, "row 0: thumbnail of the car now (" + std::to_string(finta_byte(541)) + " bytes)");
    verifica(finta_byte(542) > 500 && finta_byte(543) > 100 && finta_byte(545) == 70, "rows 1-4: thumbnails of the good PNG, none for the broken one ("
             + std::to_string(finta_byte(542)) + ", " + std::to_string(finta_byte(543)) + ", " + std::to_string(finta_byte(545)) + ")");
    verifica(finta_byte(547) > 500, "row 6: restore icon");
    verifica(testo(442) == "a-mia-f60.png" && testo(443) == "b-opaca.png" && testo(444) == "c-grande.png" && testo(445) == "d-rotta.png",
             "files of the stick in name order: " + testo(442) + " | " + testo(443) + " | " + testo(444) + " | " + testo(445));
    verifica(testo(446) == "+2 altri PNG: ne mostro 4", "6 PNG: 4 shown and the row of the others: " + testo(446));
    verifica(testo(447) == "Rimetti quelle di fabbrica", "row 6: restore");
    {   // the mark of the row with the focus: its icon from sel/ (or segno.png), the others without
        const std::string T = "/var/opt/carimageplus/thumbs/", P = "/opt/hmi/ID5/data/ro/Plugins/CarImagePlus/";
        auto dim = [](const std::string& f) { return (int)leggi(f).size(); };
        verifica(dim(T + "sel/_auto.png") > 500 && finta_byte(541) == dim(T + "sel/_auto.png"), "focus on row 0: its icon with the mark");
        verifica(finta_byte(547) == dim(P + "ripristina.png"), "row 6 without focus: no mark");
        finta_premi(21);
        verifica(finta_byte(542) == dim(T + "sel/a-mia-f60.png") && finta_byte(541) == dim(T + "_auto.png"), "focus on row 1: mark moved from row 0 to row 1");
        finta_premi(25);
        verifica(finta_byte(546) == dim(P + "segno.png") && finta_byte(542) == dim(T + "a-mia-f60.png"), "focus on the row of the other PNG: the mark alone");
        finta_premi(26);
        verifica(finta_byte(547) == dim(P + "ripristina-sel.png") && finta_byte(546) == 70, "focus on row 6: restore icon with the mark");
        finta_premi(20);
        for (int i = 0; i < 4; ++i) tick();
    }

    puts("== 512x256 picture: preview, install");
    finta_premi(21);                             // focus on a-mia-f60.png
    apri(110, 31);
    verifica(aspetta([] { return contiene(testo(451), "pronte"); }, 600), "row 451: " + testo(451));
    verifica(testo(451) == "4 pronte, alcune adattate all'auto", "512x256 of the big tile: big ones kept, small ones made from it: " + testo(451));
    verifica(finta_byte(71) > 1000, "preview picture sent (" + std::to_string(finta_byte(71)) + " bytes)");
    int prima = g_spawn_count;
    apri(110, 31);                               // reported again (back from 115): no new preparation
    for (int i = 0; i < 8; ++i) tick();
    verifica(g_spawn_count == prima, "same file opened again: no new preparation");
    apri(115, 32);
    verifica(finta_bool(81) == 0, "checkbox off when the page opens");
    finta_premi(40);
    verifica(finta_bool(81) == 1, "checkbox on after the press");
    verifica(aspetta([] { return testo(453) != "Installazione in corso..." && testo(453) != " "; }, 600) && testo(453) == "Fatto: si vede dopo il riavvio", "row 453: " + testo(453));
    std::string nuovo = leggi("/mnt/umass0/car-image/a-mia-f60.png");
    verifica(leggi(std::string(RO) + NOMI[0]) != fabbrica[0], "live big picture changed");
    bool repoUguale = true;
    for (size_t i = 0; i < 4; ++i) repoUguale = repoUguale && leggi(std::string(REPO) + NOMI[i]) == repo0[i];
    verifica(repoUguale, "repository copies byte-for-byte the same");
    verifica(aspetta([] { return testo(441) == "F60: immagini cambiate"; }, 400), "menu after the install: " + testo(441));

    apri(110, 31);
    for (int i = 0; i < 8; ++i) tick();
    verifica(testo(451) == "Installata: si vede dopo il riavvio", "page of the installed file, no new preparation: " + testo(451));
    puts("== 1200x600 picture: fitted");
    apri(100, 20);
    for (int i = 0; i < 20; ++i) tick();
    finta_premi(23);
    apri(110, 31);
    verifica(aspetta([] { return testo(451) == "Preparo l'anteprima..."; }, 20) && aspetta([] { return testo(451) != "Preparo l'anteprima..."; }, 600), "row 451: " + testo(451));
    verifica(testo(451) == "4 pronte, adattate all'auto", "fitted to the place of the factory car: " + testo(451));

    puts("== opaque PNG");
    apri(100, 20);
    for (int i = 0; i < 20; ++i) tick();
    finta_premi(22);
    apri(110, 31);
    verifica(aspetta([] { return testo(451) == "Preparo l'anteprima..."; }, 20) && aspetta([] { return testo(451) != "Preparo l'anteprima..."; }, 600), "row 451: " + testo(451));
    verifica(testo(451) == "Non usabile: sfondo non trasparente", "refused: background not transparent: " + testo(451));
    apri(115, 32);
    finta_premi(40);
    for (int i = 0; i < 4; ++i) tick();
    verifica(finta_bool(81) == 0 && testo(453) == "Niente da installare", "install refused: " + testo(453));

    puts("== broken file");
    apri(100, 20);
    for (int i = 0; i < 20; ++i) tick();
    finta_premi(24);
    apri(110, 31);
    verifica(aspetta([] { return testo(451) == "Preparo l'anteprima..."; }, 20) && aspetta([] { return testo(451) != "Preparo l'anteprima..."; }, 600), "row 451: " + testo(451));
    verifica(testo(451) == "Non usabile: PNG rovinato", "refused: " + testo(451));

    puts("== factory pictures back");
    apri(120, 33);
    verifica(aspetta([] { return testo(461) == "4 immagini cambiate su 4"; }, 400), "row 461: " + testo(461));
    finta_premi(41);
    verifica(finta_bool(82) == 1, "checkbox on");
    verifica(aspetta([] { return testo(462) != "Ripristino in corso..." && testo(462) != " "; }, 600) && testo(462) == "Fatto: si vede dopo il riavvio", "row 462: " + testo(462));
    bool tutte = true;
    for (size_t i = 0; i < 4; ++i) tutte = tutte && leggi(std::string(RO) + NOMI[i]) == fabbrica[i];
    verifica(tutte, "the 4 live pictures are the factory ones again");
    apri(100, 20);
    verifica(aspetta([] { return testo(441) == "F60: immagini di fabbrica"; }, 400), "menu: " + testo(441));
    apri(120, 33);
    verifica(aspetta([] { return testo(461) == "Tutte di fabbrica (4 immagini)"; }, 400), "row 461: " + testo(461));
    finta_premi(41);
    verifica(finta_bool(82) == 0 && testo(462) == "Niente da rimettere", "nothing to put back: " + testo(462));

    puts("== healthy after the minute");
    verifica(aspetta([] { return contiene(leggi("/var/opt/carimageplus/healthy.txt"), "done=1"); }, 400), "healthy run");
    verifica(contiene(leggi("/dev/shmem/CarImagePlus.avvii"), "0"), "start counted as good");
    verifica(!contiene(leggi("/dev/shmem/CarImagePlus.log"), "given up"), "no job given up (request 1935: started/healthy given up at once)");
    aspetta([] { return contiene(leggi("/dev/shmem/CarImagePlus.log"), "job healthy ended"); }, 40);
    std::string logp = leggi("/dev/shmem/CarImagePlus.log");
    verifica(contiene(logp, "job started ended") && contiene(logp, "job healthy ended"), "started and healthy read to their end");

    printf("%d OK, %d KO\n", g_ok, g_ko);
    return g_ko ? 1 : 0;
}
