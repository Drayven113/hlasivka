#include "CableSetup.h"
#include "I18n.h"

namespace
{
// Newest pack first, the previous one as a fallback (the file name changes with every VB-Audio release).
const char* kCableZips[] = { "https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack46.zip",
                             "https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack45.zip" };

juce::File workDir() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("HlasivkaCable"); }

// Downloads and extracts a zip into dir. Returns "" or an error.
juce::String fetchZip (const juce::String& url, const juce::File& dir)
{
    juce::MemoryBlock data;
    auto in = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                     .withConnectionTimeoutMs (15000));
    if (in == nullptr || in->readIntoMemoryBlock (data) < 1000)
        return T ("Stažení se nepovedlo, zkontroluj internet.", "Download failed, check your internet connection.");
    juce::MemoryInputStream mis (data, false);
    juce::ZipFile zip (mis);
    if (zip.getNumEntries() == 0 || zip.uncompressTo (dir, true).failed())
        return T ("Stažený balíček je poškozený.", "The downloaded package is damaged.");
    // Some packs nest older zips; unpack those too so the setup exe is found wherever it sits.
    for (auto& z : dir.findChildFiles (juce::File::findFiles, true, "*.zip"))
        juce::ZipFile (z).uncompressTo (z.getParentDirectory().getChildFile (z.getFileNameWithoutExtension()), true);
    return {};
}

juce::File findExe (const juce::File& dir, const juce::String& pattern)
{
    auto f = dir.findChildFiles (juce::File::findFiles, true, pattern);
    return f.isEmpty() ? juce::File() : f.getFirst();
}
} // namespace

#if JUCE_WINDOWS
 #include <windows.h>
 #include <shellapi.h>
 #include <mmdeviceapi.h>
 #include <functiondiscoverykeys_devpkey.h>

bool CableSetup::supported() { return true; }

int CableSetup::renameEndpoints()
{
    struct Map { const wchar_t* from; EDataFlow flow; const wchar_t* to; };
    // DeviceDesc is the editable first half of "Name (VB-Audio ...)" shown in Windows Sound settings.
    const Map maps[] = {
        { L"CABLE Output", eCapture, L"Hlasivka Mic" },   { L"CABLE Input", eRender, L"Hlasivka Mic Feed - do not use" },
        { L"Hlasivka Mic Feed", eRender, L"Hlasivka Mic Feed - do not use" },  // 0.3.x name
        { L"CABLE-A Input", eRender, L"Hlasivka Media" }, { L"CABLE-A Output", eCapture, L"Hlasivka Media Return" },
        { L"CABLE-B Input", eRender, L"Hlasivka Chat" },  { L"CABLE-B Output", eCapture, L"Hlasivka Chat Return" },
    };
    const bool comInit = SUCCEEDED (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED));
    int renamed = 0;
    IMMDeviceEnumerator* en = nullptr;
    if (SUCCEEDED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), (void**) &en)))
    {
        IMMDeviceCollection* col = nullptr;
        if (SUCCEEDED (en->EnumAudioEndpoints (eAll, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED, &col)))
        {
            UINT n = 0;
            col->GetCount (&n);
            for (UINT i = 0; i < n; ++i)
            {
                IMMDevice* d = nullptr;
                if (FAILED (col->Item (i, &d))) continue;
                IMMEndpoint* ep = nullptr;
                EDataFlow flow = eAll;
                if (SUCCEEDED (d->QueryInterface (__uuidof (IMMEndpoint), (void**) &ep))) { ep->GetDataFlow (&flow); ep->Release(); }
                IPropertyStore* ps = nullptr;
                if (SUCCEEDED (d->OpenPropertyStore (STGM_READWRITE, &ps)))
                {
                    PROPVARIANT v; PropVariantInit (&v);
                    if (SUCCEEDED (ps->GetValue (PKEY_Device_DeviceDesc, &v)) && v.vt == VT_LPWSTR)
                        for (auto& m : maps)
                            if (m.flow == flow && _wcsicmp (v.pwszVal, m.from) == 0)
                            {
                                const size_t bytes = (wcslen (m.to) + 1) * sizeof (wchar_t);
                                PROPVARIANT nv; PropVariantInit (&nv);
                                nv.vt = VT_LPWSTR;
                                nv.pwszVal = (LPWSTR) CoTaskMemAlloc (bytes);
                                if (nv.pwszVal != nullptr)
                                {
                                    memcpy (nv.pwszVal, m.to, bytes);
                                    if (SUCCEEDED (ps->SetValue (PKEY_Device_DeviceDesc, nv)) && SUCCEEDED (ps->Commit())) ++renamed;
                                }
                                PropVariantClear (&nv);
                            }
                    PropVariantClear (&v);
                    ps->Release();
                }
                d->Release();
            }
            col->Release();
        }
        en->Release();
    }
    if (comInit) CoUninitialize();
    return renamed;
}

int CableSetup::runElevatedHelper (const juce::StringArray& setupExes)
{
    for (auto& exe : setupExes)
    {
        juce::ChildProcess p;
        // -i -h = install, hidden. Windows still shows its own "install this device software?" prompt.
        if (! p.start (juce::StringArray { exe, "-i", "-h" })) return 2;
        p.waitForProcessToFinish (5 * 60 * 1000);
    }
    // The new endpoints take a moment to register.
    for (int i = 0; i < 40; ++i)
    {
        if (renameEndpoints() > 0) return 0;
        juce::Thread::sleep (500);
    }
    return 3;
}

juce::String CableSetup::installBlocking (bool withAB, std::function<void (const juce::String&)> progress, bool* abMissing)
{
    if (abMissing != nullptr) *abMissing = false;
    auto dir = workDir();
    dir.deleteRecursively();
    dir.createDirectory();
    progress (T ("Stahuju VB-CABLE z vb-audio.com…", "Downloading VB-CABLE from vb-audio.com…"));
    juce::String dlErr;
    for (auto* url : kCableZips)
        if ((dlErr = fetchZip (url, dir.getChildFile ("cable"))).isEmpty()) break;
    if (dlErr.isNotEmpty()) return dlErr;
    juce::StringArray exes;
    const auto main = findExe (dir.getChildFile ("cable"), "VBCABLE_Setup_x64.exe");
    if (! main.existsAsFile()) return T ("V balíčku chybí instalátor.", "The package has no installer.");
    exes.add (main.getFullPathName());
    if (withAB)
    {
        progress (T ("Hledám stažený balíček CABLE A+B…", "Looking for a downloaded CABLE A+B package…"));
        // The shop's zip holds the pack installer and the older per-cable zips; the per-cable setups accept -i -h (silent).
        const juce::File folders[] = { juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"),
                                       juce::File::getSpecialLocation (juce::File::userDesktopDirectory) };
        juce::StringArray abExes;
        for (auto& where : folders)
        {
            if (! abExes.isEmpty()) break;
            auto zips = where.findChildFiles (juce::File::findFiles, false, "VBCABLE_A_B_Driver_Pack*.zip");
            zips.addArray (where.findChildFiles (juce::File::findFiles, false, "VBCable_AB_PackSetup*.zip"));  // current shop name
            for (auto& z : zips)
            {
                const auto out = dir.getChildFile ("ab");
                juce::ZipFile (z).uncompressTo (out, true);
                for (auto& n : out.findChildFiles (juce::File::findFiles, true, "*.zip"))
                    juce::ZipFile (n).uncompressTo (n.getParentDirectory().getChildFile (n.getFileNameWithoutExtension()), true);
                const auto a = findExe (out, "VBCABLE_A_Setup_x64.exe"), b = findExe (out, "VBCABLE_B_Setup_x64.exe");
                if (a.existsAsFile() && b.existsAsFile()) { abExes.add (a.getFullPathName()); abExes.add (b.getFullPathName()); }
                else if (auto pk = findExe (out, "VBCable_AB_PackSetup*.exe"); pk.existsAsFile()) abExes.add (pk.getFullPathName());
                if (! abExes.isEmpty()) break;
            }
            if (abExes.isEmpty())  // an already unpacked installer
                if (auto pk = where.findChildFiles (juce::File::findFiles, false, "VBCable_AB_PackSetup*.exe"); ! pk.isEmpty()) abExes.add (pk.getFirst().getFullPathName());
        }
        if (! abExes.isEmpty()) exes.addArray (abExes);
        else if (abMissing != nullptr) *abMissing = true;
    }

    progress (T ("Instaluju… potvrď prosím okna Windows.", "Installing… please confirm the Windows prompts."));
    juce::String params = "--cable-setup";
    for (auto& e : exes) params << " \"" << e << "\"";
    const auto self = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    SHELLEXECUTEINFOW sei {};
    sei.cbSize = sizeof (sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = self.toWideCharPointer();
    sei.lpParameters = params.toWideCharPointer();
    sei.nShow = SW_HIDE;
    if (! ShellExecuteExW (&sei) || sei.hProcess == nullptr)
        return T ("Instalace byla zrušena (je potřeba povolit oprávnění správce).", "Install cancelled (administrator permission is needed).");
    WaitForSingleObject (sei.hProcess, 10 * 60 * 1000);
    DWORD code = 1;
    GetExitCodeProcess (sei.hProcess, &code);
    CloseHandle (sei.hProcess);
    dir.deleteRecursively();
    if (code == 3) return T ("VB-CABLE je nainstalovaný, ale zařízení se zatím neobjevilo. Restartuj počítač.",
                             "VB-CABLE is installed but the device hasn't appeared yet. Restart your PC.");
    if (code != 0) return T ("Instalace VB-CABLE selhala.", "VB-CABLE install failed.");
    return {};
}

#else

bool CableSetup::supported() { return false; }
int CableSetup::renameEndpoints() { return 0; }
int CableSetup::runElevatedHelper (const juce::StringArray&) { return 1; }
juce::String CableSetup::installBlocking (bool, std::function<void (const juce::String&)>, bool*)
{
    juce::ignoreUnused (kCableZips, &fetchZip, &findExe, &workDir);
    return T ("Automatická instalace je jen ve Windows.", "Automatic install is Windows-only.");
}

#endif
