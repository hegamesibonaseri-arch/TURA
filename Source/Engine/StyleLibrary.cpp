#include "StyleLibrary.h"
#include "Generator.h"

// The generated StyleData.h only exists in builds that bake Styles/*.json in
// (the plugin). The unit tests build the engine on its own, so they validate the
// JSON files straight from disk instead.
#if __has_include("StyleData.h")
 #include "StyleData.h"
 #define TURA_HAS_BAKED_STYLES 1
#else
 #define TURA_HAS_BAKED_STYLES 0
#endif
#include <algorithm>
#include <cmath>

namespace
{
// Guard against a runaway user file being pulled into memory.
constexpr juce::int64 kMaxStyleFileBytes = 1024 * 1024;

const juce::StringArray& rootKeys()
{
    static const juce::StringArray keys { "id", "name", "bpmRange", "bpmDefault", "swing",
                                          "extensions", "progressions", "parts" };
    return keys;
}

const juce::StringArray& partKeys()
{
    static const juce::StringArray keys { "enabled", "mode", "register", "humanize", "patterns" };
    return keys;
}

const juce::StringArray& humanizeKeys()
{
    static const juce::StringArray keys { "timingMs", "velocity", "strumMs", "pushMs" };
    return keys;
}

const juce::StringArray& extensionKeys()
{
    static const juce::StringArray keys { "seventh", "add9", "sus" };
    return keys;
}

const juce::StringArray& progressionKeys()
{
    static const juce::StringArray keys { "name", "degrees", "weight", "barsPerChord" };
    return keys;
}

bool isValidMode (const juce::String& mode)
{
    return mode == "chord" || mode == "strum" || mode == "arp" || mode == "root";
}

bool isNumber (const juce::var& v)      { return v.isDouble() || v.isInt() || v.isInt64(); }

bool isInteger (const juce::var& v)
{
    if (v.isInt() || v.isInt64()) return true;
    if (! v.isDouble()) return false;
    const double d = (double) v;
    return d == std::floor (d);
}

// Schema objects all declare "additionalProperties": false, so an unknown field
// is almost always a typo ("progresions") that would otherwise be ignored.
void checkKeys (const juce::var& v, const juce::StringArray& allowed,
                juce::StringArray& errors, const juce::String& path)
{
    auto* obj = v.getDynamicObject();
    if (obj == nullptr) return;

    for (const auto& prop : obj->getProperties())
    {
        const auto name = prop.name.toString();
        if (allowed.contains (name)) continue;
        // Allow documentation-only keys so people can keep a "$schema" pointer
        // or a comment in their own files without the style being rejected.
        if (name == "$schema" || name == "description" || name == "comment") continue;
        errors.add (path + ": unknown field '" + name + "'");
    }
}

void readNumber (const juce::var& v, const juce::String& path, double lo, double hi,
                 juce::StringArray& errors, bool allowMissing)
{
    if (v.isVoid() && allowMissing) return;
    if (! isNumber (v))
    {
        errors.add (path + ": expected a number");
        return;
    }

    const double d = (double) v;
    if (d < lo || d > hi)
        errors.add (path + ": " + juce::String (d) + " is outside the allowed range "
                    + juce::String (lo) + ".." + juce::String (hi));
}

void readIntArray2 (const juce::var& v, const juce::String& path, int lo, int hi,
                    int& a, int& b, juce::StringArray& errors)
{
    auto* arr = v.getArray();
    if (arr == nullptr || arr->size() != 2)
    {
        errors.add (path + ": expected an array of exactly two integers");
        return;
    }

    for (int i = 0; i < 2; ++i)
    {
        const auto& e = (*arr)[i];
        if (! isInteger (e))
        {
            errors.add (path + ": entries must be whole numbers");
            return;
        }
        const int n = (int) e;
        if (n < lo || n > hi)
        {
            errors.add (path + ": " + juce::String (n) + " is outside the allowed range "
                        + juce::String (lo) + ".." + juce::String (hi));
            return;
        }
    }

    a = (int) (*arr)[0];
    b = (int) (*arr)[1];
}

bool parsePart (const juce::var& v, const juce::String& path, PartDef& p, juce::StringArray& errors);

void parsePatterns (const juce::var& v, const juce::String& path, PartDef& p, juce::StringArray& errors)
{
    auto* pats = v.getArray();
    if (pats == nullptr || pats->isEmpty())
    {
        errors.add (path + ": needs at least one pattern");
        return;
    }

    int patternIndex = 0;
    for (const auto& pv : *pats)
    {
        const auto ppath = path + ".patterns[" + juce::String (patternIndex++) + "]";
        if (! pv.isObject())
        {
            errors.add (ppath + ": must be an object");
            continue;
        }

        checkKeys (pv, { "name", "events" }, errors, ppath);

        Pattern pat;
        pat.name = pv.getProperty ("name", "").toString();

        auto* evs = pv.getProperty ("events", juce::var()).getArray();
        if (evs == nullptr || evs->isEmpty())
        {
            errors.add (ppath + ": needs a non-empty 'events' array");
            continue;
        }

        int eventIndex = 0;
        for (const auto& e : *evs)
        {
            const auto epath = ppath + ".events[" + juce::String (eventIndex++) + "]";
            auto* a = e.getArray();
            if (a == nullptr || a->size() < 3 || a->size() > 5)
            {
                errors.add (epath + ": must be [step, length, velocity, probability?, octaveShift?]");
                continue;
            }

            bool ok = true;
            for (int i = 0; i < a->size() && i != 3; ++i)   // index 3 is the (fractional) probability
                if (! isInteger ((*a)[i])) { errors.add (epath + ": entries must be whole numbers except the probability"); ok = false; break; }
            if (! ok) continue;

            if (a->size() > 3 && ! isNumber ((*a)[3]))
            {
                errors.add (epath + ": probability must be a number between 0 and 1");
                continue;
            }

            const int step = (int) (*a)[0];
            const int len  = (int) (*a)[1];
            const int vel  = (int) (*a)[2];
            const double prob = a->size() > 3 ? (double) (*a)[3] : 1.0;
            const int oct  = a->size() > 4 ? (int) (*a)[4] : 0;

            if (step < 0 || step > 15)   { errors.add (epath + ": step must be 0..15 (16th notes in one bar), got " + juce::String (step)); ok = false; }
            if (len < 1)                 { errors.add (epath + ": length must be at least 1 sixteenth, got " + juce::String (len)); ok = false; }
            if (vel < 1 || vel > 127)    { errors.add (epath + ": velocity must be 1..127, got " + juce::String (vel)); ok = false; }
            if (prob < 0.0 || prob > 1.0){ errors.add (epath + ": probability must be 0..1, got " + juce::String (prob)); ok = false; }
            if (oct < -4 || oct > 4)     { errors.add (epath + ": octave shift must be -4..4, got " + juce::String (oct)); ok = false; }
            if (! ok) continue;

            StepEvent se;
            se.step = step;
            se.len  = len;
            se.vel  = vel;
            se.prob = (float) prob;
            se.oct  = oct;
            pat.events.push_back (se);
        }

        if (! pat.events.empty())
            p.patterns.push_back (std::move (pat));
    }
}

bool parsePart (const juce::var& v, const juce::String& path, PartDef& p, juce::StringArray& errors)
{
    if (! v.isObject())
    {
        errors.add (path + ": must be an object");
        return false;
    }

    checkKeys (v, partKeys(), errors, path);

    const auto enabled = v.getProperty ("enabled", juce::var());
    if (! enabled.isVoid() && ! enabled.isBool())
        errors.add (path + ".enabled: must be true or false");
    else
        p.enabled = enabled.isVoid() ? true : (bool) enabled;

    const auto mode = v.getProperty ("mode", juce::var()).toString();
    if (mode.isEmpty())
        errors.add (path + ": missing 'mode' (chord, strum, arp or root)");
    else if (! isValidMode (mode))
        errors.add (path + ": mode '" + mode + "' is not one of chord, strum, arp, root");
    else
        p.mode = mode;

    const auto reg = v.getProperty ("register", juce::var());
    if (reg.isVoid())
    {
        errors.add (path + ": missing 'register' (two MIDI note numbers)");
    }
    else
    {
        int a = p.lo, b = p.hi;
        readIntArray2 (reg, path + ".register", 0, 127, a, b, errors);
        p.lo = std::min (a, b);
        p.hi = std::max (a, b);
    }

    const auto h = v.getProperty ("humanize", juce::var());
    if (! h.isVoid())
    {
        if (! h.isObject())
        {
            errors.add (path + ".humanize: must be an object");
        }
        else
        {
            checkKeys (h, humanizeKeys(), errors, path + ".humanize");
            readNumber (h.getProperty ("timingMs", juce::var()), path + ".humanize.timingMs", 0.0, 1000.0, errors, true);
            readNumber (h.getProperty ("velocity", juce::var()), path + ".humanize.velocity", 0.0, 127.0, errors, true);
            readNumber (h.getProperty ("strumMs",  juce::var()), path + ".humanize.strumMs",  0.0, 1000.0, errors, true);
            readNumber (h.getProperty ("pushMs",   juce::var()), path + ".humanize.pushMs",  -1000.0, 1000.0, errors, true);

            if (h.hasProperty ("timingMs")) p.timingMs = std::max (0.0f, (float) (double) h.getProperty ("timingMs", 8.0));
            if (h.hasProperty ("velocity")) p.velVar   = std::max (0.0f, (float) (double) h.getProperty ("velocity", 6.0));
            if (h.hasProperty ("strumMs"))  p.strumMs  = std::max (0.0f, (float) (double) h.getProperty ("strumMs", 0.0));
            if (h.hasProperty ("pushMs"))   p.pushMs   = (float) (double) h.getProperty ("pushMs", 0.0);
        }
    }

    const auto pats = v.getProperty ("patterns", juce::var());
    if (pats.isVoid())
        errors.add (path + ": missing 'patterns'");
    else
        parsePatterns (pats, path, p, errors);

    // A disabled part does nothing, so an empty pattern list there is harmless.
    if (p.enabled && p.patterns.empty())
        errors.add (path + ": no usable drum/comping pattern — this part would be silent");

    return true;
}
} // namespace

juce::File StyleLibrary::getUserStylesDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("Tura")
               .getChildFile ("Styles");
}

void StyleLibrary::addLoadError (const juce::String& fileName, const juce::StringArray& problems)
{
    if (problems.isEmpty())
        loadErrors.add (fileName + ": could not be loaded");
    else
        for (const auto& p : problems)
            loadErrors.add (fileName + ": " + p);
}

bool StyleLibrary::parse (const juce::var& v, Style& s, juce::StringArray* errors)
{
    juce::StringArray localErrors;
    auto& errs = errors != nullptr ? *errors : localErrors;
    const int firstError = errs.size();

    if (! v.isObject())
    {
        errs.add ("top level must be a JSON object");
        return false;
    }

    checkKeys (v, rootKeys(), errs, "style");

    s.id = v.getProperty ("id", "").toString().trim();
    if (s.id.isEmpty())
        errs.add ("missing 'id'");
    else if (! s.id.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789_"))
        errs.add ("'id' may only contain a-z, 0-9 and _ (got '" + s.id + "')");

    s.name = v.getProperty ("name", juce::var()).toString().trim();
    if (s.name.isEmpty())
        errs.add ("missing 'name' (the text shown in the Style menu)");

    const auto bpmRange = v.getProperty ("bpmRange", juce::var());
    if (bpmRange.isVoid())
        errs.add ("missing 'bpmRange' (e.g. [90, 130])");
    else
    {
        int a = s.bpmMin, b = s.bpmMax;
        readIntArray2 (bpmRange, "bpmRange", 40, 220, a, b, errs);
        if (a > b) errs.add ("bpmRange: lower bound is above the upper bound");
        s.bpmMin = std::min (a, b);
        s.bpmMax = std::max (a, b);
    }

    const auto bpmDefault = v.getProperty ("bpmDefault", juce::var());
    if (! bpmDefault.isVoid())
    {
        readNumber (bpmDefault, "bpmDefault", 40.0, 220.0, errs, true);
        if (! isInteger (bpmDefault))
        {
            errs.add ("bpmDefault: must be a whole number of beats per minute");
        }
        else
        {
            const int bd = (int) bpmDefault;
            if (bd < s.bpmMin || bd > s.bpmMax)
                errs.add ("bpmDefault: " + juce::String (bd) + " is outside bpmRange ["
                          + juce::String (s.bpmMin) + ", " + juce::String (s.bpmMax) + "]");
            s.bpmDefault = bd;
        }
    }
    else
    {
        s.bpmDefault = (s.bpmMin + s.bpmMax) / 2;
    }

    const auto swing = v.getProperty ("swing", juce::var());
    if (! swing.isVoid())
    {
        readNumber (swing, "swing", 0.0, 1.0, errs, true);
        s.swing = juce::jlimit (0.0f, 1.0f, (float) (double) swing);
    }

    const auto ext = v.getProperty ("extensions", juce::var());
    if (! ext.isVoid())
    {
        if (! ext.isObject())
        {
            errs.add ("extensions: must be an object");
        }
        else
        {
            checkKeys (ext, extensionKeys(), errs, "extensions");
            readNumber (ext.getProperty ("seventh", juce::var()), "extensions.seventh", 0.0, 1.0, errs, true);
            readNumber (ext.getProperty ("add9",    juce::var()), "extensions.add9",    0.0, 1.0, errs, true);
            readNumber (ext.getProperty ("sus",     juce::var()), "extensions.sus",     0.0, 1.0, errs, true);

            if (ext.hasProperty ("seventh")) s.pSeventh = juce::jlimit (0.0f, 1.0f, (float) (double) ext.getProperty ("seventh", 0.3));
            if (ext.hasProperty ("add9"))    s.pNinth   = juce::jlimit (0.0f, 1.0f, (float) (double) ext.getProperty ("add9", 0.1));
            if (ext.hasProperty ("sus"))     s.pSus     = juce::jlimit (0.0f, 1.0f, (float) (double) ext.getProperty ("sus", 0.05));
        }
    }

    auto* progs = v.getProperty ("progressions", juce::var()).getArray();
    if (progs == nullptr || progs->isEmpty())
        errs.add ("missing 'progressions' (at least one progression is required)");

    if (progs != nullptr)
    {
        int progIndex = 0;
        for (const auto& pv : *progs)
        {
            const auto ppath = "progressions[" + juce::String (progIndex++) + "]";
            if (! pv.isObject())
            {
                errs.add (ppath + ": must be an object");
                continue;
            }

            checkKeys (pv, progressionKeys(), errs, ppath);

            ProgressionDef pd;
            pd.name = pv.getProperty ("name", "").toString();

            if (pv.hasProperty ("weight"))
            {
                const auto w = pv.getProperty ("weight", juce::var());
                if (! isNumber (w) || (double) w < 0.0)
                    errs.add (ppath + ".weight: must be a number >= 0");
                else
                    pd.weight = std::max (0.001f, (float) (double) w);
            }

            if (pv.hasProperty ("barsPerChord"))
            {
                const auto b = pv.getProperty ("barsPerChord", juce::var());
                const double allowed[] = { 0.25, 0.5, 1.0, 2.0, 4.0 };
                bool ok = false;
                if (isNumber (b))
                    for (double candidate : allowed)
                        if (std::abs ((double) b - candidate) < 1e-9) ok = true;

                if (! ok)
                    errs.add (ppath + ".barsPerChord: must be one of 0.25, 0.5, 1, 2, 4");
                else
                    pd.barsPerChord = (float) (double) b;
            }

            auto* degrees = pv.getProperty ("degrees", juce::var()).getArray();
            if (degrees == nullptr || degrees->isEmpty())
            {
                errs.add (ppath + ": needs a non-empty 'degrees' array");
            }
            else
            {
                for (const auto& x : *degrees)
                {
                    const auto deg = x.toString().trim();
                    Chord parsed;
                    if (deg.isEmpty())
                        errs.add (ppath + ": empty degree");
                    else if (! parseNumeral (deg, parsed, 0))
                        errs.add (ppath + ": degree '" + deg + "' is not a roman numeral the "
                                  "generator understands (try I, vi, V7, iv, bVImaj7, V7sus4 ...)");
                    else
                        pd.degrees.add (deg);
                }
            }

            if (! pd.degrees.isEmpty())
                s.progressions.push_back (std::move (pd));
        }
    }

    const auto parts = v.getProperty ("parts", juce::var());
    if (! parts.isObject())
    {
        errs.add ("missing 'parts' object (keys, bass and/or guitar)");
        return errs.size() == firstError;
    }

    checkKeys (parts, { "keys", "bass", "guitar" }, errs, "parts");

    // A part that is not mentioned is off, so its defaults never leak into the clip.
    s.keys.enabled = s.bass.enabled = s.guitar.enabled = false;

    if (parts.hasProperty ("keys"))   parsePart (parts.getProperty ("keys", juce::var()),   "parts.keys",   s.keys,   errs);
    if (parts.hasProperty ("bass"))   parsePart (parts.getProperty ("bass", juce::var()),   "parts.bass",   s.bass,   errs);
    if (parts.hasProperty ("guitar")) parsePart (parts.getProperty ("guitar", juce::var()), "parts.guitar", s.guitar, errs);

    const bool anyPlayable = (s.keys.enabled   && ! s.keys.patterns.empty())
                          || (s.bass.enabled   && ! s.bass.patterns.empty())
                          || (s.guitar.enabled && ! s.guitar.patterns.empty());
    if (! anyPlayable)
        errs.add ("no enabled part has a pattern — this style would generate silence");

    return errs.size() == firstError;
}

void StyleLibrary::writeLoadErrorLog() const
{
    const auto logFile = getUserStylesDirectory().getParentDirectory().getChildFile ("Tura-style-errors.log");

    if (loadErrors.isEmpty())
    {
        if (logFile.existsAsFile())
            logFile.deleteFile();
        return;
    }

    juce::String text = "Tura style load errors - " + juce::Time::getCurrentTime().toString (true, true) + "\n";
    text << "User style folder: " << getUserStylesDirectory().getFullPathName() << "\n\n";
    for (const auto& e : loadErrors)
        text << "  * " << e << "\n";

    logFile.replaceWithText (text);
}

void StyleLibrary::loadUserStyles()
{
    const auto userDir = getUserStylesDirectory();

    if (! userDir.isDirectory())
    {
        const auto created = userDir.createDirectory();
        if (created.failed())
        {
            loadErrors.add ("Could not create the user style folder: "
                            + userDir.getFullPathName() + " (" + created.getErrorMessage() + ")");
            return;
        }
    }

    auto jsonFiles = userDir.findChildFiles (juce::File::findFiles, false, "*.json");

    // Deterministic order: duplicate ids are resolved by "last file wins", so the
    // result must not depend on the order the filesystem happens to return.
    std::sort (jsonFiles.begin(), jsonFiles.end(),
               [] (const juce::File& a, const juce::File& b)
               { return a.getFileName().compareIgnoreCase (b.getFileName()) < 0; });

    for (const auto& file : jsonFiles)
    {
        const auto fileName = file.getFileName();

        if (file.getSize() > kMaxStyleFileBytes)
        {
            loadErrors.add (fileName + ": file is larger than 1 MB and was ignored");
            continue;
        }

        juce::var parsed;
        const auto result = juce::JSON::parse (file.loadFileAsString(), parsed);
        if (result.failed())
        {
            loadErrors.add (fileName + ": not valid JSON — " + result.getErrorMessage());
            continue;
        }

        Style s;
        juce::StringArray problems;
        if (! parse (parsed, s, &problems))
        {
            addLoadError (fileName, problems);
            continue;
        }

        s.isUserStyle = true;
        const int existingIdx = findIndexById (s.id);
        if (existingIdx >= 0)
            styles[(size_t) existingIdx] = std::move (s);   // override the factory style with the same id
        else
            styles.push_back (std::move (s));
    }

    writeLoadErrorLog();
}

StyleLibrary::StyleLibrary (bool includeUserStyles)
{
    // 1. Load baked-in factory styles
   #if TURA_HAS_BAKED_STYLES
    for (int i = 0; i < StyleData::namedResourceListSize; ++i)
    {
        int size = 0;
        const char* resName = StyleData::namedResourceList[i];
        if (auto* d = StyleData::getNamedResource (resName, size))
        {
            juce::var parsed;
            const auto result = juce::JSON::parse (juce::String::fromUTF8 (d, size), parsed);
            if (result.failed())
            {
                loadErrors.add (juce::String (resName) + ": not valid JSON — " + result.getErrorMessage());
                continue;
            }

            Style s;
            juce::StringArray problems;
            if (parse (parsed, s, &problems))
            {
                styles.push_back (std::move (s));
            }
            else
            {
                addLoadError (juce::String ("built-in ") + resName, problems);
            }
        }
    }
   #endif

    // 2. Load custom user styles from Documents/Tura/Styles (can add new styles or override by id)
    if (includeUserStyles)
        loadUserStyles();

    // 3. Fallback safety net
    if (styles.empty())
    {
        Style s;
        s.id = "fallback";
        s.name = "Fallback";
        ProgressionDef p;
        p.degrees = { "I", "V", "vi", "IV" };
        s.progressions.push_back (p);
        s.keys.enabled = true;
        Pattern pat;
        pat.events.push_back ({ 0, 16, 80, 1.0f, 0 });
        s.keys.patterns.push_back (pat);
        styles.push_back (std::move (s));
    }

    std::sort (styles.begin(), styles.end(),
               [] (const Style& a, const Style& b) { return a.name.compareIgnoreCase (b.name) < 0; });
}

int StyleLibrary::findIndexById (const juce::String& id) const
{
    for (int i = 0; i < (int) styles.size(); ++i)
        if (styles[(size_t) i].id == id)
            return i;
    return -1;
}

juce::StringArray StyleLibrary::names() const
{
    juce::StringArray n;
    for (const auto& s : styles) n.add (s.name);
    return n;
}
