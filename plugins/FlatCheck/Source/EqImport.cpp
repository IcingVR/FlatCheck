#include "EqImport.h"

namespace flat
{
namespace
{
/** Finds the number that follows a word, such as "Gain -4.7". Accepts "Fc105" and "Fc 105". */
bool numberAfter (const juce::StringArray& words, const juce::String& name, juce::String& out)
{
    for (int i = 0; i < words.size(); ++i)
    {
        if (words[i].equalsIgnoreCase (name))
        {
            out = words[i + 1];
            return true;
        }
        if (words[i].startsWithIgnoreCase (name) && words[i].substring (name.length()).containsAnyOf ("0123456789"))
        {
            out = words[i].substring (name.length());
            return true;
        }
    }
    return false;
}

bool toNumber (juce::String s, double& value, bool isFrequency = false)
{
    s = s.trim();
    for (auto* unit : { "hz", "db" })
        if (s.endsWithIgnoreCase (unit)) s = s.dropLastCharacters (2);

    // "1,000" is a thousand for a frequency, otherwise a comma is a decimal point.
    const int comma = s.indexOfChar (',');
    if (isFrequency && comma > 0 && s.substring (comma + 1).upToFirstOccurrenceOf (".", false, false).length() == 3)
        s = s.removeCharacters (",");
    else
        s = s.replaceCharacter (',', '.');

    if (! s.containsAnyOf ("0123456789") || ! s.containsOnly ("+-.0123456789eE")
        || s.indexOfChar ('.') != s.lastIndexOfChar ('.') || s.lastIndexOfAnyOf ("+-") > 0 && ! s.containsAnyOf ("eE"))
        return false;
    value = s.getDoubleValue();
    return std::isfinite (value);
}

juce::String shorten (const juce::String& s)   { return s.length() > 40 ? s.substring (0, 40) + "..." : s; }
}

ImportResult parseEqText (const juce::String& text)
{
    ImportResult r;
    const auto fail = [&] (int line, const juce::String& why)
    {
        r.bands.clear();
        r.error = (line > 0 ? "Line " + juce::String (line) + ": " : juce::String()) + why;
        return r;
    };

    if (text.trim().isEmpty())
        return fail (0, "There's no EQ text here yet.");

    if (text.length() > 200000)
        return fail (0, "That's too long to be an EQ file.");

    auto lines = juce::StringArray::fromLines (text);
    int off = 0;

    for (int i = 0; i < lines.size(); ++i)
    {
        const int n = i + 1;
        auto line = lines[i].replaceCharacter ((juce::juce_wchar) 0xa0, ' ').replaceCharacter ((juce::juce_wchar) 0x2212, '-')
                            .removeCharacters (juce::String::charToString ((juce::juce_wchar) 0xfeff)).trim();
        if (line.isEmpty() || line.startsWithChar ('#') || line.startsWithChar (';'))
            continue;

        const auto command = line.upToFirstOccurrenceOf (":", false, false).trim();

        if (command.startsWithIgnoreCase ("Preamp"))
        {
            // FlatCheck works out its own. Remember this one, so the window can say what happened to it.
            juce::StringArray w;
            w.addTokens (line.fromFirstOccurrenceOf (":", false, false), " \t", {});
            w.removeEmptyStrings();
            if (double v = 0; toNumber (w[0], v)) { r.hasPreamp = true; r.preamp = v; }
            continue;
        }

        if (! command.startsWithIgnoreCase ("Filter") || ! line.containsChar (':'))
        {
            // Room EQ Wizard puts a few harmless header lines on top of its exports.
            bool harmless = line.startsWithIgnoreCase ("Room EQ V");
            for (auto* h : { "Dated", "Notes", "Equaliser", "Equalizer", "Average", "Filter Settings file" })
                harmless = harmless || line.startsWithIgnoreCase (h);
            if (harmless) continue;

            for (auto* h : { "GraphicEQ", "Channel", "Include", "Device", "Stage", "Convolution", "Copy", "Delay", "If", "Eval", "LoudnessCorrection", "VSTPlugin" })
                if (command.equalsIgnoreCase (h))
                    return fail (n, "\"" + juce::String (h) + "\" isn't supported. FlatCheck reads PK, LS and HS filters.");

            return fail (n, "I can't read \"" + shorten (line) + "\". It should look like: Filter 1: ON PK Fc 1000 Hz Gain 3 dB Q 1");
        }

        juce::StringArray w;
        w.addTokens (line.fromFirstOccurrenceOf (":", false, false), " \t", {});
        w.removeEmptyStrings();

        if (w[0].equalsIgnoreCase ("OFF"))                      { ++off; continue; }
        if (! w[0].equalsIgnoreCase ("ON"))                     return fail (n, "a filter needs to say ON or OFF.");

        const auto type = w[1].toUpperCase();
        if (type == "NONE")                                     { ++off; continue; }

        Band b;
        const bool peak = type == "PK" || type == "PEQ" || type == "MODAL";
        const bool low = type == "LS" || type == "LSC", high = type == "HS" || type == "HSC";
        if (type.isEmpty())                                     return fail (n, "the filter type is missing.");
        if (! peak && ! low && ! high)                          return fail (n, "\"" + shorten (w[1]) + "\" filters aren't supported. Use PK, LS, LSC, HS or HSC.");
        b.type = peak ? BandType::peak : low ? BandType::lowShelf : BandType::highShelf;

        juce::String s;
        if (! numberAfter (w, "Fc", s))                         return fail (n, "the frequency (Fc) is missing.");
        if (! toNumber (s, b.freq, true))                       return fail (n, "the frequency \"" + shorten (s) + "\" isn't a number.");
        if (b.freq < 5 || b.freq > 22000)                       return fail (n, "the frequency has to be between 5 and 22000 Hz.");

        if (! numberAfter (w, "Gain", s))                       return fail (n, "the gain is missing.");
        if (! toNumber (s, b.gain))                             return fail (n, "the gain \"" + shorten (s) + "\" isn't a number.");
        if (std::abs (b.gain) > 40)                             return fail (n, "the gain has to be between -40 and 40 dB.");

        // Width: Q, or an octave bandwidth for peaks, or a slope for shelves ("LSC 12 dB").
        bool widthWritten = true;
        double slope = 0;                                       // shelf slope "S", 1 = 12 dB per octave
        if (numberAfter (w, "Q", s))
        {
            if (! toNumber (s, b.q))                            return fail (n, "the Q \"" + shorten (s) + "\" isn't a number.");
            if (b.q < 0.05 || b.q > 50)                         return fail (n, "the Q has to be between 0.05 and 50.");
        }
        else if (peak)
        {
            double octaves = 0;
            if (! numberAfter (w, "Oct", s))                    return fail (n, "the Q is missing.");
            if (! toNumber (s, octaves) || octaves < 0.02 || octaves > 10)
                                                                return fail (n, "the bandwidth has to be between 0.02 and 10 octaves.");
            const double w0 = 2 * pi * b.freq / designRate;
            b.q = 1.0 / (2.0 * std::sinh (std::log (2.0) / 2 * octaves * w0 / std::sin (w0)));
        }
        else
        {
            double value = 0;
            slope = 0.9; widthWritten = false;                                   // Equalizer APO's own default
            if (toNumber (w[2], value) && (w[3].equalsIgnoreCase ("dB") || w[2].endsWithIgnoreCase ("dB")))
            {
                if (value <= 0 || value > 12)                   return fail (n, "a shelf slope has to be between 0 and 12 dB.");
                slope = value / 12; widthWritten = true;
            }
        }

        if (! peak)
        {
            // Same rules as Equalizer APO: LS and HS give the corner of the shelf when a
            // width is written, LSC and HSC always give the middle of the slope.
            const double A = std::pow (10.0, b.gain / 40), k = A + 1 / A;
                        if (slope > 0)  b.q = 1.0 / std::sqrt (k * (1 / slope - 1) + 2);
            else            slope = 1.0 / ((1 / (b.q * b.q) - 2) / k + 1);

            if (widthWritten && (type == "LS" || type == "HS"))
            {
                const double move = std::pow (10.0, std::abs (b.gain) / 80 / slope);
                b.freq = low ? b.freq * move : b.freq / move;
                if (! (slope > 0) || b.freq < 1 || b.freq > 22000)
                    return fail (n, "that shelf is too steep or too close to the edge. Try LSC or HSC.");
            }
        }

        r.bands.push_back (b);
        if (r.bands.size() > ImportResult::mostFilters)         return fail (n, "that's more than 500 filters.");
    }

    if (r.bands.empty())
        return fail (0, off > 0 ? "Every filter in there is switched off." : "I couldn't find any filters in there.");
    r.switchedOff = off;
    return r;
}
}