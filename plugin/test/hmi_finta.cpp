// Car Image Plus - stand-in of the HMI framework for test/plugin_host.cpp (PC only; from the one of MINI Velox).
// Only bmw_plugin.h here (its libc declarations clash with the system headers): the harness reaches what the plugin
// showed through the C functions at the end.
#include "../framework/bmw_plugin.h"

static unsigned long long g_oraMs = 1000000;                 // simulated monotonic time
extern "C" int clock_gettime(int, void* ts) {
    long* t = (long*)ts;
    t[0] = (long)(g_oraMs / 1000);
    t[1] = (long)((g_oraMs % 1000) * 1000000);
    return 0;
}

extern "C" char* strdup(const char*);

// the plugin asks the HMI for the vtable of bmw::Runnable with dlsym(RTLD_DEFAULT of QNX = -2): not on the PC
extern "C" void* dlsym(void*, const char*) { return 0; }

// ---- what the plugin showed: model -> picture id / bytes of a picture / text ------------------------------------
const u32 kMaxModelli = 4096;
static u32 g_immagine[kMaxModelli];
static u32 g_byteImmagine[kMaxModelli];
static char g_testo[kMaxModelli][256];
static bmw::Runnable* g_runnable = 0;
struct Cds { char nome[64]; bmw::DelegatoCds d; };
static Cds g_cds[16];
static u32 g_nCds = 0;
static void* g_vtFinto[40];
static u32 g_popupEvento = 0, g_popupAperto = 0, g_popupAperture = 0, g_popupChiusure = 0;
static int g_bool[kMaxModelli];                               // raBoolModel: -1 never set, 0 / 1
signed char g_vista[2][kMaxModelli];
struct Azione { u32 id; bmw::DelegatoAzione d; };
static Azione g_azioni[64];
static u32 g_nAzioni = 0;
static bmw::PluginApp* g_app = 0;                            // the app made by create

static void copiaTesto(char* dst, const char* src, u32 n) {
    u32 i = 0;
    for (; src && src[i] && i + 1 < n; ++i) dst[i] = src[i];
    dst[i] = 0;
}

namespace bmw {
}
// the char string constructors are used (inline) by the framework header before this file can specialise them: they are
// defined under their mangled names, as in the PC test of MINI Sport Plus
extern "C" void bsCreaV(char** self, const char* s) __asm__("_ZN3bmw11BasicStringIcEC1EPKc");
extern "C" void bsCreaV(char** self, const char* s) { *self = strdup(s ? s : ""); }
extern "C" void bsCopiaV(char** self, char* const* o) __asm__("_ZN3bmw11BasicStringIcEC1ERKS1_");
extern "C" void bsCopiaV(char** self, char* const* o) { *self = strdup(*o); }
extern "C" void bsDistruggiV(char** self) __asm__("_ZN3bmw11BasicStringIcED1Ev");
extern "C" void bsDistruggiV(char** self) { free(*self); }
namespace bmw {
template <> BasicString<u16>::BasicString(const u16* s) {
    u32 n = 0;
    while (s[n]) ++n;
    m_data = (u16*)malloc((n + 1) * 2);
    memcpy(m_data, s, (n + 1) * 2);
}
template <> BasicString<u16>::~BasicString() { free(m_data); }
BufferStream::~BufferStream() {}
// as the real one: a BasicString<char> first (the plugin destroys it by hand, then a BufferStream at +4); the size
// is kept at +16 for the test
Image::Image(const unsigned char*, u32 size) {
    char* nome = strdup("png");
    memcpy(m_storage, &nome, sizeof(nome));
    memcpy(m_storage + 16, &size, 4);
}
ImageID::ImageID(u32 id) { memcpy(m_storage, &id, 4); }
Parcel::Parcel(bool v) { m_storage[0] = v ? 1 : 0; }
Parcel::Parcel(int v) { memcpy(m_storage, &v, 4); }

static bool onInitFinto(PluginApp*) { return true; }
PluginApp::PluginApp(IDispatcher&, BasicString<char>, u32, u32, RHMIInterfaceVersion, const Bundle&, const Bundle&) {
    for (int i = 0; i < 40; ++i) g_vtFinto[i] = (void*)&onInitFinto;
    *reinterpret_cast<void***>(this) = g_vtFinto + 2;
}
// rows shown (1) or hidden (-1): properties 2 and 3 of the component, a bool
void PluginApp::setProperty(u32 c, u32 p, const Parcel& v) {
    bool si = reinterpret_cast<const unsigned char*>(&v)[0] != 0;
    if (c < kMaxModelli && (p == 2 || p == 3)) g_vista[p - 2][c] = si ? 1 : -1;
}
void PluginApp::post(Runnable* r, u32) { g_runnable = r; }
void PluginApp::updateModel(u32 m, const char* t) { if (m < kMaxModelli) copiaTesto(g_testo[m], t, 256); }
void PluginApp::updateModel(u32 m, const Image& im) {
    u32 n;
    memcpy(&n, reinterpret_cast<const unsigned char*>(&im) + 16, 4);
    if (m < kMaxModelli) g_byteImmagine[m] = n;
}
void PluginApp::updateModel(u32 m, const ImageID& im) { u32 id; memcpy(&id, &im, 4); if (m < kMaxModelli) g_immagine[m] = id; }
void PluginApp::updateModel(u32 m, bool v) { if (m < kMaxModelli) g_bool[m] = v ? 1 : 0; }
void PluginApp::addHandler(u32 id, const DelegatoAzione& d) { if (g_nAzioni < 64) { g_azioni[g_nAzioni].id = id; g_azioni[g_nAzioni].d = d; ++g_nAzioni; } }
// popupEvent: open; with Parcel(false): close (as HmiMain3D CPopupEvent::perform)
void PluginApp::triggerEvent(u32 e) { g_popupEvento = e; g_popupAperto = 1; ++g_popupAperture; }
void PluginApp::triggerEvent(u32 e, const Parcel& p) {
    if (reinterpret_cast<const unsigned char*>(&p)[0]) { g_popupEvento = e; g_popupAperto = 1; ++g_popupAperture; }
    else { g_popupAperto = 0; ++g_popupChiusure; }
}
void PluginApp::cdsAddPropertyChangedEventHandler(BasicString<char>& p, u32, const DelegatoCds& d) {
    if (g_nCds < 16) { copiaTesto(g_cds[g_nCds].nome, p.raw(), 64); g_cds[g_nCds].d = d; ++g_nCds; }
}
bool PluginApp::onInit() { return true; }
void PluginApp::onFinalize() {}
} // namespace bmw

void parcelDistruggi(void*) {}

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
extern InfoPlugin pluginAppInfo;

// create + onInit through slot 22 of the vtable, as the HMI does: 1 if both worked and a tick was posted
int finta_avvia() {
    for (u32 i = 0; i < kMaxModelli; ++i) g_bool[i] = -1;
    static char spazio[64];
    bmw::IDispatcher& disp = *reinterpret_cast<bmw::IDispatcher*>(spazio);
    const bmw::Bundle& bun = *reinterpret_cast<const bmw::Bundle*>(spazio);
    bmw::PluginApp* app = pluginAppInfo.create(disp, "CarImagePlus", bun, bun);
    if (!app) return 0;
    g_app = app;
    void** vt = *reinterpret_cast<void***>(app);
    bool ok = reinterpret_cast<bool (*)(bmw::PluginApp*)>(vt[22])(app);
    return ok && g_runnable ? 1 : 0;
}
// a state event of the HMI (handleEventWithMap, slot 29) with one bool in the map, laid out as the HMI's
// Map<uint, Variant> (17 buckets, bucket = ror(key, 4) mod 17)
int finta_evento(u32 stato, u32 evento, u32 chiave, bool valore) {
    struct Nodo { const Nodo* prossimo; const void* ignoto; u32 chiave; const unsigned char* valore; };
    struct Mappa { const Nodo* const* secchi; u32 quanti; u32 resto[4]; };
    static unsigned char contenitore[8];
    static Nodo nodo;
    static const Nodo* secchi[17];
    static Mappa mappa;
    memset(contenitore, 0, 8);
    contenitore[4] = valore ? 1 : 0;
    for (int i = 0; i < 17; ++i) secchi[i] = 0;
    nodo.prossimo = 0; nodo.ignoto = 0; nodo.chiave = chiave; nodo.valore = contenitore;
    secchi[((chiave >> 4) | (chiave << 28)) % 17] = &nodo;
    mappa.secchi = secchi; mappa.quanti = 17;
    void** vt = *reinterpret_cast<void***>(g_app);
    return reinterpret_cast<bool (*)(bmw::PluginApp*, unsigned, unsigned, const void*)>(vt[29])(g_app, stato, evento, &mappa) ? 1 : 0;
}
void finta_tick() {
    void** vt = *reinterpret_cast<void***>(g_runnable);
    reinterpret_cast<void (*)(void*)>(vt[2])(g_runnable);
    g_oraMs += 250;
}
void finta_cds(const char* proprieta, const char* json) {
    u16 w[400];
    u32 n = 0;
    for (; json[n] && n < 399; ++n) w[n] = (u16)(unsigned char)json[n];
    w[n] = 0;
    bmw::BasicString<u16> s(w);
    for (u32 i = 0; i < g_nCds; ++i)
        if (strncmp(g_cds[i].nome, proprieta, 64) == 0) g_cds[i].d.funzione(g_cds[i].d.oggetto, s);
}
u32 finta_cds_registrate() { return g_nCds; }
int finta_bool(u32 m) { return m < kMaxModelli ? g_bool[m] : -1; }
// the press of a component whose action is a raAction: the handler registered for it (0 = none registered)
int finta_premi(u32 azione) {
    for (u32 i = 0; i < g_nAzioni; ++i)
        if (g_azioni[i].id == azione) { bmw::Parcel p(true); return g_azioni[i].d.funzione(g_azioni[i].d.oggetto, p) ? 1 : 2; }
    return 0;
}
u32 finta_immagine(u32 m) { return m < kMaxModelli ? g_immagine[m] : 0; }
u32 finta_byte(u32 m) { return m < kMaxModelli ? g_byteImmagine[m] : 0; }
const char* finta_testo(u32 m) { return m < kMaxModelli ? g_testo[m] : ""; }
u32 finta_popup_aperto() { return g_popupAperto; }
u32 finta_popup_evento() { return g_popupEvento; }
u32 finta_popup_aperture() { return g_popupAperture; }
u32 finta_popup_chiusure() { return g_popupChiusure; }
}
extern "C" int finta_vista(u32 componente) { return g_vista[0][componente] == g_vista[1][componente] ? g_vista[0][componente] : 99; }
