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
int finta_vista(u32 componente);
void finta_cds(const char* proprieta, const char* json);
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
// a page opens: the focus event of its state (the only sign the plugin takes; the selectAction of a row of the page
// also comes from the page the HMI draws at the right of the menu)
static void apri(u32 stato) { finta_evento(stato, 1, 4, true); }

static const char* RO = "/opt/hmi/ID5/data/ro/mini/id6l/assetDB/2DWidgets/Hero/512x256/Hero_ID6_F60/";
static const char* REPO = "/fs/sda0/repository/istep/opt/hmi/ID5/data/ro/mini/id6l/assetDB/2DWidgets/Hero/512x256/Hero_ID6_F60/";
static const char* NOMI[] = {"id6_f60_herographic.png", "id6_f60_smallherographic.png", "id6_f60phev_herographic.png",
                             "id6_f60phev_smallherographic.png"};

int main(int argc, char** argv) {
    setenv("LD_PRELOAD", "/nonexistent-cip-hmi-preload.so", 1);   // the HMI has one: the restart command must not get it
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
    verifica(testo(452) == "Install this picture", "row 452 written at start");
    verifica(aspetta([] { return access("/var/opt/carimageplus/carimage-tool", X_OK) == 0; }, 8), "carimage-tool copied to /var/opt/carimageplus, executable");
    verifica(aspetta([] { return contiene(leggi("/var/opt/carimageplus/started.txt"), "done=1"); }, 200), "started run at the start");

    puts("== menu");
    apri(100);
    verifica(aspetta([] { return testo(441) == "F60: factory pictures"; }, 400), "row 0: " + testo(441));
    verifica(finta_byte(541) > 500, "row 0: thumbnail of the car now (" + std::to_string(finta_byte(541)) + " bytes)");
    verifica(finta_byte(542) > 500 && finta_byte(543) > 100 && finta_byte(545) == 70, "rows 1-4: thumbnails of the good PNG, none for the broken one ("
             + std::to_string(finta_byte(542)) + ", " + std::to_string(finta_byte(543)) + ", " + std::to_string(finta_byte(545)) + ")");
    verifica(finta_byte(548) > 500 && finta_byte(547) == 70, "row 7: restore icon; row 6: none");
    verifica(testo(442) == "a-mia-f60.png" && testo(443) == "b-opaca.png" && testo(444) == "c-grande.png" && testo(445) == "d-rotta.png",
             "files of the stick in name order: " + testo(442) + " | " + testo(443) + " | " + testo(444) + " | " + testo(445));
    verifica(testo(446) == "+2 more PNG: 4 shown", "6 PNG: 4 shown and the row of the others: " + testo(446));
    verifica(testo(447) == "Pictures in the head unit" && testo(448) == "Put the factory ones back", "rows 6 and 7: gallery, restore");
    {   // the mark of the row with the focus: its icon from sel/ (or segno.png), the others without
        const std::string T = "/var/opt/carimageplus/thumbs/", P = "/opt/hmi/ID5/data/ro/Plugins/CarImagePlus/";
        auto dim = [](const std::string& f) { return (int)leggi(f).size(); };
        verifica(dim(T + "sel/_auto.png") > 500 && finta_byte(541) == dim(T + "sel/_auto.png"), "focus on row 0: its icon with the mark");
        verifica(finta_byte(548) == dim(P + "ripristina.png"), "row 7 without focus: no mark");
        finta_premi(21);
        verifica(finta_byte(542) == dim(T + "sel/a-mia-f60.png") && finta_byte(541) == dim(T + "_auto.png"), "focus on row 1: mark moved from row 0 to row 1");
        finta_premi(25);
        verifica(finta_byte(546) == dim(P + "segno.png") && finta_byte(542) == dim(T + "a-mia-f60.png"), "focus on the row of the other PNG: the mark alone");
        finta_premi(26);
        verifica(finta_byte(547) == dim(P + "segno.png") && finta_byte(546) == 70, "focus on the gallery row: the mark alone");
        finta_premi(27);
        verifica(finta_byte(548) == dim(P + "ripristina-sel.png") && finta_byte(547) == 70, "focus on row 7: restore icon with the mark");
        verifica(testo(451) == " " && testo(452) == " ", "focus on the restore row: nothing at the right of the menu");
        finta_premi(22);
        verifica(testo(451) == "b-opaca.png" && testo(452) == "Install this picture" && finta_byte(71) == 70,
                 "focus on a file: its name at the right of the menu, no picture: " + testo(451));
        finta_premi(20);
        for (int i = 0; i < 4; ++i) tick();
    }

    puts("== the page drawn at the right of the menu (request 2026-12-17_0930: b-opaca showed and installed a-mia)");
    {
        finta_premi(21);                         // focus on a-mia-f60.png
        int s0 = g_spawn_count;
        finta_premi(31);                         // selectAction of the install row from the page at the right
        for (int i = 0; i < 8; ++i) tick();
        verifica(g_spawn_count == s0, "selectAction 31 in the menu: no preparation");
        finta_premi(22);                         // focus on b-opaca.png, then pressed
        apri(110);
        verifica(aspetta([] { return testo(451) != "Preparing the preview..."; }, 600) && testo(451) == "Background not clear",
                 "page of b-opaca: its own result: " + testo(451));
        verifica(finta_byte(71) == 70, "page of b-opaca: no picture");
        apri(115);
        finta_premi(40);
        for (int i = 0; i < 4; ++i) tick();
        verifica(finta_bool(81) == 0 && testo(453) == "Nothing to install", "install from b-opaca refused: " + testo(453));
        verifica(leggi(std::string(RO) + NOMI[0]) == fabbrica[0], "nothing installed");
        // a-mia opened, back to the menu while it is being prepared, c-grande opened: c-grande only
        apri(100);
        for (int i = 0; i < 20; ++i) tick();
        finta_premi(21);
        apri(110);
        verifica(aspetta([] { return contiene(leggi("/dev/shmem/CarImagePlus.log"), "job prepare started (pid") &&
                                     contiene(leggi("/dev/shmem/CarImagePlus.log"), "a-mia-f60.png"); }, 40), "a-mia being prepared");
        apri(100);
        finta_premi(23);
        apri(110);
        verifica(testo(451) == "Preparing the preview..." && finta_byte(71) == 70, "page of c-grande while a-mia is prepared: waiting, no picture: " + testo(451));
        verifica(aspetta([] { std::string l = leggi("/dev/shmem/CarImagePlus.log");
                              return l.rfind("c-grande.png") != std::string::npos && l.rfind("c-grande.png") > l.rfind("a-mia-f60.png") &&
                                     testo(451) != "Preparing the preview..."; }, 1200),
                 "c-grande prepared after a-mia: " + testo(451));
        verifica(testo(451) == "4 ready, fitted to the car", "page of c-grande: its own result: " + testo(451));
        std::string log = leggi("/dev/shmem/CarImagePlus.log");
        verifica(contiene(log, "job prepare started") && contiene(log, "c-grande.png"), "both prepared, c-grande last");
        apri(100);
        for (int i = 0; i < 20; ++i) tick();
        finta_premi(20);
        for (int i = 0; i < 4; ++i) tick();
    }

    puts("== 512x256 picture: preview, install");
    finta_premi(21);                             // focus on a-mia-f60.png
    apri(110);
    verifica(aspetta([] { return contiene(testo(451), "ready"); }, 600), "row 451: " + testo(451));
    verifica(testo(451) == "4 ready, some fitted", "512x256 of the big tile: big ones kept, small ones made from it: " + testo(451));
    verifica(finta_byte(71) > 1000, "preview picture sent (" + std::to_string(finta_byte(71)) + " bytes)");
    int prima = g_spawn_count;
    apri(110);                               // reported again (back from 115): no new preparation
    for (int i = 0; i < 8; ++i) tick();
    verifica(g_spawn_count == prima, "same file opened again: no new preparation");
    apri(115);
    verifica(finta_bool(81) == 0, "checkbox off when the page opens");
    finta_premi(40);
    verifica(finta_bool(81) == 1, "checkbox on after the press");
    verifica(aspetta([] { return testo(453) != "Installing..." && testo(453) != " "; }, 600) && testo(453) == "4 changed: show after restart", "row 453: " + testo(453));
    std::string nuovo = leggi("/mnt/umass0/car-image/a-mia-f60.png");
    verifica(leggi(std::string(RO) + NOMI[0]) != fabbrica[0], "live big picture changed");
    bool repoUguale = true;
    for (size_t i = 0; i < 4; ++i) repoUguale = repoUguale && leggi(std::string(REPO) + NOMI[i]) == repo0[i];
    verifica(repoUguale, "repository copies byte-for-byte the same");
    verifica(aspetta([] { return testo(441) == "F60: pictures changed"; }, 400), "menu after the install: " + testo(441));

    apri(110);
    for (int i = 0; i < 8; ++i) tick();
    verifica(testo(451) == "Installed: shows after restart", "page of the installed file, no new preparation: " + testo(451));
    puts("== 1200x600 picture: fitted");
    apri(100);
    for (int i = 0; i < 20; ++i) tick();
    finta_premi(23);
    apri(110);
    verifica(aspetta([] { return testo(451) == "Preparing the preview..."; }, 20) && aspetta([] { return testo(451) != "Preparing the preview..."; }, 600), "row 451: " + testo(451));
    verifica(testo(451) == "4 ready, fitted to the car", "fitted to the place of the factory car: " + testo(451));

    puts("== opaque PNG");
    apri(100);
    for (int i = 0; i < 20; ++i) tick();
    finta_premi(22);
    apri(110);
    verifica(aspetta([] { return testo(451) == "Preparing the preview..."; }, 20) && aspetta([] { return testo(451) != "Preparing the preview..."; }, 600), "row 451: " + testo(451));
    verifica(testo(451) == "Background not clear", "refused: background not transparent: " + testo(451));
    apri(115);
    finta_premi(40);
    for (int i = 0; i < 4; ++i) tick();
    verifica(finta_bool(81) == 0 && testo(453) == "Nothing to install", "install refused: " + testo(453));

    puts("== broken file");
    apri(100);
    for (int i = 0; i < 20; ++i) tick();
    finta_premi(24);
    apri(110);
    verifica(aspetta([] { return testo(451) == "Preparing the preview..."; }, 20) && aspetta([] { return testo(451) != "Preparing the preview..."; }, 600), "row 451: " + testo(451));
    verifica(testo(451) == "Damaged PNG", "refused: " + testo(451));

    puts("== factory pictures back");
    apri(120);
    verifica(aspetta([] { return testo(461) == "4 of 4 pictures changed"; }, 400), "row 461: " + testo(461));
    verifica(testo(463) == "Restart iDrive" && testo(454) == "Restart iDrive", "rows 463 and 454: " + testo(463) + " / " + testo(454));
    finta_premi(41);
    verifica(finta_bool(82) == 1, "checkbox on");
    {
        int s0 = g_spawn_count;
        finta_premi(42);                         // restart pressed while the restore is asked
        verifica(testo(463) == "Wait: pictures being changed" && testo(454) == testo(463) && g_spawn_count == s0, "restart refused while the pictures are changed: " + testo(463));
    }
    verifica(aspetta([] { return testo(462) != "Putting them back..." && testo(462) != " "; }, 600) && testo(462) == "4 restored: show after restart", "row 462: " + testo(462));
    verifica(testo(461) == "All factory (4 pictures)", "row 461 right after the restore: " + testo(461));
    bool tutte = true;
    for (size_t i = 0; i < 4; ++i) tutte = tutte && leggi(std::string(RO) + NOMI[i]) == fabbrica[i];
    verifica(tutte, "the 4 live pictures are the factory ones again");
    apri(100);
    verifica(aspetta([] { return testo(441) == "F60: factory pictures"; }, 400), "menu: " + testo(441));
    apri(120);
    verifica(aspetta([] { return testo(461) == "All factory (4 pictures)"; }, 400), "row 461: " + testo(461));
    finta_premi(41);
    verifica(finta_bool(82) == 0 && testo(462) == "Nothing to restore", "nothing to put back: " + testo(462));

    puts("== pictures in the head unit");
    {
        const std::string G = "/var/opt/carimageplus/gallery/";
        auto dim = [](const std::string& f) { return (int)leggi(f).size(); };
        int s0 = g_spawn_count;
        apri(100);
        for (int i = 0; i < 20; ++i) tick();
        finta_premi(26);
        finta_premi(50);                         // the page at the right of the menu: not open
        for (int i = 0; i < 8; ++i) tick();
        verifica(!contiene(leggi("/dev/shmem/CarImagePlus.log"), "job gallery"), "focus on the row in the menu: nothing read yet");
        apri(130);
        verifica(testo(471) == "Reading the pictures..." && testo(472) == " ", "page 130 opens: " + testo(471));
        verifica(finta_vista(240) == 1 && finta_vista(241) == -1 && finta_vista(247) == -1, "while reading: one row, the empty ones hidden");
        finta_premi(52);
        verifica(aspetta([] { return testo(471) != "Reading the pictures..."; }, 1200), "pictures read: " + testo(471));
        apri(110);                               // F54 pressed: its focus came while the pictures were read
        verifica(aspetta([] { return contiene(testo(451), "4 ready"); }, 600), "row focused while reading: chosen: " + testo(451));
        finta_premi(50);
        apri(130);
        verifica(testo(471) == "F45" && testo(472) == "F46" && testo(473) == "F54" && testo(476) == "F57" && testo(477) == "F66",
                 "7 cars in order: " + testo(471) + " " + testo(472) + " " + testo(473) + " " + testo(474) + " " + testo(475) + " " + testo(476) + " " + testo(477));
        verifica(testo(478) == "Show 8-8 of 8" || testo(478) == "Show 8-9 of 9", "last row: " + testo(478));
        verifica(dim(G + "sel/F45.png") > 300 && finta_byte(571) == dim(G + "sel/F45.png") && finta_byte(572) == dim(G + "F46.png"), "thumbnails, the mark on the first row");
        verifica(finta_vista(247) == 1, "row of the next pictures shown");
        finta_premi(57);
        verifica(finta_byte(571) == dim(G + "F45.png") && finta_byte(578) > 70, "focus on the last row: the mark there");
        finta_premi(43);
        verifica(contiene(testo(471), "J01") && testo(478) == "Show 1-7 of " + testo(478).substr(12), "next pictures: " + testo(471) + " | " + testo(478));
        verifica(finta_vista(240) == 1 && finta_vista(241) == -1 && finta_vista(246) == -1 && finta_vista(247) == 1, "second page: the 6 empty rows hidden");
        finta_premi(53);                         // an empty row of the second page, opened: nothing to install
        apri(110);
        verifica(contiene(testo(451), "No picture chosen"), "empty row opened: " + testo(451));
        apri(130);
        finta_premi(43);
        verifica(testo(471) == "F45", "first ones again: " + testo(471));
        finta_premi(52);                         // F54
        apri(110);
        verifica(g_spawn_count >= s0 && aspetta([] { return testo(451) != "Preparing the preview..."; }, 600) && contiene(testo(451), "4 ready"), "F54 prepared: " + testo(451));
        verifica(finta_byte(71) > 1000, "its preview");
        apri(115);
        finta_premi(40);
        verifica(aspetta([] { return testo(453) != "Installing..." && testo(453) != " "; }, 600) && testo(453) == "4 changed: show after restart", "installed: " + testo(453));
        apri(120);
        verifica(aspetta([] { return testo(461) == "4 of 4 pictures changed"; }, 400), "restore page: " + testo(461));
        finta_premi(41);
        verifica(aspetta([] { return testo(462) == "4 restored: show after restart"; }, 600), "factory pictures back: " + testo(462));
        bool f = true;
        for (size_t i = 0; i < 4; ++i) f = f && leggi(std::string(RO) + NOMI[i]) == fabbrica[i];
        verifica(f, "the 4 live pictures are the factory ones again");
        for (int i = 0; i < 60; ++i) tick();
    }

    puts("== rows of the gallery pressed at once");
    {
        apri(100);
        for (int i = 0; i < 20; ++i) tick();
        finta_premi(26);
        finta_premi(50);                         // the HMI: focus on its first row, then the page
        apri(130);
        apri(110);                               // pressed without turning
        verifica(aspetta([] { return contiene(testo(451), "4 ready"); }, 600), "first row pressed at once: " + testo(451));
        system("rm -rf /var/opt/carimageplus/gallery");
        finta_premi(54);
        apri(130);
        verifica(testo(475) == "F56", "back to the gallery: " + testo(475));
    }

    puts("== rows of the menu without a file");
    {
        system("mkdir -p /tmp/cip-via && mv /mnt/umass0/car-image/*.png /tmp/cip-via/ && cp /tmp/cip-via/a*.png /mnt/umass0/car-image/");
        finta_premi(24);                         // the focus on a row that is empty now
        apri(100);
        for (int i = 0; i < 10; ++i) tick();
        verifica(testo(444) == " " && finta_vista(201) == 1 && finta_vista(203) == -1 && finta_vista(204) == 1 && finta_vista(205) == -1,
                 "empty rows hidden, not the one with the focus");
        finta_premi(21);
        verifica(finta_vista(204) == -1, "hidden when the focus leaves it");
        system("mv /tmp/cip-via/*.png /mnt/umass0/car-image/");
        for (int i = 0; i < 40; ++i) tick();
        apri(110);
        apri(100);
        verifica(finta_vista(204) == 1 && finta_vista(205) == 1, "files back: rows back");
        apri(120);
        verifica(finta_vista(232) == -1, "page 120: empty result row hidden");
        for (int i = 0; i < 40; ++i) tick();
        finta_premi(41);
        verifica(finta_vista(232) == 1 && testo(462) != " ", "shown with its text: " + testo(462));
        for (int i = 0; i < 60; ++i) tick();
    }

    puts("== restart while the car moves");
    {
        int s0 = g_spawn_count;
        finta_cds("driving.speedActual", "{\"speedActual\":37}");
        finta_premi(42);
        verifica(testo(463) == "Stop the car first" && testo(454) == testo(463), "37 km/h: " + testo(463));
        finta_premi(42);
        for (int i = 0; i < 4; ++i) tick();
        verifica(g_spawn_count == s0 && testo(463) == "Stop the car first", "pressed again: still refused");
        finta_cds("driving.speedActual", "{\"speedActual\": 0.4}");
        finta_premi(42);
        verifica(testo(463) == "Stop the car first", "0.4 km/h: refused");
        finta_cds("driving.speedActual", "{\"speedActual\":0}");
    }

    puts("== restart of the head unit");
    verifica(aspetta([] { return testo(463) == "Restart iDrive"; }, 800), "row 463 back to its label after 10 s: " + testo(463));
    {
        int s0 = g_spawn_count;
        finta_premi(42);
        for (int i = 0; i < 3; ++i) tick();
        verifica(testo(463) == "Press again to restart" && testo(454) == testo(463) && g_spawn_count == s0, "first press: asks the second, nothing started: " + testo(463));
        verifica(aspetta([] { return testo(463) == "Restart iDrive"; }, 800) && g_spawn_count == s0, "no second press within 10 s: label again, nothing started");
        finta_premi(42);
        tick();
        finta_cds("driving.speedActual", "{\"speedActual\":5}");
        finta_premi(42);                         // it moves off between the two presses
        verifica(testo(463) == "Stop the car first" && g_spawn_count == s0, "moving at the second press: refused");
        finta_cds("driving.speedActual", "{\"speedActual\":0}");
        finta_premi(42);
        verifica(testo(463) == "Press again to restart", "stopped: two presses again");
        finta_premi(42);
        verifica(testo(463) == "Restarting...", "second press: " + testo(463));
        verifica(aspetta([] { return contiene(leggi("/var/opt/carimageplus/reboot.txt"), "done=1"); }, 400), "carimage-tool reboot run");
        verifica(contiene(leggi("/var/opt/carimageplus/reboot.txt"), "result=ok") && contiene(leggi("/var/opt/carimageplus/reboot-out.txt"), "fake /opt/car/bin/OnOffDSICommander appreset"),
                 "OnOffDSICommander appreset started: " + leggi("/var/opt/carimageplus/reboot-out.txt"));
        verifica(contiene(leggi("/var/opt/carimageplus/reboot-out.txt"), "env LD_LIBRARY_PATH=/lib:/usr/lib:/boot/lib:/opt/sys/lib:/fs/sda0/lib:/lib/graphics/omap5430:/opt/car/lib:/opt/core/lib\n")
                 && contiene(leggi("/var/opt/carimageplus/reboot-out.txt"), "env PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/sys/bin:/opt/car/bin:/opt/core/bin\n")
                 && contiene(leggi("/var/opt/carimageplus/reboot-out.txt"), "env LD_PRELOAD=\n"), "its PATH and LD_LIBRARY_PATH (MTools' folders first), no LD_PRELOAD");
        for (int i = 0; i < 4; ++i) tick();
        verifica(testo(463) == "Restarting..." && leggi("/dev/shmem/CarImagePlus.avvii") == "0\n", "waiting for the unit to go down; plugin start count 0: " + testo(463));
        int s1 = g_spawn_count;
        finta_premi(42);
        finta_premi(42);
        for (int i = 0; i < 3; ++i) tick();
        verifica(g_spawn_count == s1, "pressed again while waiting: nothing started again");
    }

    puts("== healthy after the minute");
    verifica(aspetta([] { return contiene(leggi("/var/opt/carimageplus/healthy.txt"), "done=1"); }, 400), "healthy run");
    verifica(contiene(leggi("/dev/shmem/CarImagePlus.avvii"), "0"), "start counted as good");
    verifica(!contiene(leggi("/dev/shmem/CarImagePlus.log"), "given up"), "no job given up (request 1935: started/healthy given up at once)");
    aspetta([] { return contiene(leggi("/dev/shmem/CarImagePlus.log"), "job healthy ended"); }, 40);
    std::string logp = leggi("/dev/shmem/CarImagePlus.log");
    verifica(contiene(logp, "job started ended") && contiene(logp, "job healthy ended"), "started and healthy read to their end");

    puts("== restart asked, unit still running after 60 s");
    verifica(aspetta([] { return testo(463) == "Not restarted: see the log"; }, 4000), "row 463: " + testo(463));

    printf("%d OK, %d KO\n", g_ok, g_ko);
    return g_ko ? 1 : 0;
}
