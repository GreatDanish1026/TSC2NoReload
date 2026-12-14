// TSC2 No Reload: firing never lowers the loaded ammo count in The Sinking City 2.
//
// Loaded as version.dll from the game's Win64 folder (the game imports version.dll, and it is
// not a KnownDLL). All version.dll exports are forwarded to the system copy.
//
// How it works: the game has one function that subtracts from the loaded count,
//   ConsumeAmmo(this, amount): this->Loaded = clamp(this->Loaded - amount, 0, this->ClipMax)
// and exactly one place calls it: the fire path. That single call is pointed at a small detour
// that passes amount 0 (cost-free shot) and then runs the game's own function, so UI updates and
// everything else after the subtraction still happen. Nothing is assumed by address: the function
// is found by its code bytes and the call by its target, and if either is missing or ambiguous
// the mod logs why and changes nothing.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "version.h"

// ---------------------------------------------------------------------------------------------
// version.dll forwarding
// ---------------------------------------------------------------------------------------------
static HMODULE g_real;
static INIT_ONCE g_realOnce = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK LoadReal(PINIT_ONCE, PVOID, PVOID*)
{
    wchar_t path[MAX_PATH];
    UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (n == 0 || n > MAX_PATH - 16) return TRUE;
    wcscat_s(path, L"\\version.dll");
    g_real = LoadLibraryW(path);
    return TRUE;
}

static FARPROC Real(const char* name)
{
    InitOnceExecuteOnce(&g_realOnce, LoadReal, nullptr, nullptr);
    return g_real ? GetProcAddress(g_real, name) : nullptr;
}

#define FWD(ret, fail, name, params, args)                                         \
    extern "C" ret WINAPI Proxy_##name params                                       \
    {                                                                               \
        using Fn = ret(WINAPI*) params;                                             \
        static Fn fn = (Fn)Real(#name);                                             \
        if (!fn) { SetLastError(ERROR_PROC_NOT_FOUND); return fail; }               \
        return fn args;                                                             \
    }

FWD(BOOL, FALSE, GetFileVersionInfoA, (LPCSTR f, DWORD h, DWORD l, LPVOID d), (f, h, l, d))
FWD(BOOL, FALSE, GetFileVersionInfoW, (LPCWSTR f, DWORD h, DWORD l, LPVOID d), (f, h, l, d))
FWD(BOOL, FALSE, GetFileVersionInfoExA, (DWORD fl, LPCSTR f, DWORD h, DWORD l, LPVOID d), (fl, f, h, l, d))
FWD(BOOL, FALSE, GetFileVersionInfoExW, (DWORD fl, LPCWSTR f, DWORD h, DWORD l, LPVOID d), (fl, f, h, l, d))
FWD(DWORD, 0, GetFileVersionInfoSizeA, (LPCSTR f, LPDWORD h), (f, h))
FWD(DWORD, 0, GetFileVersionInfoSizeW, (LPCWSTR f, LPDWORD h), (f, h))
FWD(DWORD, 0, GetFileVersionInfoSizeExA, (DWORD fl, LPCSTR f, LPDWORD h), (fl, f, h))
FWD(DWORD, 0, GetFileVersionInfoSizeExW, (DWORD fl, LPCWSTR f, LPDWORD h), (fl, f, h))
FWD(BOOL, FALSE, GetFileVersionInfoByHandle, (DWORD fl, HANDLE h, LPVOID* d, LPDWORD l), (fl, h, d, l))
FWD(DWORD, 0, VerFindFileA, (DWORD f, LPCSTR a, LPCSTR b, LPCSTR c, LPSTR d, PUINT e, LPSTR g, PUINT h), (f, a, b, c, d, e, g, h))
FWD(DWORD, 0, VerFindFileW, (DWORD f, LPCWSTR a, LPCWSTR b, LPCWSTR c, LPWSTR d, PUINT e, LPWSTR g, PUINT h), (f, a, b, c, d, e, g, h))
FWD(DWORD, 0, VerInstallFileA, (DWORD f, LPCSTR a, LPCSTR b, LPCSTR c, LPCSTR d, LPCSTR e, LPSTR g, PUINT h), (f, a, b, c, d, e, g, h))
FWD(DWORD, 0, VerInstallFileW, (DWORD f, LPCWSTR a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPCWSTR e, LPWSTR g, PUINT h), (f, a, b, c, d, e, g, h))
FWD(DWORD, 0, VerLanguageNameA, (DWORD w, LPSTR s, DWORD n), (w, s, n))
FWD(DWORD, 0, VerLanguageNameW, (DWORD w, LPWSTR s, DWORD n), (w, s, n))
FWD(BOOL, FALSE, VerQueryValueA, (LPCVOID b, LPCSTR s, LPVOID* p, PUINT l), (b, s, p, l))
FWD(BOOL, FALSE, VerQueryValueW, (LPCVOID b, LPCWSTR s, LPVOID* p, PUINT l), (b, s, p, l))

// ---------------------------------------------------------------------------------------------
// Log + config (both next to this DLL)
// ---------------------------------------------------------------------------------------------
static HMODULE g_self;
static wchar_t g_dir[MAX_PATH];
static CRITICAL_SECTION g_logLock;

static void Log(const char* fmt, ...)
{
    char line[512];
    SYSTEMTIME t;
    GetLocalTime(&t);
    int n = _snprintf_s(line, sizeof(line), _TRUNCATE, "[%02u:%02u:%02u] ", t.wHour, t.wMinute, t.wSecond);
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(line + n, sizeof(line) - n, _TRUNCATE, fmt, ap);
    va_end(ap);
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%s\\TSC2NoReload.log", g_dir);
    EnterCriticalSection(&g_logLock);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"a") == 0 && f) {
        fprintf(f, "%s\n", line);
        fclose(f);
    }
    LeaveCriticalSection(&g_logLock);
}

static bool Enabled()
{
    wchar_t ini[MAX_PATH];
    swprintf_s(ini, L"%s\\TSC2NoReload.ini", g_dir);
    return GetPrivateProfileIntW(L"Mod", L"Enabled", 1, ini) != 0;
}

// ---------------------------------------------------------------------------------------------
// Pattern scan
// ---------------------------------------------------------------------------------------------
// ConsumeAmmo prologue (game build of 2026-12): push rsi; sub rsp,40h; mov eax,[rcx+LOADED];
// mov rsi,rcx; mov r8d,[rcx+CLIPMAX]; sub eax,edx; cmp eax,r8d; mov [rsp+50h],rbx;
// cmovl r8d,eax; xor eax,eax; test r8d,r8d; cmovg eax,r8d; mov [rcx+LOADED],eax
// -1 = wildcard. The two field offsets are wildcards and read back from the match.
static const int kConsume[] = {
    0x40, 0x56, 0x48, 0x83, 0xEC, 0x40,
    0x8B, 0x81, -1, -1, -1, -1,             // mov eax,[rcx+LOADED]
    0x48, 0x8B, 0xF1,
    0x44, 0x8B, 0x81, -1, -1, -1, -1,       // mov r8d,[rcx+CLIPMAX]
    0x2B, 0xC2, 0x41, 0x3B, 0xC0,
    0x48, 0x89, 0x5C, 0x24, 0x50,
    0x44, 0x0F, 0x4C, 0xC0,
    0x33, 0xC0, 0x45, 0x85, 0xC0,
    0x41, 0x0F, 0x4F, 0xC0,
    0x89, 0x81, -1, -1, -1, -1,             // mov [rcx+LOADED],eax
};
static const size_t kConsumeLen = sizeof(kConsume) / sizeof(kConsume[0]);

static bool MatchAt(const uint8_t* p, const int* pat, size_t len)
{
    for (size_t i = 0; i < len; ++i)
        if (pat[i] >= 0 && p[i] != (uint8_t)pat[i]) return false;
    return true;
}

static int32_t I32(const uint8_t* p) { int32_t v; memcpy(&v, p, 4); return v; }

// ---------------------------------------------------------------------------------------------
// Detour
// ---------------------------------------------------------------------------------------------
using ConsumeFn = uint64_t(__fastcall*)(void* self, int32_t amount);
static ConsumeFn g_consume;
static uint32_t g_loadedOffset;
static volatile LONG g_firstShotLogged;

static uint64_t __fastcall ConsumeDetour(void* self, int32_t amount)
{
    // Only the fire path reaches here (the call site is the one redirected). Positive cost
    // becomes 0; anything else goes through unchanged.
    int32_t cost = amount > 0 ? 0 : amount;
    if (!InterlockedExchange(&g_firstShotLogged, 1)) {
        int32_t before = *(int32_t*)((uint8_t*)self + g_loadedOffset);
        uint64_t r = g_consume(self, cost);
        int32_t after = *(int32_t*)((uint8_t*)self + g_loadedOffset);
        Log("First shot intercepted: cost %d -> %d; loaded ammo %d -> %d.", amount, cost, before, after);
        return r;
    }
    return g_consume(self, cost);
}

// Executable memory within +-2 GB of `near` for the 12-byte jump stub (the call uses rel32).
static uint8_t* AllocNear(uintptr_t nearAddr)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity;
    const uintptr_t span = 0x7FF00000;
    uintptr_t lo = nearAddr > span ? nearAddr - span : gran;
    uintptr_t hi = nearAddr + span;
    for (int dir = 0; dir < 2; ++dir) {
        uintptr_t a = (nearAddr / gran) * gran;
        while (dir == 0 ? a < hi : a > lo) {
            a = dir == 0 ? a + gran : a - gran;
            MEMORY_BASIC_INFORMATION mbi;
            if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) continue;
            if (mbi.State != MEM_FREE) continue;
            void* p = VirtualAlloc((void*)a, gran, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) return (uint8_t*)p;
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------------------------
// Install
// ---------------------------------------------------------------------------------------------
enum class Result { Ok, Retry, Fail };

static Result Install()
{
    uint8_t* base = (uint8_t*)GetModuleHandleW(nullptr);
    auto dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) { Log("Invalid executable header; nothing changed."); return Result::Fail; }
    auto nt = (IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) {
        Log("Invalid executable header; nothing changed.");
        return Result::Fail;
    }
    IMAGE_SECTION_HEADER* text = nullptr;
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (memcmp(sec[i].Name, ".text", 6) == 0) text = &sec[i];
    if (!text) { Log("No .text section; nothing changed."); return Result::Fail; }
    uint8_t* t = base + text->VirtualAddress;
    size_t tlen = text->Misc.VirtualSize;
    Log("Game image: timestamp %08X, size %08X, .text %zu MB.", nt->FileHeader.TimeDateStamp,
        nt->OptionalHeader.SizeOfImage, tlen >> 20);

    // 1. ConsumeAmmo by code bytes: exactly one match, and its load and store use the same field.
    uint8_t* fn = nullptr;
    int fnCount = 0;
    for (size_t i = 0; i + kConsumeLen <= tlen; ++i) {
        if (t[i] != 0x40 || t[i + 1] != 0x56) continue;
        if (!MatchAt(t + i, kConsume, kConsumeLen)) continue;
        if (I32(t + i + 8) != I32(t + i + kConsumeLen - 4)) continue;
        fn = t + i;
        ++fnCount;
    }
    if (fnCount == 0) {
        Log("Ammo function not found (game update or another mod changed it).");
        return Result::Retry;
    }
    if (fnCount > 1) { Log("Ammo function pattern matched %d places; nothing changed.", fnCount); return Result::Fail; }
    g_loadedOffset = (uint32_t)I32(fn + 8);
    uint32_t clipOffset = (uint32_t)I32(fn + 18);
    Log("Ammo function at +%08X (loaded +%X, clip max +%X).", (unsigned)(fn - base), g_loadedOffset, clipOffset);

    // 2. Its callers: exactly one direct call (the fire path).
    uint8_t* call = nullptr;
    int callCount = 0;
    for (size_t i = 0; i + 5 <= tlen; ++i) {
        if (t[i] != 0xE8) continue;
        if (t + i + 5 + I32(t + i + 1) == fn) { call = t + i; ++callCount; }
    }
    if (callCount != 1) {
        Log("Expected 1 call to the ammo function, found %d (another mod may already redirect it); nothing changed.", callCount);
        return Result::Fail;
    }
    Log("Fire call at +%08X.", (unsigned)(call - base));

    // 3. Stub near the image: mov rax, ConsumeDetour; jmp rax
    uint8_t* stub = AllocNear((uintptr_t)call);
    if (!stub) { Log("Cannot allocate a jump stub near the game code; nothing changed."); return Result::Fail; }
    intptr_t rel = (intptr_t)stub - (intptr_t)(call + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) { Log("Jump stub out of range; nothing changed."); return Result::Fail; }
    uint64_t target = (uint64_t)&ConsumeDetour;
    stub[0] = 0x48; stub[1] = 0xB8; memcpy(stub + 2, &target, 8);
    stub[10] = 0xFF; stub[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), stub, 12);
    g_consume = (ConsumeFn)fn;

    // 4. Point the call at the stub (only its 4-byte displacement changes).
    DWORD old;
    if (!VirtualProtect(call + 1, 4, PAGE_EXECUTE_READWRITE, &old)) {
        Log("Cannot unprotect the fire call; nothing changed.");
        return Result::Fail;
    }
    int32_t rel32 = (int32_t)rel;
    memcpy(call + 1, &rel32, 4);
    VirtualProtect(call + 1, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
    Log("Hook active. Firing costs no loaded ammo; reloading and pickups are unchanged.");
    return Result::Ok;
}

static DWORD WINAPI Worker(LPVOID)
{
    wchar_t logPath[MAX_PATH];
    swprintf_s(logPath, L"%s\\TSC2NoReload.log", g_dir);
    DeleteFileW(logPath);  // one log per launch
    Log("TSC2 No Reload %s: starting.", TNR_VERSION);
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* name = wcsrchr(exe, L'\\');
    name = name ? name + 1 : exe;
    if (_wcsicmp(name, L"TheSinkingCity2.exe") != 0) {
        Log("Not The Sinking City 2 (%ls); acting as plain version.dll.", name);
        return 0;
    }
    if (!Enabled()) { Log("Disabled in TSC2NoReload.ini; nothing changed."); return 0; }
    // Give the Steam wrapper time to finish starting the game, then look. The code is plain on
    // disk, so one try normally succeeds; the retries only cover a slow start.
    Sleep(3000);
    for (int attempt = 0; attempt < 10; ++attempt) {
        Result r = Install();
        if (r != Result::Retry) return 0;
        Sleep(3000);
    }
    Log("Gave up: unsupported game build; nothing changed.");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        InitializeCriticalSection(&g_logLock);
        GetModuleFileNameW(inst, g_dir, MAX_PATH);
        if (wchar_t* s = wcsrchr(g_dir, L'\\')) *s = 0;
        if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    }
    return TRUE;
}
