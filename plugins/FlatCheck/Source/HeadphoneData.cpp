#include "HeadphoneData.h"
#include "FlatCheckData.h"

namespace flat
{
juce::String formName (Form f)
{
    return f == Form::inEar ? "in-ear" : f == Form::overEar ? "over-ear" : "earbud";
}

double Curve::db (double freq) const
{
    const auto x = (float) std::log (std::max (freq, 1.0));
    if (x <= logFreq.front()) return value.front();
    if (x >= logFreq.back())  return value.back();
    const auto i = (size_t) (std::upper_bound (logFreq.begin(), logFreq.end(), x) - logFreq.begin());
    const double t = (x - logFreq[i - 1]) / (double) (logFreq[i] - logFreq[i - 1]);
    return value[i - 1] + t * (value[i] - value[i - 1]);
}

HeadphoneData::HeadphoneData()                              { load (FlatCheckData::headphones_bin, (size_t) FlatCheckData::headphones_binSize); }
HeadphoneData::HeadphoneData (const void* d, size_t size)   { load (d, size); }

void HeadphoneData::load (const void* data, size_t size)
{
    juce::MemoryBlock raw;
    {
        juce::MemoryInputStream packed (data, size, false);
        juce::GZIPDecompressorInputStream unzip (&packed, false, juce::GZIPDecompressorInputStream::gzipFormat);
        unzip.readIntoMemoryBlock (raw);
    }

    juce::MemoryInputStream in (raw, false);
    auto u8  = [&] { return (int) (uint8_t) in.readByte(); };
    auto u16 = [&] { return (int) (uint16_t) in.readShort(); };
    auto str = [&]
    {
        char text[256];
        const int n = u8();
        in.read (text, n);
        return juce::String::fromUTF8 (text, n);
    };

    char magic[4] = {};
    in.read (magic, 4);
    if (std::memcmp (magic, "FCH1", 4) != 0) { jassertfalse; return; }

    for (int i = u16(); --i >= 0;)
    {
        Source s;
        s.name = str(); s.rig = str(); s.form = (Form) u8();
        sources.push_back (s);
    }

    for (int i = 0, n = u16(); i < n; ++i)
    {
        Target t;
        t.name = str();
        for (int k = u8(); --k >= 0;) t.bassBoosts.push_back (in.readFloat());
        if (i == 0) t.name.clear();                         // entry 0 means "unknown"
        targets.push_back (t);
    }

    for (int i = u8(); --i >= 0;)
    {
        Curve c;
        c.name = str();
        const auto n = (size_t) u16();
        c.logFreq.resize (n); c.value.resize (n);
        for (auto& f : c.logFreq) f = std::log (in.readFloat());
        for (auto& v : c.value)   v = in.readFloat();
        curves.push_back (std::move (c));
    }

    models.resize ((size_t) u16());
    for (auto& m : models)
    {
        m.name = str();
        m.key = makeKey (m.name, &m.wordStarts);
        m.profiles.resize ((size_t) u8());
        for (auto& p : m.profiles)
        {
            p.source = u8(); p.target = u8(); p.harmanPair = u8();
            p.bands.resize ((size_t) u8());
            for (auto& b : p.bands)
            {
                b.type = (BandType) u8();
                b.freq = u16();
                b.gain = in.readShort() / 10.0;
                b.q    = u16() / 100.0;
            }
        }
    }
    jassert (in.isExhausted());
}

double HeadphoneData::harmanDifference (int pair, double freq) const
{
    if (pair <= 0 || pair > numHarmanPairs()) return 0.0;
    const auto& autoEq = curves[(size_t) pair - 1];
    const auto& harman = curves[(size_t) (pair - 1 + numHarmanPairs())];
    return harman.db (freq) - autoEq.db (freq);
}

int HeadphoneData::find (const juce::String& name) const
{
    for (size_t i = 0; i < models.size(); ++i)
        if (models[i].name == name) return (int) i;
    return -1;
}

static juce::juce_wchar plainLetter (juce::juce_wchar c)
{
    // enough to let "ecoute" find "écoute" without a full Unicode table
    static const juce::String from (juce::CharPointer_UTF8 ("\xc3\xa0\xc3\xa1\xc3\xa2\xc3\xa3\xc3\xa4\xc3\xa5\xc3\xa7\xc3\xa8\xc3\xa9\xc3\xaa\xc3\xab\xc3\xac\xc3\xad\xc3\xae\xc3\xaf\xc3\xb1\xc3\xb2\xc3\xb3\xc3\xb4\xc3\xb5\xc3\xb6\xc3\xb8\xc3\xb9\xc3\xba\xc3\xbb\xc3\xbc\xc3\xbd"));
    static const juce::String to ("aaaaaaceeeeiiiinoooooouuuuy");
    c = juce::CharacterFunctions::toLowerCase (c);
    const int i = c < 128 ? -1 : from.indexOfChar (c);
    return i < 0 ? c : to[i];
}

juce::String HeadphoneData::makeKey (const juce::String& s, std::vector<int>* starts)
{
    juce::String out;
    bool newWord = true;
    for (auto p = s.getCharPointer(); ! p.isEmpty();)
    {
        const auto c = plainLetter (p.getAndAdvance());
        if (juce::CharacterFunctions::isLetterOrDigit (c))
        {
            if (newWord && starts != nullptr) starts->push_back (out.length());
            newWord = false;
            out << juce::String::charToString (c);
        }
        else
            newWord = true;
    }
    return out;
}

std::vector<int> HeadphoneData::search (const juce::String& query) const
{
    juce::StringArray words;
    words.addTokens (query, " \t\r\n", {});
    for (auto& w : words) w = makeKey (w);
    words.removeEmptyStrings();

    std::vector<int> result;
    if (words.isEmpty())
    {
        result.resize (models.size());
        for (size_t i = 0; i < result.size(); ++i) result[i] = (int) i;
        return result;
    }

    const auto joined = words.joinIntoString ({});
    std::vector<int> score (models.size(), -1);

    for (size_t i = 0; i < models.size(); ++i)
    {
        const auto& m = models[i];
        bool all = true;
        for (auto& w : words) all = all && m.key.contains (w);
        if (! all) continue;

        const int length = m.key.length();
        int best = 7;                                       // the words are there, but apart
        for (int at = m.key.indexOf (joined); at >= 0; at = m.key.indexOf (at + 1, joined))
        {
            const int end = at + joined.length();
            const auto isStart = [&] (int pos) { return std::find (m.wordStarts.begin(), m.wordStarts.end(), pos) != m.wordStarts.end(); };
            const bool startsWord = isStart (at), endsWord = end == length || isStart (end);
            best = std::min (best, at == 0 && end == length ? 0     // the whole name
                                 : startsWord && end == length ? 1  // the whole model, brand left out
                                 : at == 0 && endsWord ? 2
                                 : startsWord && endsWord ? 3
                                 : at == 0 ? 4
                                 : startsWord ? 5 : 6);
        }
        score[i] = best * 1000 + std::min (length, 999);    // then the shorter name wins
        result.push_back ((int) i);
    }

    std::stable_sort (result.begin(), result.end(), [&] (int a, int b) { return score[(size_t) a] < score[(size_t) b]; });
    return result;
}
}