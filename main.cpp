// AsapTruk - plugin AML asap knalpot, GTA SA Android 2.10 arm64
#include <mod/amlmod.h>
#include <stdint.h>
#include <time.h>
#include <stdio.h>

// Log ke AsapTruk.log (folder data game dan folder Download)
static void Log(const char* pesan, long nilai = 0)
{
    char pkg[128] = {0};
    if (FILE* c = fopen("/proc/self/cmdline", "r")) { fread(pkg, 1, sizeof(pkg) - 1, c); fclose(c); }
    char p[256];
    snprintf(p, sizeof(p), "/storage/emulated/0/Android/data/%s/AsapTruk.log", pkg);
    const char* daftar[] = { p, "/storage/emulated/0/Download/AsapTruk.log" };
    for (const char* f : daftar)
        if (FILE* out = fopen(f, "a")) { fprintf(out, "%s %ld\n", pesan, nilai); fclose(out); }
}
#define SEKALI(msg, val) do { static bool sudah = false; if (!sudah) { sudah = true; Log(msg, val); } } while (0)

MYMOD(net.user.asaptruk, AsapTruk, 1.0, User)

// GANTI dengan nama effect di effects.fxp kamu
#define NAMA_FX "prt_smokeII_3_expand"
#define JEDA_MS 45      // makin besar = makin ringan, asap makin jarang

struct Vec { float x, y, z; };
struct PrtMult { float r, g, b, a, size, rot, life; };

// Posisi lokal knalpot: x = kanan, y = depan, z = atas. ganda = kiri + kanan
struct Knalpot { int model; float x, y, z; bool ganda; };
static const Knalpot DAFTAR[] = {
    { 403, 1.20f,  0.20f, 1.90f, true  }, // Linerunner
    { 514, 1.20f,  0.20f, 1.90f, true  }, // Tanker
    { 515, 1.30f,  0.30f, 2.20f, true  }, // Roadtrain
    { 499, 0.80f, -3.00f,-0.50f, false }, // Benson
    { 578, 1.10f,  1.00f, 1.60f, false }, // DFT-30
    { 579, 0.60f, -2.50f,-0.45f, false }, // Huntley
    { 489, 0.60f, -2.50f,-0.45f, false }, // Rancher
    { 505, 0.60f, -2.50f,-0.45f, false }, // Rancher (Lure)
};

struct Slot { void* veh; const Knalpot* k; uint32_t last; };
static Slot slots[64];

static void*  fxSystem = nullptr;
static void*  g_fxMan  = nullptr;
static void* (*CreateFxSystem)(void*, const char*, Vec*, void*, uint8_t);
static void  (*PlayFx)(void*);
static void  (*AddParticle)(void*, Vec*, Vec*, float, PrtMult*, float, float, float, uint8_t);
static void  (*orig_SetModelIndex)(void*, unsigned int);
static void  (*orig_AddExhaust)(void*);
static void  (*orig_DestroyAll)(void*);

static uint32_t Ms()
{
    timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

// Catat hanya kendaraan target (tanpa baca offset model)
static void my_SetModelIndex(void* veh, unsigned int model)
{
    orig_SetModelIndex(veh, model);

    const Knalpot* k = nullptr;
    for (const Knalpot& d : DAFTAR) if (d.model == (int)model) { k = &d; break; }

    if (k) Log("kendaraan target dibuat, model", model);

    Slot* kosong = nullptr;
    for (Slot& s : slots)
    {
        if (s.veh == veh) { s.k = k; if (!k) s.veh = nullptr; return; }
        if (!s.veh && !kosong) kosong = &s;
    }
    if (k)
    {
        if (!kosong) kosong = &slots[((uintptr_t)veh >> 4) % 64];
        *kosong = { veh, k, 0 };
    }
}

static void my_AddExhaust(void* veh)
{
    orig_AddExhaust(veh);
    SEKALI("fungsi knalpot game terpanggil", 1);

    Slot* s = nullptr;
    for (Slot& i : slots) if (i.veh == veh) { s = &i; break; }
    if (!s) return;

    SEKALI("kendaraan target lewat knalpot", s->k->model);

    uint32_t now = Ms();
    if (now - s->last < JEDA_MS) return;
    s->last = now;

    // CPlaceable::m_matrix ada di 0x18 (64-bit)
    float* m = *(float**)((uintptr_t)veh + 0x18);
    if (!m) { SEKALI("matrix kosong", 0); return; }
    const Vec kanan = { m[0], m[1], m[2] };
    const Vec depan = { m[4], m[5], m[6] };
    const Vec atas  = { m[8], m[9], m[10] };
    const Vec pos   = { m[12], m[13], m[14] };

    if (!fxSystem)
    {
        Vec nol = { 0, 0, 0 };
        fxSystem = CreateFxSystem(g_fxMan, NAMA_FX, &nol, nullptr, 1);
        SEKALI("buat effect, 1=berhasil", fxSystem ? 1 : 0);
        if (!fxSystem) return; // nama effect tidak ada: tidak FC
        PlayFx(fxSystem);
    }

    const Knalpot& k = *s->k;
    for (int i = 0; i < (k.ganda ? 2 : 1); ++i)
    {
        float x = i ? -k.x : k.x;
        Vec p = { pos.x + kanan.x * x + depan.x * k.y + atas.x * k.z,
                  pos.y + kanan.y * x + depan.y * k.y + atas.y * k.z,
                  pos.z + kanan.z * x + depan.z * k.y + atas.z * k.z };
        Vec v = { -depan.x * 0.6f, -depan.y * 0.6f, 1.2f };
        PrtMult mult = { 1, 1, 1, 1, 1, 0, 1 };
        AddParticle(fxSystem, &p, &v, 0.0f, &mult, -1.0f, 1.2f, 0.6f, 0);
    }
}

// Saat game reset, pointer effect lama dibuang agar tidak FC
static void my_DestroyAll(void* self)
{
    fxSystem = nullptr;
    orig_DestroyAll(self);
}

extern "C" void OnModLoad()
{
    Log("=== plugin dimuat ===");
    void* h = aml->GetLibHandle("libGTASA.so");
    if (!h) { Log("libGTASA tidak ketemu"); return; }
    #define SYM(n) aml->GetSym(h, n)

    g_fxMan = (void*)SYM("g_fxMan");
    *(uintptr_t*)&CreateFxSystem = SYM("_ZN11FxManager_c14CreateFxSystemEPcP5RwV3dP11RwMatrixTagh");
    *(uintptr_t*)&PlayFx         = SYM("_ZN10FxSystem_c4PlayEv");
    *(uintptr_t*)&AddParticle    = SYM("_ZN10FxSystem_c11AddParticleEP5RwV3dS1_fP11FxPrtMult_cfffh");
    uintptr_t setModel = SYM("_ZN8CVehicle13SetModelIndexEj");
    uintptr_t exhaust  = SYM("_ZN8CVehicle19AddExhaustParticlesEv");
    uintptr_t destroy  = SYM("_ZN11FxManager_c19DestroyAllFxSystemsEv");

    Log("g_fxMan", g_fxMan ? 1 : 0);
    Log("CreateFxSystem", CreateFxSystem ? 1 : 0);
    Log("Play", PlayFx ? 1 : 0);
    Log("AddParticle", AddParticle ? 1 : 0);
    Log("SetModelIndex", setModel ? 1 : 0);
    Log("AddExhaust", exhaust ? 1 : 0);

    // Kalau ada simbol yang tidak ketemu, plugin diam saja (tidak FC)
    if (!g_fxMan || !CreateFxSystem || !PlayFx || !AddParticle || !setModel || !exhaust) return;

    aml->Hook((void*)setModel, (void*)my_SetModelIndex, (void**)&orig_SetModelIndex);
    aml->Hook((void*)exhaust,  (void*)my_AddExhaust,    (void**)&orig_AddExhaust);
    if (destroy) aml->Hook((void*)destroy, (void*)my_DestroyAll, (void**)&orig_DestroyAll);
}
