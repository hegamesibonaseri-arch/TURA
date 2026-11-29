#include "StyleLibrary.h"
#include "StyleData.h"
#include <algorithm>
#include <cmath>

namespace
{
bool isValidMode (const juce::String& mode)
{
    return mode == "chord" || mode == "strum" || mode == "arp" || mode == "root";
}

float snapBarsPerChord (float raw)
{
    static constexpr float allowed[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
    float best = 1.0f;
    float bestDiff = 1e9f;
    for (float candidate : allowed)
    {
        const float diff = std::abs (raw - candidate);
        if (diff < bestDiff)
        {
            bestDiff = diff;
            best = candidate;
        }
    }
    return best;
}

PartDef parsePart (const juce::var& v)
{
    PartDef p;
    if (! v.isObject())
    {
        p.enabled = false;
        return p;
    }

    p.enabled = (bool) v.getProperty ("enabled", true);
    const auto mode = v.getProperty ("mode", "chord").toString();
    p.mode = isValidMode (mode) ? mode : "chord";

    if (auto* reg = v.getProperty ("register", juce::var()).getArray(); reg != nullptr && reg->size() == 2)
    {
        const int a = juce::jlimit (0, 127, (int) (*reg)[0]);
        const int b = juce::jlimit (0, 127, (int) (*reg)[1]);
        p.lo = std::min (a, b);
        p.hi = std::max (a, b);
    }

    const auto h = v.getProperty ("humanize", juce::var());
    if (h.isObject())
    {
        p.timingMs = std::max (0.0f, (float) (double) h.getProperty ("timingMs", 8.0));
        p.velVar   = std::max (0.0f, (float) (double) h.getProperty ("velocity", 6.0));
        p.strumMs  = std::max (0.0f, (float) (double) h.getProperty ("strumMs", 0.0));
        p.pushMs   = (float) (double) h.getProperty ("pushMs", 0.0);
    }

    if (auto* pats = v.getProperty ("patterns", juce::var()).getArray())
    {
        for (const auto& pv : *pats)
        {
            if (! pv.isObject()) continue;
            Pattern pat;
            pat.name = pv.getProperty ("name", "").toString();
            if (auto* evs = pv.getProperty ("events", juce::var()).getArray())
            {
                for (const auto& e : *evs)
                {
                    if (auto* a = e.getArray(); a != nullptr && a->size() >= 3)
                    {
                        StepEvent se;
                        se.step = juce::jlimit (0, 15, (int) (*a)[0]);
                        se.len  = juce::jlimit (1, 64, (int) (*a)[1]);
                        se.vel  = juce::jlimit (1, 127, (int) (*a)[2]);
                        if (a->size() > 3) se.prob = juce::jlimit (0.0f, 1.0f, (float) (double) (*a)[3]);
                        if (a->size() > 4) se.oct  = juce::jlimit (-4, 4, (int) (*a)[4]);
                        pat.events.push_back (se);
                    }
                }
            }
            if (! pat.events.empty())
                p.patterns.push_back (std::move (pat));
        }
    }

    if (p.patterns.empty())
        p.enabled = false;

    return p;
}
} // namespace

juce::File StyleLibrary::getUserStylesDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("Tura")
               .getChildFile ("Styles");
}

bool StyleLibrary::parse (const juce::var& v, Style& s)
{
    if (! v.isObject()) return false;
    s.id   = v.getProperty ("id", "").toString().trim();
    s.name = v.getProperty ("name", s.id).toString().trim();
    if (s.id.isEmpty()) return false;

    if (auto* r = v.getProperty ("bpmRange", juce::var()).getArray(); r != nullptr && r->size() == 2)
    {
        const int a = juce::jlimit (40, 220, (int) (*r)[0]);
        const int b = juce::jlimit (40, 220, (int) (*r)[1]);
        s.bpmMin = std::min (a, b);
        s.bpmMax = std::max (a, b);
    }
    s.bpmDefault = juce::jlimit (s.bpmMin, s.bpmMax, (int) v.getProperty ("bpmDefault", (s.bpmMin + s.bpmMax) / 2));
    s.swing      = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("swing", 0.0));

    const auto ext = v.getProperty ("extensions", juce::var());
    if (ext.isObject())
    {
        s.pSeventh = juce::jlimit (0.0f, 1.0f, (float) (double) ext.getProperty ("seventh", 0.3));
        s.pNinth   = juce::jlimit (0.0f, 1.0f, (float) (double) ext.getProperty ("add9", 0.1));
        s.pSus     = juce::jlimit (0.0f, 1.0f, (float) (double) ext.getProperty ("sus", 0.05));
    }

    if (auto* progs = v.getProperty ("progressions", juce::var()).getArray())
    {
        for (const auto& pv : *progs)
        {
            if (! pv.isObject()) continue;
            ProgressionDef pd;
            pd.name = pv.getProperty ("name", "").toString();
            pd.weight = std::max (0.001f, (float) (double) pv.getProperty ("weight", 1.0));
            pd.barsPerChord = snapBarsPerChord ((float) (double) pv.getProperty ("barsPerChord", 1.0));
            if (auto* d = pv.getProperty ("degrees", juce::var()).getArray())
                for (const auto& x : *d)
                {
                    const auto deg = x.toString().trim();
                    if (deg.isNotEmpty()) pd.degrees.add (deg);
                }
            if (pd.degrees.size() > 0)
                s.progressions.push_back (std::move (pd));
        }
    }

    const auto parts = v.getProperty ("parts", juce::var());
    if (! parts.isObject()) return false;

    s.keys   = parsePart (parts.getProperty ("keys", juce::var()));
    s.bass   = parsePart (parts.getProperty ("bass", juce::var()));
    s.guitar = parsePart (parts.getProperty ("guitar", juce::var()));
    return ! s.progressions.empty();
}

void StyleLibrary::loadUserStyles()
{
    const auto userDir = getUserStylesDirectory();
    if (! userDir.exists())
        (void) userDir.createDirectory();

    if (! userDir.isDirectory())
        return;

    const auto jsonFiles = userDir.findChildFiles (juce::File::findFiles, false, "*.json");
    for (const auto& file : jsonFiles)
    {
        juce::var parsed;
        const auto result = juce::JSON::parse (file.loadFileAsString(), parsed);
        if (result.failed())
        {
            DBG ("StyleLibrary user JSON parse error in " << file.getFileName() << ": " << result.getErrorMessage());
            continue;
        }

        Style s;
        if (! parse (parsed, s))
        {
            DBG ("StyleLibrary user schema validation failed for " << file.getFileName());
            continue;
        }

        s.isUserStyle = true;
        const int existingIdx = findIndexById (s.id);
        if (existingIdx >= 0)
            styles[(size_t) existingIdx] = std::move (s);   // override built-in style with same id
        else
            styles.push_back (std::move (s));
    }
}

StyleLibrary::StyleLibrary()
{
    // 1. Load baked-in factory styles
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
                DBG ("StyleLibrary JSON parse error in " << resName << ": " << result.getErrorMessage());
                continue;
            }

            Style s;
            if (parse (parsed, s))
                styles.push_back (std::move (s));
            else
                DBG ("StyleLibrary schema validation failed for " << resName);
        }
    }

    // 2. Load custom user styles from Documents/Tura/Styles (can add new styles or override by id)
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
