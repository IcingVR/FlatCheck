#pragma once

// FlatCheck - reads AutoEq / Equalizer APO text.

#include "EqMath.h"
#include <juce_core/juce_core.h>

namespace flat
{
struct ImportResult
{
    std::vector<Band> bands;
    juce::String error;                 // plain words, empty when it worked
    int switchedOff = 0;                // filters that say OFF, left out
    bool hasPreamp = false;             // the file's own preamp, which FlatCheck replaces
    double preamp = 0;
    static constexpr int mostFilters = 500;
    bool ok() const                     { return error.isEmpty(); }
};

ImportResult parseEqText (const juce::String& text);
}