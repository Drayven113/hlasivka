// User-facing native text in the current UI language (see hlas/lang.h). Always UTF-8 -> juce::String.
#pragma once
#include <juce_core/juce_core.h>

#include "hlas/lang.h"

inline juce::String T (const char* cs, const char* en) { return juce::String::fromUTF8 (hlas::L (cs, en)); }
