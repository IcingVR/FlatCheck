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
    // IDs, order, ranges and choices are what saved projects and automation hold on to. Only add at the end.
    const auto choice = [] (const char* id, const char* name, StringArray options)
    {
        return std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, options, 0);
    };
    const auto toggle = [] (const char* id, const char* name, bool on, int since = 1)
    {
        return std::make_unique<AudioParameterBool> (ParameterID { id, since }, name, on);
    };

    return { number ("amount", "Amount", 0, 100, 100, "%"),
             choice ("aim", "Aim for", { "AutoEq default", "Harman IEM 2019", "Less bass", "Flat bass" }),
             number ("bass", "Bass", -6, 6, 0, "dB"),
             number ("treble", "Treble", -6, 6, 0, "dB"),
             choice ("preview", "Preview", { "No preview", "Phone", "Car", "Laptop", "Earbuds" }),
             toggle ("bypass", "Compare dry (was Bypass)", false),
             choice ("phase", "Phase", { "Low delay", "Linear" }),
             choice ("headroom", "Extra headroom", { "0 dB", "1 dB", "3 dB" }),
             toggle ("narrow", "Phone and laptop go mono-ish", true),
             toggle ("exportOff", "Turn off for exports", true),
             // new in 0.2.0
             toggle ("unity", "Unity bypass", false, 2),
             toggle ("mono", "Mono", false, 2),
             std::make_unique<AudioParameterFloat> (ParameterID { "trebleStrength", 2 }, "Correction above 8 kHz", NormalisableRange<float> (0, 100, 0.1f), 100.0f,
                                                    AudioParameterFloatAttributes().withLabel ("%")),
             toggle ("guessBass", "Guess unknown bass target", false, 2) };
}

FlatCheckProcessor::FlatCheckProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FlatCheck", makeParameters()),
      juce::Thread ("FlatCheck filters")
{
    compareRamp.source = apvts.getRawParameterValue ("bypass");
    unityRamp.source = apvts.getRawParameterValue ("unity");
    monoRamp.source = apvts.getRawParameterValue ("mono");
    narrowRamp.source = apvts.getRawParameterValue ("narrow");
    exportOffValue = apvts.getRawParameterValue ("exportOff");
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
            apvts.addParameterListener (withId->paramID, this);

    if (prefs->get ("keep", "yes") == "yes")
        if (const auto xml = juce::parseXML (prefs->get ("lastSetup", {})))
        {
            // A new copy never starts bypassed, in mono or on a preview: all are easy to forget about.
            // A saved project still gets its own, since the DAW loads that after this.
            auto last = juce::ValueTree::fromXml (*xml);
            for (auto* id : { "preview", "bypass", "unity", "mono" })
                if (auto p = last.getChildWithProperty ("id", id); p.isValid()) p.setProperty ("value", 0.0f, nullptr);
            loadState (last);
            if (legacy) convertToNew();             // remembered by 0.1.x, but this is a new session
        }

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
    if (const int a = auditioned.load(); a >= 0) s.preview = (Preview) juce::jlimit (0, 4, a);
    s.phase = (Phase) juce::roundToInt (param ("phase"));
    s.headroom = std::array<double, 3> { 0, 1, 3 }[(size_t) juce::jlimit (0, 2, juce::roundToInt (param ("headroom")))];
    s.trebleStrength = param ("trebleStrength") / 100.0;
    s.estimateBass = param ("guessBass") > 0.5f;
    return s;
}

FlatCheckProcessor::Snapshot FlatCheckProcessor::snapshot()
{
    const juce::ScopedLock sl (stateLock);
    Snapshot s { eq, readSettings(), 0, param ("unity") > 0.5f, param ("bypass") > 0.5f, param ("mono") > 0.5f };
    if (! legacy) return s;

    // Old projects: what 0.1.1 had, and nothing it didn't.
    s.settings.legacy = true;
    s.settings.trebleStrength = 1;
    s.settings.estimateBass = estimateBass;
    if (mix)
    {
        const double normal = SoundCurve (eq, s.settings, *data).loudnessDb();
        s.settings.mix = true;
        s.match = std::min (0.0, normal - SoundCurve (eq, s.settings, *data).loudnessDb());
    }
    return s;
}

// The values the Mix preset puts in place.
static constexpr float mixAim = (float) Aim::lessBass, mixTreble = 50;

void FlatCheckProcessor::setMix (bool on)
{
    auto back = beforeMix;
    bool old;
    {
        const juce::ScopedLock sl (stateLock);
        if (mix == on) return;
        old = legacy;
        mix = on;
        back = beforeMix;
        if (on && ! old) beforeMix = { -1, param ("aim"), param ("trebleStrength"), param ("guessBass") };
    }
    if (! old)
    {
        setParam ("aim", on ? mixAim : back.aim);
        setParam ("trebleStrength", on ? mixTreble : back.trebleStrength);
        if (! on) setParam ("guessBass", back.guess);
        if (! on && back.amount >= 0) setParam ("amount", back.amount);
    }
    changed();
}

bool FlatCheckProcessor::mixIsEdited() const
{
    return ! isLegacy() && mixOn() && (param ("aim") != mixAim || std::abs (param ("trebleStrength") - mixTreble) > 0.05f);
}

void FlatCheckProcessor::setEstimateBass (bool on)
{
    bool old;
    { const juce::ScopedLock sl (stateLock); old = legacy; if (old) estimateBass = on; }
    if (! old) setParam ("guessBass", on ? 1.0f : 0.0f);
    changed();
}

void FlatCheckProcessor::useAutoEq()
{
    { const juce::ScopedLock sl (stateLock); mix = false; }
    setParam ("aim", 0);
    setParam ("trebleStrength", 100);
    setParam ("amount", 100);
    changed();
}

//==============================================================================
juce::StringArray FlatCheckProcessor::conversionSummary()
{
    const auto old = snapshot();
    if (! old.settings.legacy) return {};
    const bool known = old.eq != nullptr && old.eq->target.isKnown();

    auto next = old.settings;
    next.legacy = next.mix = false;
    next.estimateBass = old.settings.mix && ! known && old.settings.estimateBass;
    if (old.settings.mix) { next.amount = 100; next.aim = Aim::lessBass; next.trebleStrength = mixTreble / 100; }

    const double r = rate.load() > 0 ? rate.load() : 48000.0;
    const auto before = finishImpulse (SoundCurve (old.eq, old.settings, *data), old.match, r).gain;
    const auto after = finishImpulse (SoundCurve (old.eq, next, *data), 0, r).gain;
    const auto dB = [] (double v) { return juce::String (std::abs (v) < .05 ? 0.0 : v, 1) + " dB"; };

    juce::StringArray s;
    if (old.settings.mix)
    {
        s.add ("The old Mix becomes settings you can change: Less bass, 50% above 8 kHz, Amount 100%.");
        s.add ("Close to the old Mix, not identical. Mix off brings back your Amount and Aim for.");
        if (next.estimateBass) s.add ("Guessing the bass of this unknown target stays on.");
    }
    else s.add ("Your EQ curve stays the same.");
    s.add ("The gain goes from " + dB (before.total()) + " to " + dB (after.total()) + ".");
    if (before.loudestNow > 0.05) s.add ("The old gain left the EQ up to " + dB (before.loudestNow) + " over. The new one doesn't.");
    s.add ("Bypass automation still means dry at a matched level. It's called Compare dry now.");
    return s;
}

void FlatCheckProcessor::convertToNew()
{
    bool oldMix, known, guess;
    {
        const juce::ScopedLock sl (stateLock);
        if (! legacy) return;
        oldMix = mix;
        known = eq != nullptr && eq->target.isKnown();
        guess = estimateBass;
        if (mix) beforeMix = { param ("amount"), param ("aim"), 100, 0 };
    }
    setParam ("trebleStrength", oldMix ? mixTreble : 100);
    setParam ("guessBass", oldMix && ! known && guess ? 1.0f : 0.0f);
    if (oldMix) { setParam ("aim", mixAim); setParam ("amount", 100); }
    { const juce::ScopedLock sl (stateLock); legacy = false; }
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

/** Call before putting something else in the place of an import. */
void FlatCheckProcessor::keepImport()
{
    const juce::ScopedLock sl (stateLock);
    if (eq == nullptr || ! eq->imported) return;
    keptImport = eq;
    keptTargetIndex = importTargetIndex;
}

void FlatCheckProcessor::bringBackImport()
{
    {
        const juce::ScopedLock sl (stateLock);
        if (keptImport == nullptr) return;
        const auto back = std::exchange (keptImport, nullptr);
        const int target = keptTargetIndex;
        keepImport();                               // if another import is on, the two trade places
        eq = back;
        importTargetIndex = target;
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
    e->source = s.fullName();
    e->isInEar = s.form == Form::inEar;
    e->bands = p.bands;
    e->target = data->targets[(size_t) p.target];
    e->harmanPair = p.harmanPair;
    keepImport();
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
    r.bands.clear();
    lastImport = r;
    e->target = targetForImport (target);
    keepImport();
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
    { const juce::ScopedLock sl (stateLock); mix = legacy = false; estimateBass = true; beforeMix = {}; keptImport = nullptr; }
    auditioned = -1;
    replaceEq (nullptr);
}

//==============================================================================
static juce::ValueTree treeFrom (const char* type, const LoadedEq& eq, int importTarget)
{
    juce::StringArray boosts;
    for (auto b : eq.target.bassBoosts) boosts.add (juce::String (b));
    juce::ValueTree e (type, { { "name", eq.name }, { "source", eq.source }, { "imported", eq.imported }, { "inEar", eq.isInEar },
                               { "target", eq.target.name }, { "boosts", boosts.joinIntoString (" ") },
                               { "harman", eq.harmanPair > 0 }, { "importTarget", importTarget } });
    for (auto& b : eq.bands)
        e.appendChild ({ "BAND", { { "type", (int) b.type }, { "freq", b.freq }, { "gain", b.gain }, { "q", b.q } } }, nullptr);
    return e;
}

static std::shared_ptr<LoadedEq> eqFrom (const juce::ValueTree& e, const HeadphoneData& data, int& importTarget)
{
    if (! e.isValid()) return {};
    auto eq = std::make_shared<LoadedEq>();
    eq->name = e["name"].toString();
    eq->source = e["source"].toString();
    eq->imported = e["imported"];
    eq->isInEar = e["inEar"];
    eq->target.name = e["target"].toString();
    for (auto& b : juce::StringArray::fromTokens (e["boosts"].toString(), false))
        eq->target.bassBoosts.push_back (juce::jlimit (-20.0, 20.0, b.getDoubleValue()));
    if (e["harman"])
        for (int i = 0; i < data.numHarmanPairs(); ++i)
            if (data.curves[(size_t) i].name == eq->target.name) eq->harmanPair = i + 1;
    importTarget = juce::jlimit (0, 3, (int) e["importTarget"]);
    for (const auto& b : e)
    {
        Band band { (BandType) juce::jlimit (0, 2, (int) b["type"]), b["freq"], b["gain"], b["q"] };
        if (band.freq > 0 && band.freq <= 22000 && std::abs (band.gain) <= 60 && band.q > 0.01 && eq->bands.size() < 500)
            eq->bands.push_back (band);
    }
    return eq;
}

juce::ValueTree FlatCheckProcessor::saveState()
{
    auto state = apvts.copyState();
    const juce::ScopedLock sl (stateLock);
    // Format 1 is 0.1.x. An old project stays format 1, even saved from here, until it's converted.
    state.setProperty ("format", legacy ? 1 : 2, nullptr);
    state.setProperty ("mix", mix, nullptr);
    state.setProperty ("estimateBass", estimateBass, nullptr);
    for (auto [key, value] : std::initializer_list<std::pair<const char*, float>> { { "mixAmount", beforeMix.amount }, { "mixAim", beforeMix.aim },
                                                                                   { "mixTreble", beforeMix.trebleStrength }, { "mixGuess", beforeMix.guess } })
    {
        if (mix && ! legacy) state.setProperty (key, value, nullptr);
        else                 state.removeProperty (key, nullptr);
    }
    for (int i = state.getNumChildren(); --i >= 0;)
        if (! state.getChild (i).hasProperty ("id")) state.removeChild (i, nullptr);

    if (eq != nullptr) state.appendChild (treeFrom ("EQ", *eq, importTargetIndex), nullptr);
    if (keptImport != nullptr) state.appendChild (treeFrom ("KEPT", *keptImport, keptTargetIndex), nullptr);
    return state;
}

void FlatCheckProcessor::loadState (juce::ValueTree state)
{
    if (! state.hasType (apvts.state.getType())) return;

    int importIndex = 0, keptIndex = 0;
    const auto next = eqFrom (state.getChildWithName ("EQ"), *data, importIndex);
    const auto kept = eqFrom (state.getChildWithName ("KEPT"), *data, keptIndex);

    // JUCE leaves a setting alone if the project doesn't mention it. Say it, or an old project
    // would take over whatever this copy happened to be doing, Unity bypass included.
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! state.getChildWithProperty ("id", r->paramID).isValid())
                state.appendChild ({ "PARAM", { { "id", r->paramID }, { "value", r->convertFrom0to1 (r->getDefaultValue()) } } }, nullptr);

    auditioned = -1;
    apvts.replaceState (state);
    {
        const juce::ScopedLock sl (stateLock);
        eq = next;
        importTargetIndex = importIndex;
        keptImport = kept;
        keptTargetIndex = keptIndex;
        mix = state.getProperty ("mix", false);
        estimateBass = state.getProperty ("estimateBass", true);
        legacy = (int) state.getProperty ("format", 1) < 2;
        beforeMix = { state.getProperty ("mixAmount", -1), state.getProperty ("mixAim", 0), state.getProperty ("mixTreble", 100), state.getProperty ("mixGuess", 0) };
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
void FlatCheckProcessor::parameterChanged (const juce::String& id, float)
{
    ++changes;
    // These only choose what comes out. The filter stays, so there's nothing to build.
    for (auto* cheap : { "bypass", "unity", "mono", "narrow", "exportOff" })
        if (id == cheap) return;
    ++wanted;
}

FlatCheckProcessor::FilterPtr FlatCheckProcessor::makeFilter (const Snapshot& s, double sampleRate)
{
    const SoundCurve curve (s.eq, s.settings, *data);
    auto h = finishImpulse (curve, s.match, sampleRate);
    if (! h.usable) return {};
    auto f = std::make_unique<Filter> (h.samples, sampleRate);
    f->gain = h.gain;
    f->gain.id = ++newestId;
    f->latency = h.gain.latency;
    f->width = (float) curve.width();
    f->bypassGain = juce::Decibels::decibelsToGain ((float) h.gain.compare);
    {
        const juce::ScopedLock sl (infoLock);
        std::erase_if (infos, [&] (auto& i) { return i.id != appliedId.load() && i.id + 64 < f->gain.id; });
        infos.push_back (f->gain);
    }
    return f;
}

bool FlatCheckProcessor::playingNow() const
{
    // Some hosts just stop calling when playback stops, so an old "playing" doesn't count.
    return playing.load() && juce::Time::getMillisecondCounter() - lastBlockTime.load() < 300;
}

void FlatCheckProcessor::buildNow()
{
    const juce::ScopedLock sl (buildLock);
    clearUsed();
    const double r = rate.load();
    if (r <= 0) return;
    if (appliedLatency.load() != reportedLatency.load()) triggerAsyncUpdate();

    // One build at a time, always from the newest settings: a run of quick edits becomes one
    // build, and an older one can never land on top of a newer one.
    const auto version = wanted.load();
    const bool canChangePhase = ! playingNow();
    if (version == built.load() && ! (phasePending.load() && canChangePhase)) return;

    // Low delay and Linear are late by different amounts. Hosts only make up for that properly
    // when playback starts, so during playback the change waits.
    auto s = snapshot();
    const bool waits = s.settings.phase != phaseInUse && ! canChangePhase;
    if (waits) s.settings.phase = phaseInUse;
    phasePending = waits;

    if (hasBuilt && s.eq == lastBuilt.eq && s.settings == lastBuilt.settings && s.match == lastBuilt.match)
        unusable = false;                           // back to what's already playing
    else if (auto f = makeFilter (s, r))
    {
        unusable = false;
        lastBuilt = s;
        hasBuilt = true;
        phaseInUse = s.settings.phase;
        ++filtersBuilt;
        delete incoming.exchange (f.release());     // replaces one that was never picked up
    }
    else unusable = true;                           // keep playing the last good one
    built = version;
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
    reportedLatency = appliedLatency.load();
    setLatencySamples (reportedLatency.load());
}

void FlatCheckProcessor::clearUsed()
{
    const auto r = usedFifo.read (usedFifo.getNumReady());
    r.forEach ([this] (int i) { delete std::exchange (used[i], nullptr); });
}

FlatCheckProcessor::Status FlatCheckProcessor::status() const
{
    Status s;
    const auto id = appliedId.load();
    {
        const juce::ScopedLock sl (infoLock);
        for (auto& i : infos) if (i.id == id) s.gain = i;
    }
    s.path = (Path) pathNow.load();
    s.settled = settled.load();
    s.phasePending = phasePending.load();
    s.unusable = unusable.load();
    s.pending = id != newestId.load() || wanted.load() != built.load();
    s.sampleRate = rate.load();
    return s;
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
    dip = 1;
    fadeStep = (float) (1.0 / (0.02 * sampleRate));
    snapRamps();
    wasPlaying = wasRendering = false;
    playing = false;
    mixIn.clear();
    monitorOut.clear();

    const auto version = wanted.load();
    lastBuilt = snapshot();
    auto f = makeFilter (lastBuilt, sampleRate);
    unusable = f == nullptr;
    hasBuilt = f != nullptr;
    if (f == nullptr)
    {
        auto plain = lastBuilt;                     // nothing good to fall back on yet: change nothing
        plain.eq = nullptr;
        plain.match = 0;
        plain.settings = {};
        plain.settings.phase = lastBuilt.settings.phase;
        f = makeFilter (plain, sampleRate);
    }
    active[0] = f.release();
    phaseInUse = lastBuilt.settings.phase;
    phasePending = false;
    built = version;
    convolver.start (0, active[0], true);
    appliedId = active[0]->gain.id;
    appliedLatency = reportedLatency = active[0]->latency;
    pathNow = (int) snapshot().path();
    settled = true;
    setLatencySamples (active[0]->latency);
}

/** Hands a filter back to be deleted on the builder's thread, and moves on to the other one. */
void FlatCheckProcessor::retire (int slot)
{
    const auto w = usedFifo.write (1);
    if (w.blockSize1 + w.blockSize2 != 1) return;   // no room yet, try again after the next chunk
    convolver.stop (slot);
    used[w.blockSize1 == 1 ? w.startIndex1 : w.startIndex2] = std::exchange (active[slot], nullptr);
    current = 1 - slot;
    fade = 0;
    appliedId = active[current]->gain.id;
    appliedLatency = active[current]->latency;
}

/**
    Four ways out, the first that applies wins:
      protected export  an offline render with "Turn off for exports": the input, untouched
      unity bypass      the input, untouched
      compare dry       the input, turned down by the estimated match
      monitor           EQ, preview, width, automatic gain
    All of them are late by the same reported amount.
*/
void FlatCheckProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin (2, buffer.getNumChannels()), total = buffer.getNumSamples();
    if (channels == 0 || total == 0) return;
    mixIn.measure (buffer.getArrayOfReadPointers(), channels, total);
    if (active[current] == nullptr) return;

    const bool rendering = isNonRealtime();
    const bool protect = rendering && exportOffValue->load() > 0.5f;
    bool rolling = rendering;
    if (auto* head = getPlayHead())
        if (const auto at = head->getPosition()) rolling = rolling || at->getIsPlaying();
    playing = rolling;
    lastBlockTime = juce::Time::getMillisecondCounter();
    // A switch made while stopped is complete from the very first sample of playback.
    if ((rolling && ! wasPlaying) || (rendering && ! wasRendering)) snapRamps();
    wasPlaying = rolling;
    wasRendering = rendering;

    if (rendering && ! protect)
        buildNow();                                 // offline there is time to be exact

    const float compareGoal = compareRamp.goal(), unityGoal = unityRamp.goal(), monoGoal = monoRamp.goal(), narrowGoal = narrowRamp.goal();
    const int dryLength = (int) dry[0].size();

    // Start on a waiting filter as soon as the last crossfade is over.
    if (active[1 - current] == nullptr)
        if (auto* f = incoming.exchange (nullptr))
        {
            active[1 - current] = f;
            convolver.start (1 - current, f, false);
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
        float wet[2][2][most], compare[most], unity[most], mono[most], narrow[most];
        compareRamp.run (compare, num, compareGoal, fadeStep);
        unityRamp.run (unity, num, unityGoal, fadeStep);
        monoRamp.run (mono, num, monoGoal, fadeStep);
        narrowRamp.run (narrow, num, narrowGoal, fadeStep);

        const int late = active[current]->latency;
        const auto dryAt = [&] (int c, int i) { return dry[c][(size_t) ((dryPos + i - late + dryLength) % dryLength)]; };
        const bool waiting = active[1 - current] != nullptr && convolver.isReady (1 - current);
        // Two filters with different delays must never be heard together. Those go through a short gap instead.
        const bool newDelay = waiting && active[1 - current]->latency != late && ! protect;
        const bool fading = waiting && active[1 - current]->latency == late;

        // One filter's finished sound: stereo width, and the matched dry sound for Compare.
        const auto render = [&] (int slot)
        {
            const auto& f = *active[slot];
            auto* l = wet[slot][0];
            auto* r = wet[slot][1];
            convolver.read (slot, l, r, num);
            for (int i = 0; i < num; ++i)
            {
                // Preview and Mono share one width, so it can only be narrowed once.
                float width = narrow[i] == 1.0f ? f.width : narrow[i] == 0.0f ? 1.0f : 1.0f + narrow[i] * (f.width - 1.0f);
                width *= 1.0f - mono[i];
                if (width != 1.0f)
                {
                    const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]) * width;
                    l[i] = mid + side; r[i] = mid - side;
                }
                if (const float mix = compare[i]; mix > 0)
                {
                    const float dl = dryAt (0, i) * f.bypassGain, dr = dryAt (1, i) * f.bypassGain;
                    if (mix == 1.0f) { l[i] = dl; r[i] = dr; }
                    else             { l[i] += mix * (dl - l[i]); r[i] += mix * (dr - r[i]); }
                }
            }
        };

        render (current);
        if (fading) render (1 - current);

        for (int i = 0; i < num; ++i)
        {
            if (fading) fade = juce::jmin (1.0f, fade + fadeStep);
            dip = newDelay ? juce::jmax (0.0f, dip - fadeStep) : juce::jmin (1.0f, dip + fadeStep);
            for (int c = 0; c < channels; ++c)
            {
                float v = wet[current][c][i];
                if (fading) v += fade * (wet[1 - current][c][i] - v);
                // Once it's all the way over, this is a copy. No sums, no rounding.
                if (unity[i] == 1.0f)    v = dryAt (c, i);
                else if (unity[i] > 0)   v += unity[i] * (dryAt (c, i) - v);
                if (dip != 1.0f) v *= dip;
                out[c][done + i] = v;
            }
        }

        if (protect)
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < num; ++i)
                    out[c][done + i] = dryAt (c, i);

        dryPos = (dryPos + num) % dryLength;
        done += num;

        if ((fading && fade >= 1.0f) || (newDelay && dip <= 0.0f)) retire (current);
    }

    monitorOut.measure (buffer.getArrayOfReadPointers(), channels, total);
    pathNow = (int) (protect ? Path::protectedExport : unityGoal > 0 ? Path::unity : compareGoal > 0 ? Path::compare : Path::monitor);
    // Unity and a protected export don't care what the filters underneath are up to.
    const bool dryOnly = protect || (unityGoal > 0 && unityRamp.value == 1.0f && dip == 1.0f);
    settled = dryOnly || (compareRamp.value == compareGoal && unityRamp.value == unityGoal && monoRamp.value == monoGoal
                          && narrowRamp.value == narrowGoal && dip == 1.0f && active[1 - current] == nullptr);
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()        { return new FlatCheckProcessor(); }