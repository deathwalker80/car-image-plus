// Declarations of the NBT EVO HMI plugin framework (libAppFramework.A.so / libCoreFramework.A.so on hu-omap),
// as used by NBT-AAD and by the iDrive Plus plugins. Only what the apps here call. No headers of the head unit
// are needed: the names below are linked against the libraries copied from your own head unit (build/link/).
#ifndef NBT_EVO_APPS_BMW_PLUGIN_H
#define NBT_EVO_APPS_BMW_PLUGIN_H

typedef unsigned int   u32;
typedef unsigned short u16;
typedef int            ssize_t_q;
typedef long           time_t_q;

extern "C" {
void* malloc(u32);
void  free(void*);
void* memset(void*, int, u32);
void* memcpy(void*, const void*, u32);
u32   strlen(const char*);
int   strncmp(const char*, const char*, u32);
int   snprintf(char*, u32, const char*, ...);
int   vsnprintf(char*, u32, const char*, __builtin_va_list);
void* fopen(const char*, const char*);
int   fclose(void*);
int   fprintf(void*, const char*, ...);
int   open(const char*, int, ...);
ssize_t_q read(int, void*, u32);
int   close(int);
int   access(const char*, int);
int   unlink(const char*);
int   mkdir(const char*, unsigned);
void* opendir(const char*);
void* readdir(void*);
int   closedir(void*);
time_t_q time(time_t_q*);
void* localtime_r(const time_t_q*, void*);
int   clock_gettime(int, void*);
void* dlsym(void*, const char*);
int   getpid(void);
}

enum { O_RDONLY_Q = 0, F_OK_Q = 0, CLOCK_MONOTONIC_Q = 2 /* QNX 6 */ };

inline void* operator new(__SIZE_TYPE__, void* p) { return p; }   // placement new, without <new>

namespace bmw {
class IDispatcher;
class Bundle;
class Runnable;
enum RHMIInterfaceVersion { RHMI_INTERFACE_VERSION_1 = 1 };

template <typename T> class BasicString {
public:
    BasicString(const T* s);                       // _ZN3bmw11BasicStringIcEC1EPKc
    BasicString(const BasicString& other);
    ~BasicString();
    const T* raw() const { return m_data; }
private:
    T* m_data;
};

class BufferStream {
public:
    ~BufferStream();                               // _ZN3bmw12BufferStreamD1Ev
private:
    unsigned char m_storage[0x18];
};

class Image {
public:
    Image(const unsigned char* data, u32 size);    // _ZN3bmw5ImageC1EPKhj (copies the bytes)
private:
    unsigned char m_storage[0x20];
};

// Parcel: value of a property (setProperty) or the arguments of an action. Its real size is not known: it is
// always built in a buffer far larger than needed and destroyed with the exported base destructor (D2).
class Parcel {
public:
    Parcel(bool value);                            // _ZN3bmw6ParcelC1Eb
    Parcel(int value);                             // _ZN3bmw6ParcelC1Ei
private:
    unsigned char m_storage[128];
};

// ImageID: a picture of the plugin's own <Name>_ALL_Images.zip (<id>.png), drawn by the HMI itself
class ImageID {
public:
    ImageID(u32 id);                               // _ZN3bmw7ImageIDC1Ej
private:
    unsigned char m_storage[64];
};

// Table for the raListModel of a home tile (pad). ABI as in Plus Tile (idrive-plus-tile), which runs in the car:
//   Variant = a pointer to a holder with vtable { ~D1, ~D0, type(), clone() }; ~Map deletes what is left in it;
//   text = type 0x22 with a BasicString<char> at +4; picture of the package = type 0x2b with { id, 0x2b } at +4;
//   DataTableBase(maps, columns): ONE Map<unsigned, Variant> PER COLUMN (array), key = row.
class Variant {
public:
    class Contenitore {
    public:
        // new/delete of the class itself (not global: no symbols exported towards the HMI)
        static void* operator new(__SIZE_TYPE__ n) { return malloc((u32)n); }
        static void operator delete(void* p) { if (p) free(p); }
        virtual ~Contenitore() {}
        virtual int type() const { return 0; }
        virtual Contenitore* clone() const { return 0; }
    };
    Contenitore* m_obj;
};
class TestoVariant : public Variant::Contenitore {
public:
    explicit TestoVariant(const char* s) : m_valore(s) {}
    TestoVariant(const BasicString<char>& s) : m_valore(s) {}      // _ZN3bmw11BasicStringIcEC1ERKS1_
    virtual ~TestoVariant() {}
    virtual int type() const { return 0x22; }
    virtual Variant::Contenitore* clone() const { return new TestoVariant(m_valore); }
private:
    BasicString<char> m_valore;
};
class ImmagineVariant : public Variant::Contenitore {
public:
    explicit ImmagineVariant(unsigned id) : m_id(id), m_tipo(0x2b) {}
    virtual ~ImmagineVariant() {}
    virtual int type() const { return 0x2b; }
    virtual Variant::Contenitore* clone() const { return new ImmagineVariant(m_id); }
private:
    unsigned m_id;
    unsigned m_tipo;
};
template <typename K, typename V> class Map {
public:
    Map() : m_table(0), m_hashSize(17), m_count(0), m_free(0), m_blocks(0), m_blockSize(10) {}
    ~Map();                                        // _ZN3bmw3MapIjNS_7VariantEED1Ev
    V& operator[](const K& key);                   // _ZN3bmw3MapIjNS_7VariantEEixERKj
private:
    void* m_table;
    unsigned m_hashSize, m_count;
    void* m_free;
    void* m_blocks;
    unsigned m_blockSize;
};
class DataTableBase {
public:
    DataTableBase(Map<unsigned, Variant>* colonne, unsigned quante); // _ZN3bmw13DataTableBaseC1EPNS_3MapIjNS_7VariantEEEj
private:
    unsigned char m_storage[16];
};

// Delegate<bool, const Parcel&>: object + function (as NBT-AAD for the raAction)
struct DelegatoAzione { void* oggetto; bool (*funzione)(void* oggetto, const Parcel& argomenti); };
// Delegate<bool, const BasicString<unsigned short>&>: a CDS value as UTF-16 JSON text
struct DelegatoCds { void* oggetto; bool (*funzione)(void* oggetto, const BasicString<u16>& valore); };

const u32 kPluginAppStorage = 0x200;               // as NBT-AAD

class PluginApp {
public:
    PluginApp(IDispatcher& dispatcher, BasicString<char> name, u32 major, u32 minor,
              RHMIInterfaceVersion rhmi, const Bundle& params, const Bundle& config);
    void post(Runnable* runnable, u32 delayMs);                  // run() on the plugin thread after delayMs
    void updateModel(u32 modelId, const char* text);             // _ZN3bmw9PluginApp11updateModelEjPKc
    void updateModel(u32 modelId, bool value);                   // _ZN3bmw9PluginApp11updateModelEjb (raBoolModel: a checkbox)
    void updateModel(u32 modelId, const Image& image);           // _ZN3bmw9PluginApp11updateModelEjRKNS_5ImageE
    void updateModel(u32 modelId, const ImageID& image);         // _ZN3bmw9PluginApp11updateModelEjRKNS_7ImageIDE
    void updateModel(u32 modelId, const DataTableBase& table);   // _ZN3bmw9PluginApp11updateModelEjRKNS_13DataTableBaseE
    void setProperty(u32 componentId, u32 propertyId, const Parcel& value);   // _ZN3bmw9PluginApp11setPropertyEjjRKNS_6ParcelE
    // fires an <events> entry of the plugin XML (a popupEvent opens its popupHmiState); with Parcel(false) a popupEvent
    // closes it (nbt-evo-toolkit: HmiMain3D CPopupEvent::perform reads the key-0 bool)
    void triggerEvent(u32 eventId);                                // _ZN3bmw9PluginApp12triggerEventEj
    void triggerEvent(u32 eventId, const Parcel& value);           // _ZN3bmw9PluginApp12triggerEventEjRKNS_6ParcelE
    void addHandler(u32 actionId, const DelegatoAzione& handler) __asm__("_ZN3bmw9PluginApp10addHandlerEjRKNS_8DelegateIbRKNS_6ParcelEvvvEE");
    void cdsAddPropertyChangedEventHandler(BasicString<char>& property, u32 id, const DelegatoCds& handler)
        __asm__("_ZN3bmw9PluginApp33cdsAddPropertyChangedEventHandlerERNS_11BasicStringIcEEjRKNS_8DelegateIbRKNS1_ItEEvvvEE");
    bool onInit();
    void onFinalize();
private:
    unsigned char m_storage[kPluginAppStorage];
};
} // namespace bmw

extern "C" void parcelDistruggi(void* parcel) __asm__("_ZN3bmw6ParcelD2Ev");   // exported (weak) base destructor

// RHMI component properties (the same ids as the plugin XML and IDriveConnectKit RHMIProperty)
enum { kPropVisibile = 3, kPropLarghezza = 9, kPropAltezza = 10, kPropX = 20, kPropY = 21 };

#endif
