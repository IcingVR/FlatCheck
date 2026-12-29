#include "PluginProcessor.h"

using namespace flat;

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout FlatCheckProcessor::makeParameters()
{
    using namespace juce;
    const auto number = [] (const char* id, const char* name, float low, float high, float normal, const char* unit)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (low, high, 0.1f), normal,
                                                      AudioParameterFloatAttributes().withLabel (unit));
    };
    const auto choice = [] (const char* id, const char* name, StringArray options)
    {
        return std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, options, 0);
    };
    const auto toggle = [] (const char* id, const char* name, bool on)
    {
        return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, on);
    };

    return { number ("amount", "Amount", 0, 100, 100, "%"),
             choice ("aim", "Aim for", { "AutoEq default", "Harman IEM 2019", "Less bass", "Flat bass" }),
             number ("bass", "Bass", -6, 6, 0, "dB"),
             number ("treble", "Treble", -6, 6, 0, "dB"),
             choice ("preview", "Preview", { "No preview", "Phone", "Car", "Laptop", "Earbuds" }),
             toggle ("bypass", "Bypass", false),
             choice ("phase", "Phase", { "Low delay", "Linear" }),
             choice ("headroom", "Extra headroom", { "0 dB", "1 dB", "3 dB" }),
             toggle ("narrow", "Phone and laptop go mono-ish", true),
             toggle ("exportOff", "Turn off for exports", true) };
}

FlatCheckProcessor::FlatCheckProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FlatCheck", makeParameters()),
      juce::Thread ("FlatCheck filters")
{
    bypassValue = apvts.getRawParameterValue ("bypass");
    exportOffValue = apvts.getRawParameterValue ("exportOff");
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
            apvts.addParameterListener (withId->paramID, this);

    if (prefs->get ("keep", "yes") == "yes")
        if (const auto xml = juce::parseXML (prefs->get ("lastSetup", {})))
            loadState (juce::ValueTree::fromXml (*xml));

    startThread (juce::Thread::Priority::low);
}

FlatCheckProcessor::~FlatCheckProcessor()
{
    signalThreadShouldExit();
    notify();
    stopThread (5000);
    cancelPendingUpdate();
    clearUsed();
    delete incoming.exchange (nullptr);
    for (auto* f : active) delete f;
}

//==============================================================================
void FlatCheckProcessor::setParam (const char* id, float value)
{
    auto* p = apvts.getParameter (id);
    const float v = p->convertTo0to1 (value);
    if (p->getValue() == v) return;
    p->beginChangeGesture();
    p->setValueNotifyingHost (v);
    p->endChangeGesture();
}

Settings FlatCheckProcessor::readSettings() const
{
    Settings s;
    s.amount = param ("amount");
    s.bass = param ("bass");
    s.treble = param ("treble");
    s.aim = (Aim) juce::roundToInt (param ("aim"));
    s.preview = (Preview) juce::roundToInt (param ("preview"));
    s.phase = (Phase) juce::roundToInt (param ("phase"));
    s.headroom = std::array<double, 3> { 0, 1, 3 }[(size_t) juce::jlimit (0, 2, juce::roundToInt (param ("headroom")))];
    s.narrowPreviews = param ("narrow") > 0.5f;
    return s;
}

FlatCheckProcessor::Snapshot FlatCheckProcessor::snapshot()
{
    const juce::ScopedLock sl (stateLock);
    Snapshot s { eq, readSettings(), 0, param ("bypass") > 0.5f };
    if (mix)
    {
        const double normal = SoundCurve (eq, s.settings, *data).loudnessDb();
        s.settings.mix = true;
        s.settings.estimateBass = estimateBass;
        s.match = std::min (0.0, normal - SoundCurve (eq, s.settings, *data).loudnessDb());
    }
    return s;
}

void FlatCheckProcessor::setMix (bool on)
{
    { const juce::ScopedLock sl (stateLock); mix = on; }
    changed();
}

void FlatCheckProcessor::setEstimateBass (bool on)
{
    { const juce::ScopedLock sl (stateLock); estimateBass = on; }
    changed();
}

//==============================================================================
void FlatCheckProcessor::replaceEq (std::shared_ptr<LoadedEq> next)
{
    {
        const juce::ScopedLock sl (stateLock);
        eq = std::move (next);
    }
    changed();
}

void FlatCheckProcessor::chooseHeadphone (int model, int profile)
{
    if (model < 0 || model >= (int) data->models.size()) return;
    const auto& m = data->models[(size_t) model];
    const auto& p = m.profiles[(size_t) juce::jlimit (0, (int) m.profiles.size() - 1, profile)];
    const auto& s = data->sources[(size_t) p.source];

    auto e = std::make_shared<LoadedEq>();
    e->name = m.name;
    e->source = s.name + (s.rig.isEmpty() ? "" : ", " + s.rig);
    e->isInEar = s.form == Form::inEar;
    e->bands = p.bands;
    e->target = data->targets[(size_t) p.target];
    e->harmanPair = p.harmanPair;
    replaceEq (e);
}

static Target targetForImport (int i)
{
    if (i == 1) return { "AutoEq in-ear", { 8.0 } };
    if (i == 2) return { "Harman over-ear 2018 without bass", { 6.0 } };
    if (i == 3) return { "Harman in-ear 2019 without bass", { 9.5 } };
    return {};
}

juce::StringArray FlatCheckProcessor::importTargetNames()
{
    return { "I don't know", "AutoEq in-ear", "Harman over-ear 2018", "Harman in-ear 2019" };
}

int FlatCheckProcessor::importTarget() const    { const juce::ScopedLock sl (stateLock); return importTargetIndex; }

juce::String FlatCheckProcessor::importEq (const juce::String& text, const juce::String& name, int target)
{
    auto r = parseEqText (text);
    if (! r.ok()) return r.error;

    auto e = std::make_shared<LoadedEq>();
    e->name = name.isEmpty() ? "Imported EQ" : name;
    e->imported = true;
    e->bands = std::move (r.bands);
    e->target = targetForImport (target);
    { const juce::ScopedLock sl (stateLock); importTargetIndex = target; }
    replaceEq (e);
    return {};
}

void FlatCheckProcessor::setImportTarget (int target)
{
    std::shared_ptr<LoadedEq> e;
    {
        const juce::ScopedLock sl (stateLock);
        if (eq == nullptr || ! eq->imported) return;
        e = std::make_shared<LoadedEq> (*eq);
        importTargetIndex = target;
    }
    e->target = targetForImport (target);
    replaceEq (e);
}

void FlatCheckProcessor::resetEverything()
{
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            setParam (r->paramID.toRawUTF8(), r->convertFrom0to1 (r->getDefaultValue()));
    { const juce::ScopedLock sl (stateLock); mix = false; estimateBass = true; }
    replaceEq (nullptr);
}

//==============================================================================
juce::ValueTree FlatCheckProcessor::saveState()
{
    auto state = apvts.copyState();
    const juce::ScopedLock sl (stateLock);
    state.setProperty ("format", 1, nullptr);
    state.setProperty ("mix", mix, nullptr);
    state.setProperty ("estimateBass", estimateBass, nullptr);
    for (int i = state.getNumChildren(); --i >= 0;)
        if (! state.getChild (i).hasProperty ("id")) state.removeChild (i, nullptr);

    if (eq != nullptr)
    {
        juce::StringArray boosts;
        for (auto b : eq->target.bassBoosts) boosts.add (juce::String (b));
        juce::ValueTree e ("EQ", { { "name", eq->name }, { "source", eq->source }, { "imported", eq->imported }, { "inEar", eq->isInEar },
                                   { "target", eq->target.name }, { "boosts", boosts.joinIntoString (" ") },
                                   { "harman", eq->harmanPair > 0 }, { "importTarget", importTargetIndex } });
        for (auto& b : eq->bands)
            e.appendChild ({ "BAND", { { "type", (int) b.type }, { "freq", b.freq }, { "gain", b.gain }, { "q", b.q } } }, nullptr);
        state.appendChild (e, nullptr);
    }
    return state;
}

void FlatCheckProcessor::loadState (juce::ValueTree state)
{
    if (! state.hasType (apvts.state.getType())) return;

    std::shared_ptr<LoadedEq> next;
    int importIndex = 0;
    if (const auto e = state.getChildWithName ("EQ"); e.isValid())
    {
        next = std::make_shared<LoadedEq>();
        next->name = e["name"].toString();
        next->source = e["source"].toString();
        next->imported = e["imported"];
        next->isInEar = e["inEar"];
        next->target.name = e["target"].toString();
        for (auto& b : juce::StringArray::fromTokens (e["boosts"].toString(), false))
            next->target.bassBoosts.push_back (juce::jlimit (-20.0, 20.0, b.getDoubleValue()));
        if (e["harman"])
            for (int i = 0; i < data->numHarmanPairs(); ++i)
                if (data->curves[(size_t) i].name == next->target.name) next->harmanPair = i + 1;
        importIndex = juce::jlimit (0, 3, (int) e["importTarget"]);
        for (const auto& b : e)
        {
            Band band { (BandType) juce::jlimit (0, 2, (int) b["type"]), b["freq"], b["gain"], b["q"] };
            if (band.freq > 0 && band.freq <= 22000 && std::abs (band.gain) <= 60 && band.q > 0.01 && next->bands.size() < 500)
                next->bands.push_back (band);
        }
    }

    apvts.replaceState (state);
    {
        const juce::ScopedLock sl (stateLock);
        eq = next;
        importTargetIndex = importIndex;
        mix = state.getProperty ("mix", false);
        estimateBass = state.getProperty ("estimateBass", true);
    }
    changed();
}

void FlatCheckProcessor::getStateInformation (juce::MemoryBlock& out)
{
    if (const auto xml = saveState().createXml())
        copyXmlToBinary (*xml, out);
}

void FlatCheckProcessor::setStateInformation (const void* d, int size)
{
    if (const auto xml = getXmlFromBinary (d, size))
        loadState (juce::ValueTree::fromXml (*xml));
}

void FlatCheckProcessor::rememberSetup()
{
    if (prefs->get ("keep", "yes") == "yes")
        if (const auto xml = saveState().createXml())
            prefs->set ("lastSetup", xml->toString (juce::XmlElement::TextFormat().singleLine()));
}

//==============================================================================
FlatCheckProcessor::FilterPtr FlatCheckProcessor::makeFilter (const Snapshot& s, double sampleRate) const
{
    const SoundCurve curve (s.eq, s.settings, *data);
    auto f = std::make_unique<Filter> (makeImpulse (curve, curve.preampDb() + s.match, s.settings.phase, sampleRate), sampleRate);
    f->latency = s.settings.phase == Phase::linear ? linearLength (sampleRate) / 2 : 0;
    f->width = (float) curve.width();
    // Bypass plays the untouched sound turned down to the same loudness. Never up.
    f->bypassGain = juce::Decibels::decibelsToGain ((float) std::min (0.0, curve.loudnessDb() + s.match));
    return f;
}

void FlatCheckProcessor::buildNow()
{
    const juce::ScopedLock sl (buildLock);
    clearUsed();
    const double r = rate.load();
    const auto version = wanted.load();
    if (r <= 0 || version == built.load()) return;

    auto f = makeFilter (snapshot(), r);
    newestLatency = f->latency;
    built = version;
    ++filtersBuilt;
    delete incoming.exchange (f.release());         // replaces one that was never picked up
    if (newestLatency.load() != reportedLatency.load()) triggerAsyncUpdate();
}

void FlatCheckProcessor::run()
{
    while (! threadShouldExit())
    {
        buildNow();
        wait (15);                                  // automation can't wake this safely, so look now and then
    }
}

void FlatCheckProcessor::handleAsyncUpdate()
{
    reportedLatency = newestLatency.load();
    setLatencySamples (reportedLatency.load());
}

void FlatCheckProcessor::clearUsed()
{
    const auto r = usedFifo.read (usedFifo.getNumReady());
    r.forEach ([this] (int i) { delete std::exchange (used[i], nullptr); });
}

//==============================================================================
bool FlatCheckProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void FlatCheckProcessor::prepareToPlay (double sampleRate, int)
{
    const juce::ScopedLock sl (buildLock);
    rate = sampleRate;

    delete incoming.exchange (nullptr);
    for (auto*& f : active) delete std::exchange (f, nullptr);
    clearUsed();

    convolver.prepare (sampleRate);
    for (auto& d : dry) d.assign ((size_t) (linearLength (sampleRate) / 2 + Filter::smallBlock), 0.0f);   // room for the delay and one chunk
    dryPos = 0;
    current = 0;
    fade = 0;
    fadeStep = (float) (1.0 / (0.02 * sampleRate));
    bypassMix = bypassValue->load() > 0.5f ? 1.0f : 0.0f;

    const auto version = wanted.load();
    active[0] = makeFilter (snapshot(), sampleRate).release();
    built = version;
    convolver.start (0, active[0], true);
    newestLatency = reportedLatency = active[0]->latency;
    setLatencySamples (active[0]->latency);
}

void FlatCheckProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin (2, buffer.getNumChannels()), total = buffer.getNumSamples();
    if (channels == 0 || total == 0 || active[current] == nullptr) return;

    const bool rendering = isNonRealtime();
    const bool passThrough = rendering && exportOffValue->load() > 0.5f;
    if (rendering && ! passThrough)
        buildNow();                                 // offline there is time to be exact

    const float bypassGoal = bypassValue->load() > 0.5f ? 1.0f : 0.0f;
    const int dryLength = (int) dry[0].size();
    const int other = 1 - current;
    float peak = 0;

    // Start on a waiting filter as soon as the last crossfade is over.
    if (active[1 - current] == nullptr)
        if (auto* f = incoming.exchange (nullptr))
        {
            active[other] = f;
            convolver.start (other, f, false);
            fade = 0;
        }

    float* out[2] = { buffer.getWritePointer (0), buffer.getWritePointer (channels - 1) };

    for (int done = 0; done < total;)
    {
        const int num = juce::jmin (convolver.maxChunk(), total - done);
        convolver.push (out[0] + done, out[1] + done, num);

        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < num; ++i)
                dry[c][(size_t) ((dryPos + i) % dryLength)] = out[c][done + i];

        constexpr int most = Filter::smallBlock;
        float wet[2][2][most];
        const bool fading = active[1 - current] != nullptr && convolver.isReady (1 - current);

        // One filter's finished sound: stereo width, and the matched dry sound for bypass.
        const auto render = [&] (int slot)
        {
            const auto& f = *active[slot];
            auto* l = wet[slot][0];
            auto* r = wet[slot][1];
            convolver.read (slot, l, r, num);
            float mix = bypassMix;
            for (int i = 0; i < num; ++i)
            {
                const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]) * f.width;
                if (f.width != 1.0f) { l[i] = mid + side; r[i] = mid - side; }

                mix = bypassGoal > mix ? juce::jmin (bypassGoal, mix + fadeStep) : juce::jmax (bypassGoal, mix - fadeStep);
                if (mix > 0)
                {
                    const auto at = (size_t) ((dryPos + i - f.latency + dryLength) % dryLength);
                    l[i] += mix * (dry[0][at] * f.bypassGain - l[i]);
                    r[i] += mix * (dry[1][at] * f.bypassGain - r[i]);
                }
            }
            return mix;
        };

        const float mixAfter = render (current);
        if (fading) render (1 - current);

        for (int i = 0; i < num; ++i)
        {
            if (fading) fade = juce::jmin (1.0f, fade + fadeStep);
            for (int c = 0; c < channels; ++c)
            {
                float v = wet[current][c][i];
                if (fading) v += fade * (wet[1 - current][c][i] - v);
                out[c][done + i] = v;
            }
        }

        if (passThrough)
        {
            const int late = reportedLatency.load();
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < num; ++i)
                    out[c][done + i] = dry[c][(size_t) ((dryPos + i - late + dryLength) % dryLength)];
        }

        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < num; ++i)
                peak = juce::jmax (peak, std::abs (out[c][done + i]));

        bypassMix = mixAfter;
        dryPos = (dryPos + num) % dryLength;
        done += num;

        if (fading && fade >= 1.0f)
        {
            // Hand the old filter back to be deleted on the builder's thread.
            const auto w = usedFifo.write (1);
            if (w.blockSize1 + w.blockSize2 == 1)
            {
                convolver.stop (current);
                used[w.blockSize1 == 1 ? w.startIndex1 : w.startIndex2] = std::exchange (active[current], nullptr);
                current = 1 - current;
                fade = 0;
            }
        }
    }

    float old = outputPeak.load();
    while (peak > old && ! outputPeak.compare_exchange_weak (old, peak)) {}
}

#if ! FLATCHECK_HAS_EDITOR
juce::AudioProcessorEditor* FlatCheckProcessor::createEditor()  { return new juce::GenericAudioProcessorEditor (*this); }
#endif

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()        { return new FlatCheckProcessor(); }