#pragma once

#include <juce_core/juce_core.h>

// One-click VB-CABLE setup (Windows): download the official driver pack from vb-audio.com, extract it, run its setup
// silently in ONE elevated helper (our own exe with --cable-setup, so a single UAC prompt), then rename the endpoints to
// "Hlasivka Mic" / "Hlasivka Media" / "Hlasivka Chat". Windows still asks once to trust the driver; that prompt cannot be
// skipped for a kernel driver.
namespace CableSetup
{
// Blocking; call from a background thread. withAB also fetches the CABLE A+B pack (donationware, used by the mixer).
// Returns "" on success or an error text in the UI language.
juce::String installBlocking (bool withAB, std::function<void (const juce::String& stage)> progress);

// Entry point of the elevated helper: args after --cable-setup are setup exe paths. Returns the process exit code.
int runElevatedHelper (const juce::StringArray& setupExes);

// Renames VB-CABLE endpoints to Hlasivka names (needs admin). Returns how many were renamed.
int renameEndpoints();

bool supported();
}
