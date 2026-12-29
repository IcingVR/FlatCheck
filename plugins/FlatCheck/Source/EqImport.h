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
    bool ok() const                     { return error.isEmpty(); }
};

ImportResult parseEqText (const juce::String& text);
}