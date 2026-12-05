#pragma once
#include "StyleLibrary.h"
#include <vector>
#include <cstdint>

enum PartId { PartKeys = 0, PartBass = 1, PartGuitar = 2 };

struct Note      { int part = 0; int pitch = 60; double startPpq = 0, lenPpq = 1; int vel = 90; };
struct ChordInfo { juce::String name; double startPpq = 0, lenPpq = 4; };

/** A parsed chord: pitch classes as semitone offsets from the root. */
struct Chord
{
    int rootPc = 0;
    std::vector<int> iv { 0, 4, 7 };
    juce::String name;
    bool plain = true;   // true when the numeral carried no suffix
};

/** Parses a roman numeral relative to the MAJOR scale of `key`.
    Case sets the quality (I = major, i = minor), a leading b/# alters the root,
    and the optional suffix must be one of:
    m7, 7, maj7, maj9, 9, add9, 7sus4, sus4, sus2, dim, aug.
    Returns false for anything else, so callers (including the style loader)
    can report the offending numeral instead of silently playing a triad. */
bool parseNumeral (const juce::String& numeral, Chord& chord, int key);

struct Clip
{
    std::vector<Note> notes;
    std::vector<ChordInfo> chords;
    double lengthPpq = 0;
    double bpm = 120;
    juce::String styleName;
    uint32_t seed = 0;
};

struct GenParams
{
    int key = 0;                 // 0 = C ... 11 = B
    int bars = 4;
    float energy = 0.5f;         // picks denser patterns, louder velocities
    float complexity = 0.5f;     // chord extensions (7ths, add9, sus)
    float looseness = 0.5f;      // scales ALL humanisation
    float swing = 0.0f;          // extra swing on top of the style's own
    uint32_t seed = 1;
    double bpm = 120.0;
};

Clip generate (const Style& style, const GenParams& params);
