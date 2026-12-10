#include "ProcessLoopback.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <tlhelp32.h>
#include <atomic>
#include <algorithm>
#include <cwctype>
#include <future>
#include <set>
#include <thread>
#if __has_include(<audioclientactivationparams.h>)
#include <audioclientactivationparams.h>
#else
// Same layout as the Windows SDK header (10.0.19041+), for toolchains that lack it.
typedef enum { PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE = 0, PROCESS_LOOPBACK_MODE_EXCLUDE_TARGET_PROCESS_TREE = 1 } PROCESS_LOOPBACK_MODE;
typedef struct { DWORD TargetProcessId; PROCESS_LOOPBACK_MODE ProcessLoopbackMode; } AUDIOCLIENT_PROCESS_LOOPBACK_PARAMS;
typedef enum { AUDIOCLIENT_ACTIVATION_TYPE_DEFAULT = 0, AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK = 1 } AUDIOCLIENT_ACTIVATION_TYPE;
typedef struct { AUDIOCLIENT_ACTIVATION_TYPE ActivationType; union { AUDIOCLIENT_PROCESS_LOOPBACK_PARAMS ProcessLoopbackParams; }; } AUDIOCLIENT_ACTIVATION_PARAMS;
#define VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK L"VAD\\Process_Loopback"
#endif
#ifdef _MSC_VER
#pragma comment(lib, "mmdevapi.lib")
#pragma comment(lib, "ole32.lib")
#endif

namespace procloop
{
namespace
{
std::string toUtf8 (const std::wstring& w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte (CP_UTF8, 0, w.data(), (int) w.size(), nullptr, 0, nullptr, nullptr);
    std::string s ((size_t) n, '\0');
    WideCharToMultiByte (CP_UTF8, 0, w.data(), (int) w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring toWide (const std::string& s)
{
    if (s.empty()) return {};
    const int n = MultiByteToWideChar (CP_UTF8, 0, s.data(), (int) s.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, s.data(), (int) s.size(), w.data(), n);
    return w;
}
std::wstring lower (std::wstring w) { for (auto& c : w) c = (wchar_t) towlower (c); return w; }

struct ComScope
{
    bool owned;
    ComScope() : owned (SUCCEEDED (CoInitializeEx (nullptr, COINIT_MULTITHREADED))) {}  // RPC_E_CHANGED_MODE: COM already usable
    ~ComScope() { if (owned) CoUninitialize(); }
};
template <class T> void release (T*& p) { if (p != nullptr) { p->Release(); p = nullptr; } }

std::wstring exeOf (DWORD pid)
{
    std::wstring out;
    if (HANDLE h = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid))
    {
        wchar_t buf[MAX_PATH * 2];
        DWORD n = (DWORD) std::size (buf);
        if (QueryFullProcessImageNameW (h, 0, buf, &n))
        {
            std::wstring full (buf, n);
            const auto slash = full.find_last_of (L"\\/");
            out = slash == std::wstring::npos ? full : full.substr (slash + 1);
        }
        CloseHandle (h);
    }
    return out;
}

// Calls fn(pid, control2, state) for every audio session on every active output device.
template <class Fn> void forEachSession (Fn fn)
{
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), (void**) &en))) return;
    IMMDeviceCollection* devs = nullptr;
    if (SUCCEEDED (en->EnumAudioEndpoints (eRender, DEVICE_STATE_ACTIVE, &devs)))
    {
        UINT nd = 0;
        devs->GetCount (&nd);
        for (UINT d = 0; d < nd; ++d)
        {
            IMMDevice* dev = nullptr;
            if (FAILED (devs->Item (d, &dev))) continue;
            IAudioSessionManager2* mgr = nullptr;
            if (SUCCEEDED (dev->Activate (__uuidof (IAudioSessionManager2), CLSCTX_ALL, nullptr, (void**) &mgr)))
            {
                IAudioSessionEnumerator* se = nullptr;
                if (SUCCEEDED (mgr->GetSessionEnumerator (&se)))
                {
                    int ns = 0;
                    se->GetCount (&ns);
                    for (int i = 0; i < ns; ++i)
                    {
                        IAudioSessionControl* c = nullptr;
                        if (FAILED (se->GetSession (i, &c))) continue;
                        IAudioSessionControl2* c2 = nullptr;
                        if (SUCCEEDED (c->QueryInterface (__uuidof (IAudioSessionControl2), (void**) &c2)))
                        {
                            DWORD pid = 0;
                            AudioSessionState st = AudioSessionStateInactive;
                            c2->GetProcessId (&pid);
                            c2->GetState (&st);
                            if (pid != 0 && c2->IsSystemSoundsSession() != S_OK && pid != GetCurrentProcessId()) fn (pid, c2, st);
                            c2->Release();
                        }
                        c->Release();
                    }
                    se->Release();
                }
                mgr->Release();
            }
            dev->Release();
        }
        devs->Release();
    }
    en->Release();
}

class Handler : public IActivateAudioInterfaceCompletionHandler, public IAgileObject
{
public:
    explicit Handler (HANDLE e) : ev (e) {}
    STDMETHODIMP QueryInterface (REFIID riid, void** ppv) override
    {
        if (riid == __uuidof (IUnknown) || riid == __uuidof (IActivateAudioInterfaceCompletionHandler)) *ppv = static_cast<IActivateAudioInterfaceCompletionHandler*> (this);
        else if (riid == __uuidof (IAgileObject)) *ppv = static_cast<IAgileObject*> (this);
        else { *ppv = nullptr; return E_NOINTERFACE; }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_ (ULONG) AddRef() override { return (ULONG) InterlockedIncrement (&refs); }
    STDMETHODIMP_ (ULONG) Release() override { const ULONG r = (ULONG) InterlockedDecrement (&refs); if (r == 0) delete this; return r; }
    STDMETHODIMP ActivateCompleted (IActivateAudioInterfaceAsyncOperation*) override { SetEvent (ev); return S_OK; }
private:
    LONG refs = 1;
    HANDLE ev;
};

// Activates a process-loopback IAudioClient for `pid` (and its children). Returns S_OK or an HRESULT.
HRESULT activate (DWORD pid, IAudioClient** out)
{
    AUDIOCLIENT_ACTIVATION_PARAMS ap {};
    ap.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    ap.ProcessLoopbackParams.TargetProcessId = pid;
    ap.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
    PROPVARIANT pv {};
    pv.vt = VT_BLOB;
    pv.blob.cbSize = sizeof (ap);
    pv.blob.pBlobData = (BYTE*) &ap;
    HANDLE ev = CreateEventW (nullptr, TRUE, FALSE, nullptr);
    auto* h = new Handler (ev);
    IActivateAudioInterfaceAsyncOperation* op = nullptr;
    HRESULT hr = ActivateAudioInterfaceAsync (VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof (IAudioClient), &pv, h, &op);
    if (SUCCEEDED (hr))
    {
        if (WaitForSingleObject (ev, 5000) != WAIT_OBJECT_0) hr = HRESULT_FROM_WIN32 (ERROR_TIMEOUT);
        else
        {
            HRESULT act = E_FAIL;
            IUnknown* u = nullptr;
            hr = op->GetActivateResult (&act, &u);
            if (SUCCEEDED (hr)) hr = act;
            if (SUCCEEDED (hr) && u != nullptr) { hr = u->QueryInterface (__uuidof (IAudioClient), (void**) out); u->Release(); }
        }
        op->Release();
    }
    h->Release();
    CloseHandle (ev);
    return hr;
}
}  // namespace

std::vector<App> listApps()
{
    ComScope com;
    std::vector<App> res;
    forEachSession ([&] (DWORD pid, IAudioSessionControl2*, AudioSessionState st)
    {
        const auto exe = exeOf (pid);
        if (exe.empty()) return;
        const auto key = toUtf8 (exe);
        auto it = std::find_if (res.begin(), res.end(), [&] (const App& a) { return _stricmp (a.exe.c_str(), key.c_str()) == 0; });
        if (it == res.end()) res.push_back ({ key, pid, st == AudioSessionStateActive });
        else it->active = it->active || st == AudioSessionStateActive;
    });
    for (auto& a : res) if (const auto r = rootPid (a.exe)) a.pid = r;
    std::sort (res.begin(), res.end(), [] (const App& a, const App& b) { return a.active != b.active ? a.active : _stricmp (a.exe.c_str(), b.exe.c_str()) < 0; });
    return res;
}

unsigned long rootPid (const std::string& exe)
{
    const auto want = lower (toWide (exe));
    HANDLE snap = CreateToolhelp32Snapshot (TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    std::vector<std::pair<DWORD, DWORD>> match;  // pid, parent
    PROCESSENTRY32W e {};
    e.dwSize = sizeof (e);
    for (BOOL ok = Process32FirstW (snap, &e); ok; ok = Process32NextW (snap, &e))
        if (lower (e.szExeFile) == want) match.push_back ({ e.th32ProcessID, e.th32ParentProcessID });
    CloseHandle (snap);
    std::set<DWORD> pids;
    for (auto& m : match) pids.insert (m.first);
    DWORD best = 0;
    for (auto& m : match)
        if (pids.count (m.second) == 0 && (best == 0 || m.first < best)) best = m.first;  // a process whose parent is not the same exe
    return best != 0 ? best : (match.empty() ? 0 : match.front().first);
}

bool setMuted (const std::string& exe, bool mute)
{
    ComScope com;
    const auto want = lower (toWide (exe));
    bool found = false;
    forEachSession ([&] (DWORD pid, IAudioSessionControl2* c2, AudioSessionState)
    {
        if (lower (exeOf (pid)) != want) return;
        ISimpleAudioVolume* v = nullptr;
        if (SUCCEEDED (c2->QueryInterface (__uuidof (ISimpleAudioVolume), (void**) &v)))
        {
            if (SUCCEEDED (v->SetMute (mute ? TRUE : FALSE, nullptr))) found = true;
            v->Release();
        }
    });
    return found;
}

struct Capture::Impl
{
    std::thread th;
    std::atomic<bool> stopFlag { false }, go { false }, bad { false };
    int rate = 48000;
    DWORD pid = 0;
    std::function<void (const float*, const float*, int)> sink;
    std::promise<std::string> ready;

    void thread (int wantedRate)
    {
        ComScope com;
        IAudioClient* ac = nullptr;
        IAudioCaptureClient* cap = nullptr;
        HANDLE ev = CreateEventW (nullptr, FALSE, FALSE, nullptr);
        bool isFloat = true;
        std::string err = "could not start application capture (needs Windows 10 2004 or newer)";

        struct Try { bool flt; int hz; DWORD extra; };
        const Try tries[] = { { true, wantedRate, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY },
                              { false, 44100, 0 } };  // the format Microsoft's own sample uses
        for (const auto& t : tries)
        {
            release (ac);
            HRESULT hr = activate (pid, &ac);
            if (FAILED (hr)) { err = "activation failed (0x" + std::to_string ((unsigned) hr) + ")"; continue; }
            WAVEFORMATEX f {};
            f.wFormatTag = t.flt ? WAVE_FORMAT_IEEE_FLOAT : WAVE_FORMAT_PCM;
            f.nChannels = 2;
            f.nSamplesPerSec = (DWORD) t.hz;
            f.wBitsPerSample = t.flt ? 32 : 16;
            f.nBlockAlign = (WORD) (f.nChannels * f.wBitsPerSample / 8);
            f.nAvgBytesPerSec = f.nSamplesPerSec * f.nBlockAlign;
            hr = ac->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_NOPERSIST | t.extra, 2000000, 0, &f, nullptr);
            if (FAILED (hr)) { err = "stream initialisation failed (0x" + std::to_string ((unsigned) hr) + ")"; continue; }
            if (FAILED (ac->SetEventHandle (ev)) || FAILED (ac->GetService (__uuidof (IAudioCaptureClient), (void**) &cap))) { err = "capture service unavailable"; release (cap); continue; }
            rate = t.hz; isFloat = t.flt; err.clear();
            break;
        }
        if (! err.empty() || FAILED (ac->Start()))
        {
            if (err.empty()) err = "could not start the stream";
            ready.set_value (err);
            release (cap); release (ac); CloseHandle (ev);
            return;
        }
        ready.set_value ({});

        std::vector<float> l, r;
        DWORD lastAlive = GetTickCount();
        while (! stopFlag.load())
        {
            const DWORD w = WaitForSingleObject (ev, 100);
            if (GetTickCount() - lastAlive > 500)
            {
                lastAlive = GetTickCount();
                if (HANDLE h = OpenProcess (SYNCHRONIZE, FALSE, pid)) { if (WaitForSingleObject (h, 0) == WAIT_OBJECT_0) bad = true; CloseHandle (h); }
                else bad = true;  // the target process is gone
            }
            if (w != WAIT_OBJECT_0 || ! go.load()) { if (w == WAIT_OBJECT_0 && ! go.load()) { UINT32 np = 0; while (SUCCEEDED (cap->GetNextPacketSize (&np)) && np > 0) { BYTE* d; UINT32 fr; DWORD fl; if (FAILED (cap->GetBuffer (&d, &fr, &fl, nullptr, nullptr))) break; cap->ReleaseBuffer (fr); } } continue; }
            UINT32 np = 0;
            while (SUCCEEDED (cap->GetNextPacketSize (&np)) && np > 0)
            {
                BYTE* d = nullptr;
                UINT32 fr = 0;
                DWORD fl = 0;
                if (FAILED (cap->GetBuffer (&d, &fr, &fl, nullptr, nullptr))) { bad = true; break; }
                l.resize (fr); r.resize (fr);
                if ((fl & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || d == nullptr) { std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); }
                else if (isFloat) { const float* s = (const float*) d; for (UINT32 i = 0; i < fr; ++i) { l[i] = s[2 * i]; r[i] = s[2 * i + 1]; } }
                else { const short* s = (const short*) d; for (UINT32 i = 0; i < fr; ++i) { l[i] = s[2 * i] / 32768.0f; r[i] = s[2 * i + 1] / 32768.0f; } }
                if (sink && fr > 0) sink (l.data(), r.data(), (int) fr);
                cap->ReleaseBuffer (fr);
            }
        }
        ac->Stop();
        release (cap); release (ac); CloseHandle (ev);
    }
};

Capture::Capture() : p (new Impl) {}
Capture::~Capture() { stop(); }

std::string Capture::init (unsigned long pid, int wantedRate)
{
    stop();
    p->stopFlag = false; p->go = false; p->bad = false; p->pid = (DWORD) pid; p->ready = {};
    auto fut = p->ready.get_future();
    p->th = std::thread ([this, wantedRate] { p->thread (wantedRate); });
    if (fut.wait_for (std::chrono::seconds (12)) != std::future_status::ready) { stop(); return "application capture timed out"; }
    auto err = fut.get();
    if (! err.empty()) stop();
    return err;
}
int Capture::sampleRate() const { return p->rate; }
void Capture::run (std::function<void (const float*, const float*, int)> sink) { p->sink = std::move (sink); p->go = true; }
void Capture::stop()
{
    p->stopFlag = true;
    if (p->th.joinable()) p->th.join();
    p->go = false;
}
bool Capture::failed() const { return p->bad.load(); }
}  // namespace procloop

#else  // ---- not Windows: inert stubs
namespace procloop
{
std::vector<App> listApps() { return {}; }
unsigned long rootPid (const std::string&) { return 0; }
bool setMuted (const std::string&, bool) { return false; }
struct Capture::Impl {};
Capture::Capture() : p (new Impl) {}
Capture::~Capture() = default;
std::string Capture::init (unsigned long, int) { return "application capture needs Windows"; }
int Capture::sampleRate() const { return 48000; }
void Capture::run (std::function<void (const float*, const float*, int)>) {}
void Capture::stop() {}
bool Capture::failed() const { return true; }
}
#endif
