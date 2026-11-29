#pragma once
#include <juce_core/juce_core.h>
#include <vector>

// One step on a 16th-note grid inside one 4/4 bar.
struct StepEvent { int step = 0; int len = 4; int vel = 90; float prob = 1.0f; int oct = 0; };

struct Pattern { juce::String name; std::vector<StepEvent> events; };

struct PartDef
{
    bool enabled = true;
    juce::String mode = "chord";   // chord | strum | arp | root
    int lo = 48, hi = 72;          // register (MIDI notes)
    float timingMs = 8.0f, velVar = 6.0f, strumMs = 0.0f, pushMs = 0.0f;
    std::vector<Pattern> patterns; // sorted by density at pick time
};

struct ProgressionDef
{
    juce::String name;
    juce::StringArray degrees;     // roman numerals relative to the MAJOR scale of the key
    float weight = 1.0f;
    float barsPerChord = 1.0f;
};

struct Style
{
    juce::String id, name;
    bool isUserStyle = false;
    int bpmMin = 90, bpmMax = 130, bpmDefault = 110;
    float swing = 0.0f;
    float pSeventh = 0.3f, pNinth = 0.1f, pSus = 0.05f;
    std::vector<ProgressionDef> progressions;
    PartDef keys, bass, guitar;
};

class StyleLibrary
{
public:
    StyleLibrary();
    int size() const { return (int) styles.size(); }
    const Style& get (int i) const { return styles[(size_t) juce::jlimit (0, size() - 1, i)]; }
    int findIndexById (const juce::String& id) const;
    juce::StringArray names() const;

    // External user styles directory: Documents/Tura/Styles
    static juce::File getUserStylesDirectory();

private:
    std::vector<Style> styles;
    void loadUserStyles();
    static bool parse (const juce::var& v, Style& out);
};
