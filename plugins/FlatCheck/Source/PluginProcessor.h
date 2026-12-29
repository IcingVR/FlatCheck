#pragma once

#include "EqImport.h"
#include "Filters.h"
#include "Prefs.h"
#include <juce_audio_processors/juce_audio_processors.h>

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
    /** Answers to "What was this EQ aimed at?" The first one is "I don't know". */
    static juce::StringArray importTargetNames();
    int importTarget() const;
    void setImportTarget (int);
    /** The last import that something else replaced, so it can always come back. Null if there is none. */
    flat::EqPtr replacedImport() const          { const juce::ScopedLock sl (stateLock); return keptImport; }
    void bringBackImport();

    /** The optional Mix version of the headphone's EQ. Changes no other setting. */
    void setMix (bool);
    void setEstimateBass (bool);
    void resetEverything();
    void rememberSetup();

    struct Snapshot
    {
        flat::EqPtr eq;
        flat::Settings settings;
        double match = 0;                       // turns Mix down if it would be louder, 0 or below
        bool bypassed = false;
    };
    Snapshot snapshot();
    flat::EqPtr currentEq() const               { const juce::ScopedLock sl (stateLock); return eq; }
    uint32_t changeCount() const                { return wanted.load(); }

    float param (const char* id) const          { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const char* id, float value);

    /** Loudest output sample since the last call. */
    float takeOutputPeak()                      { return outputPeak.exchange (0.0f); }

    /** Finishes any pending filter now, for tests and offline rendering. */
    void buildNow();
    std::atomic<int> filtersBuilt { 0 };

    //==== The host's side
    void prepareToPlay (double, int) override;
    void releaseResources() override            {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override  { return apvts.getParameter ("bypass"); }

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
    void parameterChanged (const juce::String&, float) override { ++wanted; }   // may be the audio thread
    void handleAsyncUpdate() override;
    void run() override;
    void changed()                                              { ++wanted; notify(); }

    flat::Settings readSettings() const;
    void replaceEq (std::shared_ptr<flat::LoadedEq>);
    void keepImport();
    FilterPtr makeFilter (const Snapshot&, double rate) const;
    juce::ValueTree saveState();
    void loadState (juce::ValueTree);

    // Everything here is behind stateLock, which the audio thread never touches.
    juce::CriticalSection stateLock, buildLock;
    flat::EqPtr eq;
    int importTargetIndex = 0;
    flat::EqPtr keptImport;
    int keptTargetIndex = 0;
    bool mix = false, estimateBass = true;

    std::atomic<uint32_t> wanted { 1 }, built { 0 };
    std::atomic<double> rate { 0 };
    std::atomic<int> newestLatency { 0 }, reportedLatency { 0 };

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
    float fade = 0, fadeStep = 0, bypassMix = 0;
    std::vector<float> dry[2];
    int dryPos = 0;
    std::atomic<float> outputPeak { 0 };
    std::atomic<float>* bypassValue = nullptr;
    std::atomic<float>* exportOffValue = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlatCheckProcessor)
};