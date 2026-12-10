// Per-application audio capture (Windows 10 2004+/11): WASAPI "process loopback" gives the audio of one app (and its
// child processes) without any virtual cable. Used by the mixer's Media / Chat channels through SecondaryInput when the
// device name is "app:<exe>". Off Windows everything is an inert stub.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace procloop
{
struct App { std::string exe; unsigned long pid = 0; bool active = false; };  // exe is UTF-8, e.g. "Spotify.exe"

std::vector<App> listApps();                      // apps that own an audio session on any active output device
unsigned long rootPid (const std::string& exe);   // top-level process of that exe (so child processes are included), 0 = not running
bool setMuted (const std::string& exe, bool mute);  // mutes the app's own output (its sessions); true if a session was found

class Capture
{
public:
    Capture();
    ~Capture();
    // Starts the capture thread and waits until the stream is initialised. English error text, empty = ok.
    std::string init (unsigned long pid, int wantedRate);
    int sampleRate() const;
    // Starts delivering stereo float frames (called on the capture thread).
    void run (std::function<void (const float* l, const float* r, int frames)> sink);
    void stop();
    bool failed() const;  // stream error or the target process has ended

private:
    struct Impl;
    std::unique_ptr<Impl> p;
};
}
