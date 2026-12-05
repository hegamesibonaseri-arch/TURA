#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include "Engine/StyleLibrary.h"
#include "Engine/Generator.h"
#include "Engine/ClipSnapshot.h"

class TuraProcessor : public juce::AudioProcessor,
                      private juce::AudioProcessorValueTreeState::Listener,
                      private juce::AsyncUpdater
{
public:
    TuraProcessor();
    ~TuraProcessor() override;

    void prepareToPlay (double sr, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Tura"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- used by the editor ---
    void regenerate (bool newSeed);
    bool canUndoSeed() const;
    bool canRedoSeed() const;
    void undoSeed();
    void redoSeed();

    void setInternalPlaying (bool shouldPlay);
    bool isInternalPlaying() const { return internalPlaying.load (std::memory_order_relaxed); }

    juce::File writeMidiFile (const juce::File& targetFile, int partFilter = -1) const;
    juce::File exportMidiToTemp (int partFilter = -1) const;
    Clip getClipCopy() const;
    int getClipVersion() const { return clipVersion.load (std::memory_order_acquire); }
    double getPlayheadPpq() const { return playheadPpq.load (std::memory_order_relaxed); }
    bool isPartMuted (int part) const;
    bool isPreviewSoundOn() const;
    juce::StringArray getStyleLoadErrors() const { return styles.getLoadErrorMessages(); }

    StyleLibrary styles;                       // must be declared before apvts
    juce::AudioProcessorValueTreeState apvts;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override;
    void publishClip (Clip&& next);
    void flushPartNotes (int part, juce::MidiBuffer& midi, int samplePos);
    void flushActiveNotes (juce::MidiBuffer& midi, int samplePos);

    // Atomic clip handoff between message thread and audio thread.
    // The audio thread pins the current clip for the whole block, so a newly
    // generated clip can never overwrite the one being read (see ClipSnapshot.h).
    using ClipPtr = ClipSnapshot::Ptr;
    ClipSnapshot clipSnapshot;

    // Seed history (message thread)
    std::vector<uint32_t> seedHistory;
    int seedHistoryIndex = -1;

    std::atomic<int> clipVersion { 0 };
    std::atomic<uint32_t> seed { 12345 };
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<double> playheadPpq { -1.0 };
    std::atomic<bool> internalPlaying { false };
    double internalPpq = 0.0;
    double sampleRate = 44100.0;

    // Built-in lightweight audition synth
    juce::Synthesiser previewSynth;

    // Audio-thread-only playback tracking (no locks)
    bool wasPlaying = false;
    ClipPtr lastLoadedClip;           // pinned for as long as it is the current clip
    int lastLoadedVersion = -1;
    int lastPlayedVersion = -1;
    double lastBlockEndPpq = -1.0;
    std::array<std::array<bool, 128>, 3> activeNotes {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TuraProcessor)
};
