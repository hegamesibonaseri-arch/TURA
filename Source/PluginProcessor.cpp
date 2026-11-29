#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

static const char* kGenParamIds[]  = { "style", "key", "bars", "energy", "complexity", "looseness", "swing" };
static const char* kMuteParamIds[] = { "muteKeys", "muteBass", "muteGuitar" };

TuraProcessor::TuraProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto* id : kGenParamIds) apvts.addParameterListener (id, this);
    regenerate (false);
}

TuraProcessor::~TuraProcessor()
{
    cancelPendingUpdate();
    for (auto* id : kGenParamIds) apvts.removeParameterListener (id, this);
}

juce::AudioProcessorValueTreeState::ParameterLayout TuraProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "style", 1 }, "Style", styles.names(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key",
           StringArray { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "bars", 1 }, "Bars", StringArray { "2","4","8","16" }, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "energy", 1 },     "Energy",     NormalisableRange<float> (0.f, 1.f), 0.5f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "complexity", 1 }, "Complexity", NormalisableRange<float> (0.f, 1.f), 0.4f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "looseness", 1 },  "Looseness",  NormalisableRange<float> (0.f, 1.f), 0.5f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "swing", 1 },      "Swing",      NormalisableRange<float> (0.f, 1.f), 0.0f));

    l.add (std::make_unique<AudioParameterBool> (ParameterID { "muteKeys", 1 },   "Mute Keys",   false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "muteBass", 1 },   "Mute Bass",   false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "muteGuitar", 1 }, "Mute Guitar", false));
    return l;
}

void TuraProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr > 0.0 ? sr : 44100.0;
    wasPlaying = false;
    lastPlayedVersion = -1;
    lastBlockEndPpq = -1.0;
    playheadPpq.store (-1.0, std::memory_order_relaxed);
    for (auto& ch : activeNotes) ch.fill (false);
}

void TuraProcessor::releaseResources()
{
    wasPlaying = false;
    playheadPpq.store (-1.0, std::memory_order_relaxed);
    for (auto& ch : activeNotes) ch.fill (false);
}

bool TuraProcessor::isPartMuted (int part) const
{
    if (part < 0 || part > 2) return false;
    return apvts.getRawParameterValue (kMuteParamIds[part])->load() > 0.5f;
}

void TuraProcessor::parameterChanged (const juce::String&, float)
{
    triggerAsyncUpdate();
}

void TuraProcessor::handleAsyncUpdate()
{
    regenerate (false);
}

void TuraProcessor::publishClip (Clip&& next)
{
    clipSlots[(size_t) writeSlot] = std::move (next);
    activeSlot.store (writeSlot, std::memory_order_release);
    writeSlot = (writeSlot + 1) % 3;
    clipVersion.fetch_add (1, std::memory_order_release);
}

void TuraProcessor::regenerate (bool newSeed)
{
    if (newSeed)
        seed.store ((uint32_t) juce::Random::getSystemRandom().nextInt(), std::memory_order_relaxed);

    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    const auto& style = styles.get ((int) raw ("style"));
    GenParams gp;
    gp.key        = (int) raw ("key");
    gp.bars       = 2 << juce::jlimit (0, 3, (int) raw ("bars"));   // 2,4,8,16
    gp.energy     = raw ("energy");
    gp.complexity = raw ("complexity");
    gp.looseness  = raw ("looseness");
    gp.swing      = raw ("swing");
    gp.seed       = seed.load (std::memory_order_relaxed);
    gp.bpm        = hostBpm.load (std::memory_order_relaxed) > 0.0
                        ? hostBpm.load (std::memory_order_relaxed)
                        : (double) style.bpmDefault;

    publishClip (generate (style, gp));
}

Clip TuraProcessor::getClipCopy() const
{
    const int idx = activeSlot.load (std::memory_order_acquire);
    return clipSlots[(size_t) idx];
}

void TuraProcessor::flushPartNotes (int part, juce::MidiBuffer& midi, int samplePos)
{
    for (int pitch = 0; pitch < 128; ++pitch)
    {
        if (activeNotes[(size_t) part][(size_t) pitch])
        {
            midi.addEvent (juce::MidiMessage::noteOff (part + 1, pitch), samplePos);
            activeNotes[(size_t) part][(size_t) pitch] = false;
        }
    }
}

void TuraProcessor::flushActiveNotes (juce::MidiBuffer& midi, int samplePos)
{
    for (int part = 0; part < 3; ++part)
        flushPartNotes (part, midi, samplePos);
}

void TuraProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    midi.clear();

    auto* ph = getPlayHead();
    if (ph == nullptr) { playheadPpq.store (-1.0, std::memory_order_relaxed); return; }
    const auto pos = ph->getPosition();
    if (! pos.hasValue()) { playheadPpq.store (-1.0, std::memory_order_relaxed); return; }

    if (auto b = pos->getBpm())
        if (*b > 0.0) hostBpm.store (*b, std::memory_order_relaxed);

    const bool playing = pos->getIsPlaying();
    if (! playing)
    {
        if (wasPlaying)
        {
            flushActiveNotes (midi, 0);
            for (int ch = 1; ch <= 3; ++ch)
                midi.addEvent (juce::MidiMessage::allNotesOff (ch), 0);
        }
        wasPlaying = false;
        lastBlockEndPpq = -1.0;
        playheadPpq.store (-1.0, std::memory_order_relaxed);
        return;
    }

    const auto ppq = pos->getPpqPosition();
    if (! ppq.hasValue()) return;

    const int ver = clipVersion.load (std::memory_order_acquire);
    const Clip& activeClip = clipSlots[(size_t) activeSlot.load (std::memory_order_acquire)];
    if (activeClip.lengthPpq <= 0.0) return;

    const double bpm = hostBpm.load (std::memory_order_relaxed) > 0.0 ? hostBpm.load (std::memory_order_relaxed) : 120.0;
    const int n = buffer.getNumSamples();
    if (n <= 0) return;

    const double blockStart = *ppq;
    const double blockLen = (double) n / sampleRate * bpm / 60.0;
    if (blockLen <= 0.0) return;
    const double blockEnd = blockStart + blockLen;

    const double L = activeClip.lengthPpq;
    double wrappedPpq = std::fmod (blockStart, L);
    if (wrappedPpq < 0.0) wrappedPpq += L;
    playheadPpq.store (wrappedPpq, std::memory_order_relaxed);

    // Flush active notes if playback just started, timeline jumped, or the clip changed mid-playback.
    const bool jumped = (lastBlockEndPpq >= 0.0 && std::abs (blockStart - lastBlockEndPpq) > 1e-3);
    if (! wasPlaying || jumped || ver != lastPlayedVersion)
        flushActiveNotes (midi, 0);

    bool muted[3] = { isPartMuted (0), isPartMuted (1), isPartMuted (2) };
    for (int p = 0; p < 3; ++p)
        if (muted[p]) flushPartNotes (p, midi, 0);

    wasPlaying = true;
    lastPlayedVersion = ver;
    lastBlockEndPpq = blockEnd;

    const double loopBase = std::floor (blockStart / L) * L;

    auto sampleFor = [&] (double t)
    {
        return juce::jlimit (0, n - 1, (int) std::llround ((t - blockStart) / blockLen * (double) n));
    };

    for (const auto& note : activeClip.notes)
    {
        const int part = juce::jlimit (0, 2, note.part);
        if (muted[part]) continue;

        const int pitch = juce::jlimit (0, 127, note.pitch);
        const int ch = part + 1;

        for (int rep = -1; rep <= 1; ++rep)
        {
            const double on  = loopBase + rep * L + note.startPpq;
            const double off = on + note.lenPpq;

            if (off >= blockStart && off < blockEnd)
            {
                const int sp = sampleFor (off);
                midi.addEvent (juce::MidiMessage::noteOff (ch, pitch), sp);
                activeNotes[(size_t) part][(size_t) pitch] = false;
            }

            if (on >= blockStart && on < blockEnd)
            {
                const int sp = sampleFor (on);
                if (activeNotes[(size_t) part][(size_t) pitch])
                    midi.addEvent (juce::MidiMessage::noteOff (ch, pitch), sp);

                midi.addEvent (juce::MidiMessage::noteOn (ch, pitch, (juce::uint8) juce::jlimit (1, 127, note.vel)), sp);
                activeNotes[(size_t) part][(size_t) pitch] = true;
            }
        }
    }
}

juce::File TuraProcessor::writeMidiFile (const juce::File& targetFile) const
{
    const auto c = getClipCopy();
    if (c.notes.empty()) return {};

    constexpr int ppqn = 960;
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppqn);

    juce::MidiMessageSequence tempo;
    tempo.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::llround (60000000.0 / std::max (20.0, c.bpm))), 0);
    mf.addTrack (tempo);

    static const char* partNames[] = { "Keys", "Bass", "Guitar" };
    for (int part = 0; part < 3; ++part)
    {
        if (isPartMuted (part)) continue;

        juce::MidiMessageSequence seq;
        bool any = false;
        for (const auto& n : c.notes)
        {
            if (n.part == part)
            {
                any = true;
                const double onTick  = std::max (0.0, n.startPpq * ppqn);
                const double offTick = std::max (onTick + 1.0, (n.startPpq + n.lenPpq) * ppqn);
                seq.addEvent (juce::MidiMessage::noteOn (part + 1, juce::jlimit (0, 127, n.pitch), (juce::uint8) juce::jlimit (1, 127, n.vel)), onTick);
                seq.addEvent (juce::MidiMessage::noteOff (part + 1, juce::jlimit (0, 127, n.pitch)), offTick);
            }
        }
        if (any)
        {
            seq.addEvent (juce::MidiMessage::textMetaEvent (3, partNames[part]), 0);
            seq.updateMatchedPairs();
            mf.addTrack (seq);
        }
    }

    targetFile.deleteFile();
    if (auto stream = std::unique_ptr<juce::FileOutputStream> (targetFile.createOutputStream()))
        mf.writeTo (*stream);
    return targetFile;
}

juce::File TuraProcessor::exportMidiToTemp() const
{
    const auto c = getClipCopy();
    if (c.notes.empty()) return {};

    const auto cleanStyle = c.styleName.removeCharacters (" /\\:*?\"<>|");
    const auto fileName = "Tura_" + cleanStyle + "_" + juce::String::toHexString ((int) c.seed) + ".mid";
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (fileName);
    return writeMidiFile (file);
}

void TuraProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("seed", (int) seed.load (std::memory_order_relaxed), nullptr);
    const int idx = (int) apvts.getRawParameterValue ("style")->load();
    state.setProperty ("styleId", styles.get (idx).id, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void TuraProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            seed.store ((uint32_t) (int) state.getProperty ("seed", 12345), std::memory_order_relaxed);
            const auto savedStyleId = state.getProperty ("styleId", "").toString();
            apvts.replaceState (state);

            if (savedStyleId.isNotEmpty())
            {
                const int foundIdx = styles.findIndexById (savedStyleId);
                if (foundIdx >= 0)
                    if (auto* p = apvts.getParameter ("style"))
                        p->setValueNotifyingHost (p->convertTo0to1 ((float) foundIdx));
            }
            regenerate (false);
        }
    }
}

juce::AudioProcessorEditor* TuraProcessor::createEditor() { return new TuraEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TuraProcessor(); }
