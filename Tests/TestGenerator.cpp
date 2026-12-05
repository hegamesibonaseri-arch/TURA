#include "TestRunner.h"
#include "Engine/Generator.h"
#include <cmath>

namespace
{
Style makeTestStyle()
{
    Style s;
    s.id = "unit_test";
    s.name = "Unit Test";
    s.bpmMin = 90;
    s.bpmMax = 130;
    s.bpmDefault = 110;
    s.swing = 0.0f;
    s.pSeventh = 0.0f;   // keep the chord extension paths out of the structural checks
    s.pNinth = 0.0f;
    s.pSus = 0.0f;

    ProgressionDef main;
    main.name = "Main";
    main.degrees = { "I", "V", "vi", "IV" };
    main.barsPerChord = 1.0f;
    s.progressions.push_back (main);

    s.keys.mode = "chord";
    s.keys.lo = 48;
    s.keys.hi = 72;
    s.keys.timingMs = 8.0f;
    s.keys.velVar = 6.0f;
    Pattern keysPat;
    keysPat.name = "Halves";
    keysPat.events = { { 0, 4, 90, 1.0f, 0 }, { 8, 4, 80, 1.0f, 0 } };
    s.keys.patterns.push_back (keysPat);

    s.bass.mode = "root";
    s.bass.lo = 36;
    s.bass.hi = 48;
    Pattern bassPat;
    bassPat.events = { { 0, 4, 100, 1.0f, 0 }, { 8, 4, 100, 1.0f, 0 } };
    s.bass.patterns.push_back (bassPat);

    s.guitar.enabled = false;
    return s;
}

GenParams makeParams (uint32_t seed)
{
    GenParams gp;
    gp.key = 0;
    gp.bars = 4;
    gp.energy = 0.5f;
    gp.complexity = 0.4f;
    gp.looseness = 0.5f;
    gp.swing = 0.0f;
    gp.seed = seed;
    gp.bpm = 120.0;
    return gp;
}

bool sameClip (const Clip& a, const Clip& b)
{
    if (a.notes.size() != b.notes.size() || a.chords.size() != b.chords.size()) return false;
    if (std::abs (a.lengthPpq - b.lengthPpq) > 1e-12) return false;
    if (std::abs (a.bpm - b.bpm) > 1e-12) return false;
    if (a.seed != b.seed || a.styleName != b.styleName) return false;

    for (size_t i = 0; i < a.notes.size(); ++i)
    {
        const auto& x = a.notes[i];
        const auto& y = b.notes[i];
        if (x.part != y.part || x.pitch != y.pitch || x.vel != y.vel) return false;
        if (std::abs (x.startPpq - y.startPpq) > 1e-12) return false;
        if (std::abs (x.lenPpq - y.lenPpq) > 1e-12) return false;
    }

    for (size_t i = 0; i < a.chords.size(); ++i)
        if (a.chords[i].name != b.chords[i].name
            || std::abs (a.chords[i].startPpq - b.chords[i].startPpq) > 1e-9)
            return false;

    return true;
}
} // namespace

TURA_TEST (generator_sameSeedGivesIdenticalClip)
{
    const auto style = makeTestStyle();

    for (uint32_t seed : { 1u, 42u, 12345u, 0xdeadbeefu })
    {
        const auto a = generate (style, makeParams (seed));
        const auto b = generate (style, makeParams (seed));
        CHECK (sameClip (a, b));
        CHECK (! a.notes.empty());
    }
}

TURA_TEST (generator_differentSeedsGiveDifferentClips)
{
    const auto style = makeTestStyle();
    int differences = 0;

    for (uint32_t seed = 1; seed <= 8; ++seed)
        if (! sameClip (generate (style, makeParams (seed)),
                        generate (style, makeParams (seed + 1))))
            ++differences;

    CHECK_EQ (differences, 8);
}

TURA_TEST (generator_clipStructureIsValid)
{
    const auto style = makeTestStyle();

    for (int bars : { 2, 4, 8, 16 })
    {
        for (int key = 0; key < 12; key += 5)
        {
            auto gp = makeParams (7);
            gp.bars = bars;
            gp.key = key;

            const auto clip = generate (style, gp);

            CHECK_NEAR (clip.lengthPpq, bars * 4.0, 1e-9);
            CHECK_EQ (clip.seed, gp.seed);
            CHECK_NEAR (clip.bpm, gp.bpm, 1e-9);
            CHECK (! clip.notes.empty());
            CHECK (! clip.chords.empty());

            double previousStart = -1.0;
            for (const auto& n : clip.notes)
            {
                CHECK (n.pitch >= 0 && n.pitch <= 127);
                CHECK (n.vel >= 1 && n.vel <= 127);
                CHECK (n.part >= 0 && n.part <= 2);
                CHECK (n.startPpq >= 0.0 && n.startPpq < clip.lengthPpq);
                CHECK (n.lenPpq > 0.0);
                CHECK (n.startPpq + n.lenPpq <= clip.lengthPpq + 1e-9);
                CHECK (n.startPpq >= previousStart);          // sorted for the audio thread
                previousStart = n.startPpq;
            }
        }
    }
}

TURA_TEST (generator_chordTimelineCoversTheWholeClip)
{
    const auto style = makeTestStyle();
    auto gp = makeParams (3);
    gp.bars = 8;

    const auto clip = generate (style, gp);

    double expectedStart = 0.0;
    for (const auto& chord : clip.chords)
    {
        CHECK_NEAR (chord.startPpq, expectedStart, 1e-9);
        CHECK (chord.lenPpq > 0.0);
        CHECK (chord.name.isNotEmpty());
        expectedStart += chord.lenPpq;
    }

    CHECK_NEAR (expectedStart, clip.lengthPpq, 1e-9);
}

TURA_TEST (generator_respectsEventProbability)
{
    Style style = makeTestStyle();
    style.keys.patterns.clear();

    Pattern sparse;
    sparse.events = { { 0, 4, 90, 0.4f, 0 } };
    style.keys.patterns.push_back (sparse);
    style.bass.enabled = false;

    // One event per bar, and each chord event writes three notes.
    double fired = 0.0, chances = 0.0;
    for (uint32_t seed = 100; seed < 140; ++seed)
    {
        auto gp = makeParams (seed);
        gp.looseness = 0.0f;
        const auto clip = generate (style, gp);
        CHECK_EQ (clip.notes.size() % 3, (size_t) 0);
        fired += (double) clip.notes.size() / 3.0;
        chances += (double) gp.bars;
    }

    const double rate = fired / chances;
    CHECK (rate > 0.28 && rate < 0.52);
}

TURA_TEST (generator_disabledPartIsSilent)
{
    auto style = makeTestStyle();
    style.bass.enabled = false;

    const auto clip = generate (style, makeParams (5));

    for (const auto& n : clip.notes)
        CHECK (n.part != PartBass);
}

TURA_TEST (generator_zeroLoosenessSnapsToSixteenthGrid)
{
    auto style = makeTestStyle();
    style.swing = 0.0f;

    auto gp = makeParams (11);
    gp.looseness = 0.0f;
    gp.swing = 0.0f;

    const auto clip = generate (style, gp);
    CHECK (! clip.notes.empty());

    for (const auto& n : clip.notes)
    {
        const double sixteenths = n.startPpq * 4.0;
        CHECK_NEAR (sixteenths, std::round (sixteenths), 1e-6);
    }
}

TURA_TEST (generator_emptyProgressionProducesEmptyClip)
{
    Style style = makeTestStyle();
    style.progressions.clear();

    const auto clip = generate (style, makeParams (1));
    CHECK (clip.notes.empty());
    CHECK (clip.chords.empty());
}
