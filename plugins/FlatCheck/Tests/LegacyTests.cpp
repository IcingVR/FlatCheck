// What 0.1.1 did, recorded from 0.1.1 itself, so old projects can be held to it.
//
// Tests/v011.xml was written by running this group with FLATCHECK_CAPTURE set to a
// file name, on the 0.1.1 sound code (commit 2140320, before any 0.2.0
// change). Don't capture them again with newer code: that would make the test agree
// with itself.

#include "PluginProcessor.h"

namespace
{
using Rec = std::array<std::vector<float>, 2>;

struct Case
{
    const char* name;
    std::function<void (FlatCheckProcessor&)> set;
    double rate = 48000;
    bool automateBypass = false;
};

const juce::File fixture() { return juce::File (FLATCHECK_FIXTURES).getChildFile ("v011.xml"); }

Rec noise()
{
    juce::Random r (42);
    Rec in { std::vector<float> (48000), std::vector<float> (48000) };
    for (size_t i = 0; i < in[0].size(); ++i)
        for (auto& c : in) c[i] = 0.4f * (r.nextFloat() - 0.5f) + 0.2f * (float) std::sin ((double) i * 0.031);
    return in;
}

Rec render (FlatCheckProcessor& p, double rate, bool automateBypass)
{
    p.prepareToPlay (rate, 512);
    const auto in = noise();
    Rec out = in;
    juce::MidiBuffer midi;
    for (int at = 0, n = 0; at < 48000; at += 512, ++n)
    {
        const int num = std::min (512, 48000 - at);
        // The way a DAW plays back an old automation lane for Bypass.
        if (automateBypass && n % 20 == 10) { p.setParam ("bypass", (float) ((n / 20 + 1) % 2)); p.buildNow(); }
        juce::AudioBuffer<float> b (2, num);
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in[(size_t) c].data() + at, num);
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) std::copy_n (b.getReadPointer (c), num, out[(size_t) c].begin() + at);
    }
    return out;
}

std::vector<Case> cases()
{
    const auto gate = [] (FlatCheckProcessor& p) { p.chooseHeadphone (p.data->find ("Truthear Gate")); };
    const auto unknown = [] (FlatCheckProcessor& p) { p.importEq ("Filter 1: ON LSC Fc 105 Hz Gain 5 dB Q 0.7\nFilter 2: ON PK Fc 3000 Hz Gain -4 dB Q 1", "My import"); };
    return {
        { "normal",             [=] (auto& p) { gate (p); p.setParam ("amount", 80); p.setParam ("bass", 1.5f); p.setParam ("treble", -1); } },
        { "bypassed",           [=] (auto& p) { gate (p); p.setParam ("bass", 4); p.setParam ("bypass", 1); } },
        { "bypass-automation",  [=] (auto& p) { gate (p); p.setParam ("bass", 4); }, 48000, true },
        { "mix",                [=] (auto& p) { gate (p); p.setMix (true); } },
        { "mix-low-amount",     [=] (auto& p) { p.chooseHeadphone (p.data->find ("AKG K371")); p.setParam ("amount", 35); p.setParam ("aim", 3); p.setMix (true); } },
        { "mix-bypass-automation", [=] (auto& p) { p.chooseHeadphone (p.data->find ("AKG K371")); p.setParam ("amount", 35); p.setMix (true); }, 44100, true },
        { "mix-unknown",        [=] (auto& p) { unknown (p); p.setMix (true); } },
        { "mix-unknown-no-estimate", [=] (auto& p) { unknown (p); p.setMix (true); p.setEstimateBass (false); } },
        { "linear-headroom",    [=] (auto& p) { gate (p); p.setParam ("phase", 1); p.setParam ("headroom", 2); } },
        { "linear-bypassed",    [=] (auto& p) { gate (p); p.setParam ("phase", 1); p.setParam ("bypass", 1); }, 96000 },
        { "phone",              [=] (auto& p) { gate (p); p.setParam ("preview", 1); } },
        { "laptop-wide",        [=] (auto& p) { gate (p); p.setParam ("preview", 3); p.setParam ("narrow", 0); } },
        { "narrow-peak",        [=] (auto& p) { p.importEq ("Filter 1: ON PK Fc 18000 Hz Gain 12 dB Q 50", "narrow"); p.setParam ("phase", 1); } },
    };
}
}

struct LegacyTests : juce::UnitTest
{
    LegacyTests() : juce::UnitTest ("Legacy", "legacy") {}

    void runTest() override
    {
        const auto capture = juce::SystemStats::getEnvironmentVariable ("FLATCHECK_CAPTURE", {});
        if (capture.isNotEmpty())
        {
            beginTest ("Capturing");
            juce::XmlElement all ("RECORDED");
            for (auto& c : cases())
            {
                FlatCheckProcessor p;
                p.resetEverything();
                c.set (p);
                juce::MemoryBlock state;
                p.getStateInformation (state);
                const auto out = render (p, c.rate, c.automateBypass);
                juce::String text;
                for (int i = 7; i < 48000; i += 97)
                    text << i << " " << juce::String (out[0][(size_t) i], 9) << " " << juce::String (out[1][(size_t) i], 9) << "\n";
                auto* e = all.createNewChildElement ("CASE");
                e->setAttribute ("name", c.name);
                e->setAttribute ("latency", p.getLatencySamples());
                e->createNewChildElement ("STATE")->addTextElement (state.toBase64Encoding());
                e->createNewChildElement ("AUDIO")->addTextElement (text);
            }
            expect (all.writeTo (juce::File (capture)));
            return;
        }
        beginTest ("Old projects sound the way they did in 0.1.1");
        const auto all = juce::parseXML (fixture());
        expect (all != nullptr);
        if (all == nullptr) return;
        for (auto& c : cases())
        {
            const auto* e = all->getChildByAttribute ("name", c.name);
            expect (e != nullptr, c.name);
            if (e == nullptr) continue;
            juce::MemoryBlock state;
            expect (state.fromBase64Encoding (e->getChildByName ("STATE")->getAllSubText()), c.name);
            const auto lines = juce::StringArray::fromLines (e->getChildByName ("AUDIO")->getAllSubText());
            FlatCheckProcessor p;
            p.setStateInformation (state.getData(), (int) state.getSize());
            const auto out = render (p, c.rate, c.automateBypass);
            expectEquals (p.getLatencySamples(), e->getIntAttribute ("latency"), c.name);
            double worst = 0;
            int compared = 0;
            for (int i = 0; i < lines.size(); ++i)
            {
                const auto w = juce::StringArray::fromTokens (lines[i], false);
                if (w.size() != 3) continue;
                const auto at = (size_t) w[0].getIntValue();
                for (size_t ch = 0; ch < 2; ++ch) worst = std::max (worst, std::abs (out[ch][at] - w[(int) ch + 1].getDoubleValue()));
                ++compared;
            }
            logMessage ("  " + juce::String (c.name) + ": off by at most " + juce::String (worst, 8));
            expect (compared > 490 && worst < 2e-6, c.name);
        }
    }
};
static LegacyTests legacyTests;
