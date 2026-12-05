#include "TestRunner.h"
#include "Engine/Generator.h"

TURA_TEST (parseNumeral_basicTriads)
{
    Chord c;

    CHECK (parseNumeral ("I", c, 0));
    CHECK_EQ (c.rootPc, 0);
    CHECK (c.iv == std::vector<int> { 0, 4, 7 });
    CHECK_EQ (c.name, juce::String ("C"));
    CHECK (c.plain);

    CHECK (parseNumeral ("i", c, 0));
    CHECK_EQ (c.rootPc, 0);
    CHECK (c.iv == std::vector<int> { 0, 3, 7 });
    CHECK_EQ (c.name, juce::String ("Cm"));

    CHECK (parseNumeral ("vi", c, 0));
    CHECK_EQ (c.rootPc, 9);
    CHECK_EQ (c.name, juce::String ("Am"));

    CHECK (parseNumeral ("V", c, 0));
    CHECK_EQ (c.rootPc, 7);
    CHECK_EQ (c.name, juce::String ("G"));
}

TURA_TEST (parseNumeral_transposesWithKey)
{
    Chord c;

    // Key = D (2 semitones up from C).
    CHECK (parseNumeral ("I", c, 2));
    CHECK_EQ (c.rootPc, 2);

    CHECK (parseNumeral ("vi", c, 9));   // key A
    CHECK_EQ (c.rootPc, 6);              // F#m

    CHECK (parseNumeral ("V", c, 11));   // key B -> F#
    CHECK_EQ (c.rootPc, 6);
}

TURA_TEST (parseNumeral_accidentals)
{
    Chord c;

    CHECK (parseNumeral ("bVII", c, 0));
    CHECK_EQ (c.rootPc, 10);

    CHECK (parseNumeral ("#iv", c, 2));
    CHECK_EQ (c.rootPc, 8);
    CHECK_EQ (c.name, juce::String ("G#m"));

    CHECK (parseNumeral ("bbIII", c, 0));   // double flat wraps backwards
    CHECK_EQ (c.rootPc, 2);

    CHECK (parseNumeral ("#I", c, 0));
    CHECK_EQ (c.rootPc, 1);
}

TURA_TEST (parseNumeral_suffixQuality)
{
    Chord c;

    CHECK (parseNumeral ("V7", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 4, 7, 10 }));
    CHECK_EQ (c.name, juce::String ("G7"));
    CHECK (! c.plain);

    CHECK (parseNumeral ("IVmaj7", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 4, 7, 11 }));
    CHECK_EQ (c.name, juce::String ("Fmaj7"));

    // A minor seventh chord written without an explicit "m" in the suffix.
    CHECK (parseNumeral ("iv9", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 3, 7, 10, 14 }));
    CHECK_EQ (c.name, juce::String ("Fm9"));

    CHECK (parseNumeral ("iv7", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 3, 7, 10 }));
    CHECK_EQ (c.name, juce::String ("Fm7"));

    CHECK (parseNumeral ("V7sus4", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 5, 7, 10 }));
    CHECK_EQ (c.name, juce::String ("G7sus4"));

    CHECK (parseNumeral ("Isus2", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 2, 7 }));

    CHECK (parseNumeral ("Isus4", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 5, 7 }));

    CHECK (parseNumeral ("vii", c, 0));
    CHECK (parseNumeral ("viidim", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 3, 6 }));
    CHECK_EQ (c.name, juce::String ("Bdim"));

    CHECK (parseNumeral ("Iaug", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 4, 8 }));
    CHECK_EQ (c.name, juce::String ("Caug"));

    CHECK (parseNumeral ("Iadd9", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 4, 7, 14 }));

    CHECK (parseNumeral ("Imaj9", c, 0));
    CHECK (c.iv == (std::vector<int> { 0, 4, 7, 11, 14 }));
}

TURA_TEST (parseNumeral_acceptsEveryDocumentedSuffix)
{
    const juce::StringArray suffixes { "", "m7", "7", "maj7", "maj9", "9", "add9",
                                       "7sus4", "sus4", "sus2", "dim", "aug" };

    for (const auto& suffix : suffixes)
    {
        for (const auto& numeral : { juce::String ("I"), juce::String ("i") })
        {
            Chord c;
            const auto text = numeral + suffix;
            CHECK (parseNumeral (text, c, 0));
            CHECK (c.iv.size() >= 3);
            CHECK_EQ (c.iv.front(), 0);
        }
    }
}

TURA_TEST (parseNumeral_rejectsUnknownInput)
{
    for (const auto* text : { "", "H", "VIII", "IIII", "Imaj13", "i7b5", "b", "#",
                              "I ", "Im7 ", "Ix", "Vm11", "Iadd11", "Imaj7#11", "4", "V/V" })
    {
        Chord c;
        CHECK (! parseNumeral (juce::String (text), c, 0));
    }
}
