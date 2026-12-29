#include "EqImport.h"
#include "HeadphoneData.h"

using namespace flat;

struct ParserTests : juce::UnitTest
{
    ParserTests() : juce::UnitTest ("EQ import", "parser") {}

    void bad (const juce::String& text, const juce::String& mustSay)
    {
        const auto r = parseEqText (text);
        expect (! r.ok() && r.bands.empty() && r.error.containsIgnoreCase (mustSay), "for \"" + text + "\" got: " + r.error);
    }

    void runTest() override
    {
        beginTest ("AutoEq file");
        {
            const auto r = parseEqText ("Preamp: -4.9 dB\r\nFilter 1: ON LSC Fc 105 Hz Gain 0.1 dB Q 0.70\r\n"
                                        "Filter 2: ON PK Fc 9538 Hz Gain -4.7 dB Q 0.99\nFilter 3: OFF PK Fc 100 Hz Gain 3 dB Q 1\nFilter 4: ON HSC Fc 10000 Hz Gain 2 dB Q 0.7");
            expect (r.ok(), r.error);
            expectEquals ((int) r.bands.size(), 3);
            expect (r.bands[0] == Band { BandType::lowShelf, 105, 0.1, 0.7 });
            expect (r.bands[1] == Band { BandType::peak, 9538, -4.7, 0.99 });
            expect (r.bands[2] == Band { BandType::highShelf, 10000, 2, 0.7 });
        }

        beginTest ("Other ways of writing it");
        {
            const auto one = [&] (const char* t) { const auto r = parseEqText (juce::String::fromUTF8 (t)); expect (r.ok(), r.error); return r.bands.empty() ? Band() : r.bands[0]; };
            expect (one ("filter: on pk fc 1000 hz gain 3 db q 1") == Band { BandType::peak, 1000, 3, 1 });
            expect (one ("Filter 1: ON PK Fc 1,250 Hz Gain -4,5 dB Q 1,41") == Band { BandType::peak, 1250, -4.5, 1.41 });
            expect (one ("\xef\xbb\xbf# note\nFilter 1: ON PEQ Fc 63.5Hz Gain \xe2\x88\x92" "2dB Q 2") == Band { BandType::peak, 63.5, -2, 2 });
            expect (one ("Room EQ V5.31\nDated: today\nEqualiser: Generic\nFilter 1: ON PK Fc 80 Hz Gain 1 dB Q 3\nFilter 2: ON None") == Band { BandType::peak, 80, 1, 3 });
            // Equalizer APO's shelf rules
            const auto lsc = one ("Filter: ON LSC Fc 100 Hz Gain 6 dB");
            const double A = std::pow (10.0, 6 / 40.0);
            expectWithinAbsoluteError (lsc.q, 1 / std::sqrt ((A + 1 / A) * (1 / 0.9 - 1) + 2), 1e-9);
            const auto ls = one ("Filter: ON LS 12 dB Fc 100 Hz Gain 6 dB");
            expectWithinAbsoluteError (ls.freq, 100 * std::pow (10.0, 6 / 80.0), 1e-6);
            expectWithinAbsoluteError (ls.q, std::sqrt (0.5), 1e-9);
            const auto hs = one ("Filter: ON HS 12 dB Fc 8000 Hz Gain -6 dB");
            expectWithinAbsoluteError (hs.freq, 8000 / std::pow (10.0, 6 / 80.0), 1e-6);
            expectWithinAbsoluteError (one ("Filter: ON LS Fc 100 Hz Gain 6 dB").freq, 100.0, 1e-9);
            expectWithinAbsoluteError (one ("Filter: ON PK Fc 1000 Hz Gain 6 dB BW Oct 1").q, 1.41, 0.02);
        }

        beginTest ("Any number of bands");
        {
            juce::String many;
            for (int i = 1; i <= 120; ++i) many << "Filter " << i << ": ON PK Fc " << 50 * i << " Hz Gain 1 dB Q 2\n";
            expectEquals ((int) parseEqText (many).bands.size(), 120);
        }

        beginTest ("Bad input says what's wrong");
        bad ("", "no EQ text");
        bad ("hello", "can't read");
        bad ("Filtr 1: ON PK Fc 100 Hz Gain 1 dB Q 1", "can't read");
        bad ("Preamp: -3 dB", "couldn't find any filters");
        bad ("Filter 1: OFF PK Fc 100 Hz Gain 1 dB Q 1", "switched off");
        bad ("Preamp: -3 dB\nFilter 1: ON PK Fc 100 Hz Gain 1 dB", "Line 2: the Q is missing");
        bad ("Filter 1: ON PK Gain 1 dB Q 1", "frequency (Fc) is missing");
        bad ("Filter 1: ON PK Fc 100 Hz Q 1", "gain is missing");
        bad ("Filter 1: ON PK Fc abc Hz Gain 1 dB Q 1", "isn't a number");
        bad ("Filter 1: ON PK Fc 1.2.3 Hz Gain 1 dB Q 1", "isn't a number");
        bad ("Filter 1: ON PK Fc 100 Hz Gain 99 dB Q 1", "between -40 and 40");
        bad ("Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 0", "Q has to be");
        bad ("Filter 1: ON PK Fc 90000 Hz Gain 1 dB Q 1", "between 5 and 22000");
        bad ("Filter 1: ON LP Fc 100 Hz", "aren't supported");
        bad ("Filter 1: PK Fc 100 Hz Gain 1 dB Q 1", "ON or OFF");
        bad ("Filter 1: ON", "type is missing");
        bad ("GraphicEQ: 20 1; 30 2", "isn't supported");
        bad ("Channel: L\nFilter 1: ON PK Fc 100 Hz Gain 1 dB Q 1", "Line 1");
    }
};
static ParserTests parserTests;