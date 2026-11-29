#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "Engine/StyleLibrary.h"
#include "Engine/Generator.h"

class TuraProcessor : public juce::AudioProcessor,
                      private juce::AudioProcessorValueTreeState::Listener,
                      private juce::AsyncUpdater
{
public:
    TuraProcessor();
    ~TuraProcessor() override;

    void prepareToPlay (double sr, int) override;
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
    juce::File writeMidiFile (const juce::File& targetFile) const;
    juce::File exportMidiToTemp() const;
    Clip getClipCopy() const;
    int getClipVersion() const { return clipVersion.load (std::memory_order_acquire); }
    double getPlayheadPpq() const { return playheadPpq.load (std::memory_order_relaxed); }
    bool isPartMuted (int part) const;

    StyleLibrary styles;                       // must be declared before apvts
    juce::AudioProcessorValueTreeState apvts;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override;
    void publishClip (Clip&& next);
    void flushPartNotes (int part, juce::MidiBuffer& midi, int samplePos);
    void flushActiveNotes (juce::MidiBuffer& midi, int samplePos);

    // Triple-slot non-blocking clip handoff between message thread and audio thread
    std::array<Clip, 3> clipSlots;
    std::atomic<int> activeSlot { 0 };
    int writeSlot = 1;

    std::atomic<int> clipVersion { 0 };
    std::atomic<uint32_t> seed { 12345 };
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<double> playheadPpq { -1.0 };
    double sampleRate = 44100.0;

    // Audio-thread-only playback tracking (no locks)
    bool wasPlaying = false;
    int lastPlayedVersion = -1;
    double lastBlockEndPpq = -1.0;
    std::array<std::array<bool, 128>, 3> activeNotes {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TuraProcessor)
};
