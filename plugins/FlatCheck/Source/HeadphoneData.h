#pragma once

// FlatCheck - the built-in headphone list, unpacked once and shared by every
// copy of the plugin. The file is made by tools/pack_headphones.py from AutoEq.

#include "EqMath.h"
#include <juce_core/juce_core.h>

namespace flat
{
enum class Form : uint8_t { inEar = 0, overEar = 1, earbud = 2 };
juce::String formName (Form);

/** The sound a profile was aimed at: a base curve plus 105 Hz bass shelves. */
struct Target
{
    juce::String name;              // empty = unknown
    std::vector<double> bassBoosts; // dB of each shelf, empty = no bass boost

    bool isKnown() const            { return name.isNotEmpty(); }
    double totalBoost() const       { double t = 0; for (auto b : bassBoosts) t += b; return t; }
};

/** A measured target curve, read by interpolating between its points. */
struct Curve
{
    juce::String name;
    std::vector<float> logFreq, value;
    double db (double freq) const;
};

struct Source
{
    juce::String name, rig;
    Form form;
    juce::String fullName() const   { return rig.isEmpty() ? name : name + ", " + rig; }
};

struct Profile
{
    int source = 0, target = 0, harmanPair = 0;     // harmanPair 0 = Harman IEM 2019 not offered
    std::vector<Band> bands;
};

struct Model
{
    juce::String name;
    std::vector<Profile> profiles;                  // the first one is AutoEq's recommendation
    juce::String key;                               // name without spaces, dashes or accents
    std::vector<int> wordStarts;                    // where each word begins inside key
};

class HeadphoneData
{
public:
    HeadphoneData();                                // reads the copy inside the plugin
    HeadphoneData (const void* data, size_t size);

    std::vector<Source> sources;
    std::vector<Target> targets;
    std::vector<Curve> curves;
    std::vector<Model> models;

    int numHarmanPairs() const      { return (int) curves.size() / 2; }
    /** Harman IEM 2019 minus AutoEq's in-ear curve on the same rig, bass boosts not included. */
    double harmanDifference (int pair, double freq) const;

    int find (const juce::String& exactName) const; // -1 if it isn't there

    /** Matching models, closest first. An empty query returns everything in order. */
    std::vector<int> search (const juce::String& query) const;

    static juce::String makeKey (const juce::String&, std::vector<int>* wordStarts = nullptr);

private:
    void load (const void*, size_t);
};
}