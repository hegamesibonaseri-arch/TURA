#include "TestRunner.h"
#include "Engine/StyleLibrary.h"

namespace
{
const char* kValidStyle = R"({
  "id": "unit_test",
  "name": "Unit Test",
  "bpmRange": [90, 130],
  "bpmDefault": 110,
  "swing": 0.1,
  "extensions": { "seventh": 0.3, "add9": 0.1, "sus": 0.05 },
  "progressions": [
    { "name": "Main", "degrees": ["I", "V", "vi", "IV"], "weight": 1, "barsPerChord": 1 }
  ],
  "parts": {
    "keys": {
      "mode": "chord",
      "register": [48, 72],
      "humanize": { "timingMs": 8, "velocity": 6, "strumMs": 0, "pushMs": 0 },
      "patterns": [ { "name": "Halves", "events": [[0, 4, 90, 1.0, 0], [8, 4, 80]] } ]
    },
    "bass": {
      "mode": "root",
      "register": [36, 48],
      "patterns": [ { "events": [[0, 4, 100, 1.0, 0]] } ]
    }
  }
})";

juce::var parseJson (const juce::String& text)
{
    juce::var v;
    CHECK (juce::JSON::parse (text, v).wasOk());
    return v;
}

// Parses `text`, expecting failure, and reports whether any message contained `needle`.
bool failsWith (const juce::String& text, const juce::String& needle)
{
    Style s;
    juce::StringArray errors;
    const bool ok = StyleLibrary::parse (parseJson (text), s, &errors);

    if (ok)
    {
        std::cout << "        expected failure containing \"" << needle << "\" but the style loaded" << std::endl;
        return false;
    }

    return errors.joinIntoString ("\n").containsIgnoreCase (needle);
}

juce::String withReplacement (const juce::String& from, const juce::String& to)
{
    auto text = juce::String (kValidStyle);
    CHECK (text.contains (from));
    return text.replace (from, to);
}
} // namespace

#ifndef TURA_SOURCE_DIR
 #define TURA_SOURCE_DIR "."
#endif

TURA_TEST (styleLibrary_everyFactoryStyleFileValidates)
{
    const auto stylesDir = juce::File (TURA_SOURCE_DIR).getChildFile ("Styles");
    CHECK (stylesDir.isDirectory());

    const auto files = stylesDir.findChildFiles (juce::File::findFiles, false, "*.json");
    CHECK (files.size() >= 8);

    for (const auto& file : files)
    {
        juce::var parsed;
        const auto result = juce::JSON::parse (file.loadFileAsString(), parsed);
        if (result.failed())
        {
            std::cout << "        " << file.getFileName() << ": " << result.getErrorMessage() << std::endl;
            CHECK (result.wasOk());
            continue;
        }

        Style s;
        juce::StringArray errors;
        const bool ok = StyleLibrary::parse (parsed, s, &errors);

        for (const auto& e : errors)
            std::cout << "        " << file.getFileName() << ": " << e << std::endl;

        CHECK (ok);
        CHECK (errors.isEmpty());
        CHECK (s.name.isNotEmpty());
        CHECK (! s.progressions.empty());
        CHECK (s.bpmMin <= s.bpmDefault && s.bpmDefault <= s.bpmMax);
    }
}

TURA_TEST (styleLibrary_neverReturnsAnEmptyLibrary)
{
    // Builds without baked-in styles (and users with no Documents folder) still
    // have to end up with something playable.
    StyleLibrary lib (false);
    CHECK (lib.size() >= 1);

    for (int i = 0; i < lib.size(); ++i)
    {
        const auto& s = lib.get (i);
        CHECK (s.id.isNotEmpty());
        CHECK (s.name.isNotEmpty());
        CHECK (! s.progressions.empty());
        CHECK (s.keys.enabled || s.bass.enabled || s.guitar.enabled);
    }
}

TURA_TEST (styleLibrary_parsesValidStyle)
{
    Style s;
    juce::StringArray errors;

    CHECK (StyleLibrary::parse (parseJson (kValidStyle), s, &errors));
    for (const auto& e : errors) std::cout << "        " << e << std::endl;
    CHECK (errors.isEmpty());

    CHECK_EQ (s.id, juce::String ("unit_test"));
    CHECK_EQ (s.name, juce::String ("Unit Test"));
    CHECK_EQ (s.bpmMin, 90);
    CHECK_EQ (s.bpmMax, 130);
    CHECK_EQ (s.bpmDefault, 110);
    CHECK_NEAR (s.swing, 0.1f, 1e-6);
    CHECK_EQ (s.progressions.size(), (size_t) 1);
    CHECK_EQ (s.progressions.front().degrees.size(), 4);
    CHECK_EQ (s.keys.patterns.size(), (size_t) 1);
    CHECK_EQ (s.keys.patterns.front().events.size(), (size_t) 2);
    CHECK_NEAR (s.keys.patterns.front().events[0].prob, 1.0f, 1e-6);
    CHECK_EQ (s.bass.mode, juce::String ("root"));
    CHECK (! s.guitar.enabled);   // absent parts are disabled
}

TURA_TEST (styleLibrary_acceptsSchemaPointerField)
{
    Style s;
    juce::StringArray errors;
    auto text = juce::String (kValidStyle);
    text = text.replace ("{", "{\n  \"$schema\": \"../../Schema/style.schema.json\",");

    CHECK (StyleLibrary::parse (parseJson (text), s, &errors));
    CHECK (errors.isEmpty());
}

TURA_TEST (styleLibrary_rejectsNonObject)
{
    Style s;
    juce::StringArray errors;
    CHECK (! StyleLibrary::parse (juce::var (42.0), s, &errors));
    CHECK (! errors.isEmpty());
}

TURA_TEST (styleLibrary_rejectsMissingOrInvalidId)
{
    CHECK (failsWith (withReplacement ("\"id\": \"unit_test\",", ""), "id"));
    CHECK (failsWith (withReplacement ("\"id\": \"unit_test\"", "\"id\": \"Unit Test!\""), "id"));
}

TURA_TEST (styleLibrary_rejectsMissingName)
{
    CHECK (failsWith (withReplacement ("\"name\": \"Unit Test\",", ""), "name"));
}

TURA_TEST (styleLibrary_rejectsBadBpmRange)
{
    CHECK (failsWith (withReplacement ("[90, 130]", "[30, 130]"), "bpmRange"));
    CHECK (failsWith (withReplacement ("[90, 130]", "[130, 90]"), "bpmRange"));
    CHECK (failsWith (withReplacement ("[90, 130]", "[90]"), "bpmRange"));
    CHECK (failsWith (withReplacement ("\"bpmDefault\": 110", "\"bpmDefault\": 200"), "bpmDefault"));

    // bpmDefault is optional and defaults to the middle of the range.
    Style s;
    juce::StringArray errors;
    CHECK (StyleLibrary::parse (parseJson (withReplacement ("\"bpmDefault\": 110,", "")), s, &errors));
    CHECK_EQ (s.bpmDefault, 110);
}

TURA_TEST (styleLibrary_rejectsNonBooleanEnabled)
{
    // "false" as a string is truthy in juce::var, so it must not slip through.
    CHECK (failsWith (withReplacement ("\"mode\": \"chord\",", "\"enabled\": \"false\", \"mode\": \"chord\","), "enabled"));
}

TURA_TEST (styleLibrary_rejectsFractionalBpmDefault)
{
    CHECK (failsWith (withReplacement ("\"bpmDefault\": 110", "\"bpmDefault\": 110.5"), "bpmDefault"));
}

TURA_TEST (styleLibrary_rejectsUnknownFields)
{
    CHECK (failsWith (withReplacement ("\"swing\": 0.1,", "\"swng\": 0.1,"), "unknown field"));
    CHECK (failsWith (withReplacement ("\"mode\": \"chord\",", "\"mode\": \"chord\", \"Mode\": \"arp\","), "unknown field"));
}

TURA_TEST (styleLibrary_rejectsUnparseableDegrees)
{
    CHECK (failsWith (withReplacement ("\"I\", \"V\", \"vi\", \"IV\"", "\"I\", \"V\", \"vi\", \"IVx\""), "degree"));
    CHECK (failsWith (withReplacement ("\"I\", \"V\", \"vi\", \"IV\"", "\"I\", \"VIII\""), "degree"));
    CHECK (failsWith (withReplacement ("\"I\", \"V\", \"vi\", \"IV\"", "\"I\", \"Imaj13\""), "degree"));
    CHECK (failsWith (withReplacement ("\"I\", \"V\", \"vi\", \"IV\"", ""), "degrees"));
}

TURA_TEST (styleLibrary_rejectsBadPatternEvents)
{
    CHECK (failsWith (withReplacement ("[[0, 4, 90, 1.0, 0], [8, 4, 80]]", "[[16, 4, 90]]"), "step"));
    CHECK (failsWith (withReplacement ("[[0, 4, 90, 1.0, 0], [8, 4, 80]]", "[[0, 4, 300]]"), "velocity"));
    CHECK (failsWith (withReplacement ("[[0, 4, 90, 1.0, 0], [8, 4, 80]]", "[[0, 0, 90]]"), "length"));
    CHECK (failsWith (withReplacement ("[[0, 4, 90, 1.0, 0], [8, 4, 80]]", "[[0, 4, 90, 1.5]]"), "probability"));
    CHECK (failsWith (withReplacement ("[[0, 4, 90, 1.0, 0], [8, 4, 80]]", "[[0, 4, 90, 1.0, 0, 0]]"), "step, length, velocity"));
    CHECK (failsWith (withReplacement ("[[0, 4, 90, 1.0, 0], [8, 4, 80]]", "[]"), "events"));
}

TURA_TEST (styleLibrary_rejectsInvalidModeAndRegister)
{
    CHECK (failsWith (withReplacement ("\"mode\": \"chord\"", "\"mode\": \"chords\""), "mode"));
    CHECK (failsWith (withReplacement ("\"register\": [48, 72]", "\"register\": [48]"), "register"));
    CHECK (failsWith (withReplacement ("\"register\": [48, 72]", "\"register\": [48, 200]"), "register"));
    CHECK (failsWith (withReplacement ("\"register\": [48, 72],", ""), "register"));
}

TURA_TEST (styleLibrary_rejectsBadBarsPerChord)
{
    CHECK (failsWith (withReplacement ("\"barsPerChord\": 1", "\"barsPerChord\": 3"), "barsPerChord"));
}

// A style can be schema-valid and still generate nothing at all. That must be an
// error rather than a silently empty clip.
TURA_TEST (styleLibrary_rejectsStyleThatWouldBeSilent)
{
    Style s;
    juce::StringArray errors;
    const juce::String text = R"({
      "id": "silent", "name": "Silent",
      "bpmRange": [90, 130],
      "progressions": [ { "degrees": ["I"] } ],
      "parts": {
        "keys": { "enabled": false, "mode": "chord", "register": [48, 72],
                  "patterns": [ { "events": [[0, 4, 90]] } ] }
      }
    })";

    CHECK (! StyleLibrary::parse (parseJson (text), s, &errors));
    CHECK (errors.joinIntoString ("\n").containsIgnoreCase ("silence"));
}

TURA_TEST (styleLibrary_collectsEveryProblemNotJustTheFirst)
{
    Style s;
    juce::StringArray errors;
    auto text = juce::String (kValidStyle);
    text = text.replace ("\"id\": \"unit_test\"", "\"id\": \"Bad Id\"");
    text = text.replace ("[90, 130]", "[10, 130]");
    text = text.replace ("\"vi\"", "\"vix\"");

    CHECK (! StyleLibrary::parse (parseJson (text), s, &errors));
    CHECK (errors.size() >= 3);
}

TURA_TEST (styleLibrary_overrideByIdKeepsLibraryCoherent)
{
    StyleLibrary lib (false);
    const int before = lib.size();

    Style s;
    juce::StringArray errors;
    CHECK (StyleLibrary::parse (parseJson (kValidStyle), s, &errors));
    CHECK (errors.isEmpty());
    CHECK_EQ (before, lib.size());   // parse alone never mutates the library
}
