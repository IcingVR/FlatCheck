#include "HeadphoneData.h"
#include <set>

using namespace flat;

struct DataTests : juce::UnitTest
{
    DataTests() : juce::UnitTest ("Headphone data", "data") {}

    juce::String top (const HeadphoneData& d, const char* q)
    {
        const auto r = d.search (q);
        return r.empty() ? juce::String ("(nothing)") : d.models[(size_t) r[0]].name;
    }

    void runTest() override
    {
        const auto start = juce::Time::getMillisecondCounterHiRes();
        const HeadphoneData d;
        logMessage ("  unpacked in " + juce::String (juce::Time::getMillisecondCounterHiRes() - start, 1) + " ms");

        beginTest ("Everything from AutoEq is there and sane");
        size_t profiles = 0;
        bool shapesOk = true, valuesOk = true, unique = true, targetsOk = true, harmanOk = true;
        std::set<juce::String> names;
        for (auto& m : d.models)
        {
            unique = names.insert (m.name).second && unique;
            expect (! m.profiles.empty() && m.key.isNotEmpty(), m.name);
            for (auto& p : m.profiles)
            {
                ++profiles;
                int low = 0, high = 0, peak = 0;
                for (auto& b : p.bands)
                {
                    (b.type == BandType::lowShelf ? low : b.type == BandType::highShelf ? high : peak)++;
                    valuesOk = valuesOk && b.freq >= 20 && b.freq <= 20000 && b.q > 0.1 && b.q <= 6.01 && std::abs (b.gain) <= 30;
                    if (b.type == BandType::lowShelf)  valuesOk = valuesOk && b.freq == 105;
                    if (b.type == BandType::highShelf) valuesOk = valuesOk && b.freq == 10000;
                }
                shapesOk = shapesOk && low == 1 && high == 1 && peak == 8;
                targetsOk = targetsOk && p.target < (int) d.targets.size() && p.source < (int) d.sources.size();
                if (p.harmanPair != 0)
                    harmanOk = harmanOk && d.sources[(size_t) p.source].form == Form::inEar
                                        && d.targets[(size_t) p.target].name == d.curves[(size_t) p.harmanPair - 1].name;
            }
        }
        expectEquals ((int) profiles, 8850);
        expect (d.models.size() >= 6033);
        expect (unique, "duplicate names");
        expect (shapesOk, "every profile has a low shelf, a high shelf and 8 peaks");
        expect (valuesOk, "values in range");
        expect (targetsOk);
        expect (harmanOk, "Harman IEM 2019 only on in-ears with the matching AutoEq target");

        beginTest ("A known profile matches its text file");
        {
            const int i = d.find ("Moondrop Aria (2021)");
            expect (i >= 0);
            const auto& p = d.models[(size_t) i].profiles[0];
            const auto& s = d.sources[(size_t) p.source];
            logMessage ("  recommended: " + s.name + " " + s.rig + " " + formName (s.form));
            for (auto& q : d.models[(size_t) i].profiles)
                if (d.sources[(size_t) q.source].name == "crinacle" && d.sources[(size_t) q.source].rig == "711")
                {
                    const Band shelf { BandType::lowShelf, 105, 0.7, 0.7 }, high { BandType::highShelf, 10000, -4.9, 0.7 },
                               one { BandType::peak, 6263, 1.7, 5.84 };
                    for (auto& want : { shelf, high, one })
                        expect (std::find (q.bands.begin(), q.bands.end(), want) != q.bands.end());
                }
        }

        beginTest ("Bass boosts follow each file, not the headphone type");
        {
            std::set<double> earbudBoosts;
            int unknown = 0;
            for (auto& m : d.models)
                for (auto& p : m.profiles)
                {
                    const auto& t = d.targets[(size_t) p.target];
                    if (! t.isKnown()) { ++unknown; continue; }
                    if (d.sources[(size_t) p.source].form == Form::earbud) earbudBoosts.insert (t.totalBoost());
                }
            expect (earbudBoosts.count (0.0) == 1 && earbudBoosts.count (8.0) == 1 && earbudBoosts.count (6.0) == 1);
            logMessage ("  profiles with an unknown target: " + juce::String (unknown));
        }

        beginTest ("Search ignores spaces and dashes, closest first");
        expectEquals (top (d, "hd560s"),        juce::String ("Sennheiser HD 560S"));
        expectEquals (top (d, "HD-560 S"),      juce::String ("Sennheiser HD 560S"));
        expectEquals (top (d, "sennheiserhd600"), juce::String ("Sennheiser HD 600"));
        expectEquals (top (d, "hd 600"),        juce::String ("Sennheiser HD 600"));
        expectEquals (top (d, "truthear gate"), juce::String ("Truthear Gate"));
        expectEquals (top (d, "k-371"),         juce::String ("AKG K371"));
        expectEquals (top (d, "ecoute th1"),    d.models[(size_t) d.search ("TH1 ecoute")[0]].name);
        expect (d.search ("zzzz not a headphone").empty());
        expectEquals ((int) d.search ("  - ").size(), (int) d.models.size());
        {
            const auto t = juce::Time::getMillisecondCounterHiRes();
            for (auto* q : { "s", "se", "senn", "sennheiser hd", "a 1" }) d.search (q);
            logMessage ("  average search: " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t) / 5, 2) + " ms");
        }

        beginTest ("A damaged file is refused, not crashed on");
        {
            juce::MemoryOutputStream bad;
            { juce::GZIPCompressorOutputStream z (bad, 6, juce::GZIPCompressorOutputStream::windowBitsGZIP); z << "nope"; }
            const HeadphoneData broken (bad.getData(), bad.getDataSize());
            expect (broken.models.empty());
        }
    }
};
static DataTests dataTests;