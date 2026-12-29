#pragma once

#include "EqImport.h"
#include "Filters.h"
#include "Levels.h"
#include "Prefs.h"
#include <juce_audio_processors/juce_audio_processors.h>

/** What comes out, most important first. */
enum class Path { protectedExport = 0, unity, compare, monitor };

class FlatCheckProcessor : public juce::AudioProcessor,
                           private juce::AudioProcessorValueTreeState::Listener,
                           private juce::AsyncUpdater,
                           private juce::Thread
{
public:
    FlatCheckProcessor();
    ~FlatCheckProcessor() override;

    //==== For the window. Message thread only.
    juce::AudioProcessorValueTreeState apvts;
    juce::SharedResourcePointer<flat::HeadphoneData> data;
    juce::SharedResourcePointer<flat::Prefs> prefs;

    void chooseHeadphone (int model, int profile = 0);
    /** Loads pasted text. On an error nothing changes and the reason comes back. */
    juce::String importEq (const juce::String& text, const juce::String& name, int importTarget = 0);
    /** What was in the last file that loaded. Its bands are not kept here. */
    flat::ImportResult lastImport;
    /** Answers to "What was this EQ aimed at?" The first one is "I don't know". */
    static juce::StringArray importTargetNames();
    int importTarget() const;
    void setImportTarget (int);
    /** The last import that something else replaced, so it can always come back. Null if there is none. */
    flat::EqPtr replacedImport() const          { const juce::ScopedLock sl (stateLock); return keptImport; }
    void bringBackImport();

    /** Mix is a preset: Less bass, and half of the correction above 8 kHz. Amount stays. Off brings
        back what those were. In an old project it's 0.1.1's own Mix instead. */
    void setMix (bool);
    bool mixOn() const                          { const juce::ScopedLock sl (stateLock); return mix; }
    /** Whether the settings are still the ones Mix put there. */
    bool mixIsEdited() const;
    /** For an EQ with an unknown target: judge its bass boost by how much bass it adds. */
    void setEstimateBass (bool);
    /** AutoEq's own correction, all of it, in one go. */
    void useAutoEq();

    /** Projects from 0.1.x play as they did until someone converts them. */
    bool isLegacy() const                       { const juce::ScopedLock sl (stateLock); return legacy; }
    juce::StringArray conversionSummary();
    void convertToNew();

    /** Plays a preview for as long as a button is held. Never saved or automated. -1 ends it. */
    void audition (int preview)                 { if (auditioned.exchange (preview) != preview) changed(); }
    int auditioning() const                     { return auditioned.load(); }
    void resetEverything();
    void rememberSetup();

    struct Snapshot
    {
        flat::EqPtr eq;
        flat::Settings settings;
        double match = 0;                       // old projects: turns Mix down if it would be louder
        bool unity = false, compare = false, mono = false;
        Path path() const                       { return unity ? Path::unity : compare ? Path::compare : Path::monitor; }
    };
    Snapshot snapshot();
    flat::EqPtr currentEq() const               { const juce::ScopedLock sl (stateLock); return eq; }
    uint32_t changeCount() const                { return changes.load(); }

    /** What the audio thread is really doing, not what was asked for. */
    struct Status
    {
        flat::GainInfo gain;                    // of the filter that is playing
        Path path = Path::monitor;
        bool settled = true;                    // false during a fade between paths or filters
        bool pending = false;                   // a change hasn't reached the sound yet
        bool phasePending = false;              // the new phase waits until playback stops
        bool unusable = false;                  // the last EQ couldn't be made, the one before still plays
        double sampleRate = 0;
        double gainDb() const                   { return path == Path::monitor ? gain.total() : path == Path::compare ? gain.compare : 0.0; }
        bool ready() const                      { return gain.id != 0; }
    };
    Status status() const;
    flat::LevelTap mixIn, monitorOut;

    float param (const char* id) const          { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const char* id, float value);

    /** Finishes any pending filter now, for tests and offline rendering. */
    void buildNow();
    std::atomic<int> filtersBuilt { 0 };

    //==== The host's side
    void prepareToPlay (double, int) override;
    void releaseResources() override            {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // The host's own bypass is Unity. "bypass" is 0.1.x's Bypass, which meant matched dry, and
    // still does: old automation finds it by its ID.
    juce::AudioProcessorParameter* getBypassParameter() const override  { return apvts.getParameter ("unity"); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                             { return true; }
    const juce::String getName() const override                 { return "FlatCheck"; }
    bool acceptsMidi() const override                           { return false; }
    bool producesMidi() const override                          { return false; }
    double getTailLengthSeconds() const override                { return 0.4; }
    int getNumPrograms() override                               { return 1; }
    int getCurrentProgram() override                            { return 0; }
    void setCurrentProgram (int) override                       {}
    const juce::String getProgramName (int) override            { return "Default"; }
    void changeProgramName (int, const juce::String&) override  {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    using FilterPtr = std::unique_ptr<flat::Filter>;

    static juce::AudioProcessorValueTreeState::ParameterLayout makeParameters();
    void parameterChanged (const juce::String&, float) override;                // may be the audio thread
    void handleAsyncUpdate() override;
    void run() override;
    void changed()                                              { ++wanted; ++changes; notify(); }

    flat::Settings readSettings() const;
    void replaceEq (std::shared_ptr<flat::LoadedEq>);
    void keepImport();
    FilterPtr makeFilter (const Snapshot&, double rate);        // null if it can't be played
    bool playingNow() const;
    juce::ValueTree saveState();
    void loadState (juce::ValueTree);

    // Everything here is behind stateLock, which the audio thread never touches.
    juce::CriticalSection stateLock, buildLock;
    flat::EqPtr eq;
    int importTargetIndex = 0;
    flat::EqPtr keptImport;
    int keptTargetIndex = 0;
    bool mix = false, legacy = false, estimateBass = true;      // estimateBass: old projects only
    struct { float amount = -1, aim = 0, trebleStrength = 100, guess = 0; } beforeMix;     // amount -1: Mix didn't touch it
    std::atomic<int> auditioned { -1 };

    std::atomic<uint32_t> changes { 1 }, wanted { 1 }, built { 0 };
    std::atomic<double> rate { 0 };
    std::atomic<int> reportedLatency { 0 };

    // Behind buildLock.
    Snapshot lastBuilt;
    bool hasBuilt = false;
    flat::Phase phaseInUse = flat::Phase::lowDelay;

    // What each filter did to the level, for the window. The audio thread only names the one it plays.
    juce::CriticalSection infoLock;
    std::vector<flat::GainInfo> infos;
    std::atomic<uint32_t> newestId { 0 }, appliedId { 0 };
    std::atomic<int> appliedLatency { 0 };
    std::atomic<bool> phasePending { false }, unusable { false }, playing { false }, settled { true };
    std::atomic<uint32_t> lastBlockTime { 0 };
    std::atomic<int> pathNow { (int) Path::monitor };

    // The hand-over between the builder and the audio thread: one filter going in,
    // used ones coming back to be deleted.
    std::atomic<flat::Filter*> incoming { nullptr };
    juce::AbstractFifo usedFifo { 16 };
    flat::Filter* used[16] = {};
    void clearUsed();

    // Audio thread only.
    flat::Convolver convolver;
    flat::Filter* active[2] = {};
    int current = 0;
    float fade = 0, fadeStep = 0, dip = 1;                      // dip: a short gap for changing the delay
    /** A switch that takes 20 ms, so it doesn't click. */
    struct Ramp
    {
        std::atomic<float>* source = nullptr;
        float value = 0;
        float goal() const                      { return source->load() > 0.5f ? 1.0f : 0.0f; }
        void snap()                             { value = goal(); }
        void run (float* to, int num, float goalNow, float step)
        {
            for (int i = 0; i < num; ++i)
                to[i] = value = goalNow > value ? juce::jmin (goalNow, value + step) : juce::jmax (goalNow, value - step);
        }
    };
    Ramp compareRamp, unityRamp, monoRamp, narrowRamp;
    void snapRamps()                            { for (auto* r : { &compareRamp, &unityRamp, &monoRamp, &narrowRamp }) r->snap(); }
    bool wasPlaying = false, wasRendering = false;
    void retire (int slot);
    std::vector<float> dry[2];
    int dryPos = 0;
    std::atomic<float>* exportOffValue = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlatCheckProcessor)
};