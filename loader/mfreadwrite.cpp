// Stands in for Windows' MFReadWrite.dll beside larecomp.exe: passes its seven functions on to the real one (System32)
// and loads RenewedEngine.asi. The game's own use of it (custom music) works as before.
#include <windows.h>

#include <string>

namespace {

HMODULE g_self;

FARPROC Real(const char* name) {
  static const HMODULE dll = [] {
    wchar_t dir[MAX_PATH];
    const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    return n && n < MAX_PATH ? LoadLibraryW((std::wstring(dir) + L"\\MFReadWrite.dll").c_str()) : nullptr;
  }();
  return dll ? GetProcAddress(dll, name) : nullptr;
}

DWORD WINAPI LoadMod(LPVOID) {
  std::wstring path(32768, L'\0');
  path.resize(GetModuleFileNameW(g_self, path.data(), DWORD(path.size())));
  path.resize(path.find_last_of(L'\\') + 1);
  LoadLibraryW((path + L"RenewedEngine.asi").c_str());
  return 0;
}

}  // namespace

// every argument is a pointer or a 32-bit value, five at most: passed on as they came
#define PASS_ON(name)                                                                        \
  extern "C" HRESULT WINAPI name(void* a, void* b, void* c, void* d, void* e) {              \
    using Fn = HRESULT(WINAPI*)(void*, void*, void*, void*, void*);                          \
    static const Fn fn = reinterpret_cast<Fn>(Real(#name));                                  \
    return fn ? fn(a, b, c, d, e) : E_NOTIMPL;                                               \
  }
PASS_ON(MFCreateSinkWriterFromMediaSink)
PASS_ON(MFCreateSinkWriterFromURL)
PASS_ON(MFCreateSourceReaderFromByteStream)
PASS_ON(MFCreateSourceReaderFromMediaSource)
PASS_ON(MFCreateSourceReaderFromURL)

STDAPI DllGetClassObject(REFCLSID clsid, REFIID iid, LPVOID* out) {
  const auto fn = reinterpret_cast<HRESULT(WINAPI*)(REFCLSID, REFIID, LPVOID*)>(Real("DllGetClassObject"));
  return fn ? fn(clsid, iid, out) : CLASS_E_CLASSNOTAVAILABLE;
}
STDAPI DllCanUnloadNow() { return S_FALSE; }

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    g_self = self;
    DisableThreadLibraryCalls(self);
    // (not from here: a DLL must not load another one while Windows is loading it)
    if (HANDLE t = CreateThread(nullptr, 0, &LoadMod, nullptr, 0, nullptr)) CloseHandle(t);
  }
  return TRUE;
}
