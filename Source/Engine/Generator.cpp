#include "Generator.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace
{
const char* kNoteNames[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
const int   kMajor[7]      = { 0, 2, 4, 5, 7, 9, 11 };

struct Slot  { Chord chord; double start = 0, len = 4; };

bool isKnownSuffix (const juce::String& suffix)
{
    static const char* const known[] = { "", "m7", "7", "maj7", "maj9", "9", "add9",
                                         "7sus4", "sus4", "sus2", "dim", "aug" };
    for (auto* k : known)
        if (suffix == k) return true;
    return false;
}

int fitPitchToRegister (int pitch, int lo, int hi)
{
    const int minNote = std::min (lo, hi);
    const int maxNote = std::max (lo, hi);
    while (pitch < minNote && pitch + 12 <= maxNote) pitch += 12;
    while (pitch > maxNote && pitch - 12 >= minNote) pitch -= 12;
    return juce::jlimit (0, 127, pitch);
}

std::vector<int> voiceChord (const Chord& c, int lo, int hi, double prevAvg)
{
    int root = c.rootPc;
    while (root < lo) root += 12;

    std::vector<int> cur;
    cur.reserve (c.iv.size());
    for (int iv : c.iv) cur.push_back (root + iv);

    const double target = prevAvg > 0.0 ? prevAvg : (lo + hi) * 0.5;
    std::vector<int> best = cur;
    double bestD = 1e9;

    for (size_t r = 0; r < cur.size(); ++r)
    {
        double avg = 0.0;
        for (int p : cur) avg += p;
        avg /= (double) cur.size();
        const double d = std::abs (avg - target);
        if (d < bestD)
        {
            bestD = d;
            best = cur;
        }
        cur.front() += 12;
        std::sort (cur.begin(), cur.end());
    }

    for (int& p : best)
        p = fitPitchToRegister (p, lo, hi);
    std::sort (best.begin(), best.end());
    return best;
}

int rootInRegister (const Chord& c, int lo, int hi)
{
    int root = c.rootPc;
    while (root < lo) root += 12;
    return fitPitchToRegister (root, lo, hi);
}
} // namespace

// Roman numeral relative to the MAJOR scale of the key.
// Case = quality (I major, i minor). Prefix b/# = accidental.
// Suffix is restricted to the list documented in Generator.h; anything else is
// rejected here so a typo in a style file surfaces as a load error instead of
// silently turning into a plain triad.
bool parseNumeral (const juce::String& s, Chord& c, int key)
{
    int i = 0, acc = 0;
    while (i < s.length() && (s[i] == 'b' || s[i] == '#'))
    {
        acc += (s[i] == 'b') ? -1 : 1;
        ++i;
    }

    int j = i;
    while (j < s.length() && juce::String ("IViv").containsChar (s[j])) ++j;

    const auto num = s.substring (i, j);
    const auto suffix = s.substring (j);
    if (num.isEmpty() || ! isKnownSuffix (suffix)) return false;

    static const char* up[7] = { "I","II","III","IV","V","VI","VII" };
    int deg = -1;
    for (int d = 0; d < 7; ++d)
        if (num.toUpperCase() == up[d]) deg = d;
    if (deg < 0) return false;

    const bool minor = juce::CharacterFunctions::isLowerCase (num[0]);
    c.rootPc = (((key + kMajor[deg] + acc) % 12) + 12) % 12;
    c.iv = minor ? std::vector<int> { 0, 3, 7 } : std::vector<int> { 0, 4, 7 };
    c.name = juce::String (kNoteNames[c.rootPc]) + (minor ? "m" : "");
    c.plain = true;

    if      (suffix == "m7")    { c.iv = { 0, 3, 7, 10 };     c.name = juce::String (kNoteNames[c.rootPc]) + "m7";    c.plain = false; }
    else if (suffix == "7")     { c.iv.push_back (10);        c.name += "7";     c.plain = false; }
    else if (suffix == "maj7")  { c.iv.push_back (11);        c.name += "maj7";  c.plain = false; }
    else if (suffix == "maj9")  { c.iv.push_back (11); c.iv.push_back (14); c.name += "maj9"; c.plain = false; }
    else if (suffix == "9")     { c.iv.push_back (10); c.iv.push_back (14); c.name += "9";    c.plain = false; }
    else if (suffix == "add9")  { c.iv.push_back (14);        c.name += "add9";  c.plain = false; }
    else if (suffix == "7sus4") { c.iv = { 0, 5, 7, 10 };     c.name += "7sus4"; c.plain = false; }
    else if (suffix == "sus4")  { c.iv[1] = 5;                c.name += "sus4";  c.plain = false; }
    else if (suffix == "sus2")  { c.iv[1] = 2;                c.name += "sus2";  c.plain = false; }
    else if (suffix == "dim")   { c.iv = { 0, 3, 6 };         c.name = juce::String (kNoteNames[c.rootPc]) + "dim";   c.plain = false; }
    else if (suffix == "aug")   { c.iv = { 0, 4, 8 };         c.name = juce::String (kNoteNames[c.rootPc]) + "aug";   c.plain = false; }
    return true;
}

Clip generate (const Style& st, const GenParams& gp)
{
    Clip clip;
    clip.styleName = st.name;
    clip.bpm = gp.bpm;
    clip.lengthPpq = gp.bars * 4.0;
    clip.seed = gp.seed;
    if (st.progressions.empty()) return clip;

    std::mt19937 rng (gp.seed);
    auto uni   = [&] { return std::uniform_real_distribution<double> (0.0, 1.0) (rng); };
    auto gauss = [&] { return std::normal_distribution<double> (0.0, 1.0) (rng); };

    // 1. weighted progression pick
    double total = 0.0;
    for (const auto& p : st.progressions) total += std::max (0.001f, p.weight);
    double r = uni() * total;
    const ProgressionDef* prog = &st.progressions.back();
    for (const auto& p : st.progressions)
    {
        r -= std::max (0.001f, p.weight);
        if (r <= 0.0) { prog = &p; break; }
    }

    // 2. chord timeline
    const double chordLen = std::max (0.25f, prog->barsPerChord) * 4.0;
    const double k = 0.3 + 1.4 * gp.complexity;
    std::vector<Slot> slots;
    double t = 0.0;
    int idx = 0, guard = 0;

    while (t < clip.lengthPpq - 1e-6 && guard++ < 256)
    {
        Chord c;
        if (! parseNumeral (prog->degrees[idx++ % prog->degrees.size()], c, gp.key)) continue;

        if (c.plain)
        {
            const bool minor = c.iv[1] == 3;
            const int rel = ((c.rootPc - gp.key) % 12 + 12) % 12;
            if (uni() < st.pSeventh * k)
            {
                const bool maj7 = ! minor && (rel == 0 || rel == 5);
                c.iv.push_back (maj7 ? 11 : 10);
                c.name += maj7 ? "maj7" : "7";
            }
            else if (uni() < st.pNinth * k) { c.iv.push_back (14); c.name += "add9"; }
            else if (uni() < st.pSus * k)   { c.iv[1] = 5;        c.name += "sus4"; }
        }

        Slot s;
        s.chord = c;
        s.start = t;
        s.len = std::min (chordLen, clip.lengthPpq - t);
        slots.push_back (s);
        clip.chords.push_back ({ c.name, s.start, s.len });
        t += chordLen;
    }
    if (slots.empty()) return clip;

    auto slotIndexAt = [&] (double ppq) -> size_t
    {
        for (size_t i = 0; i < slots.size(); ++i)
            if (ppq < slots[i].start + slots[i].len - 1e-9) return i;
        return slots.size() - 1;
    };

    const double msToPpq = gp.bpm / 60000.0;
    const double swing = juce::jlimit (0.0, 1.0, (double) st.swing + (double) gp.swing);

    // 3. parts
    auto renderPart = [&] (const PartDef& pd, int partId)
    {
        if (! pd.enabled || pd.patterns.empty()) return;

        std::vector<const Pattern*> sorted;
        sorted.reserve (pd.patterns.size());
        for (const auto& p : pd.patterns) sorted.push_back (&p);
        std::sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b) { return a->events.size() < b->events.size(); });
        const int n = (int) sorted.size();
        const int pi = (int) std::lround (gp.energy * (n - 1) + (uni() - 0.5));
        const Pattern& pat = *sorted[(size_t) juce::jlimit (0, n - 1, pi)];

        std::vector<std::vector<int>> voicings;
        voicings.reserve (slots.size());
        double prevAvg = -1.0;
        for (const auto& s : slots)
        {
            auto v = voiceChord (s.chord, pd.lo, pd.hi, prevAvg);
            double avg = 0.0;
            for (int p : v) avg += p;
            prevAvg = avg / (double) v.size();
            voicings.push_back (std::move (v));
        }

        int fired = 0;
        for (int bar = 0; bar < gp.bars; ++bar)
        {
            for (const auto& ev : pat.events)
            {
                if (uni() > ev.prob) continue;

                double base = bar * 4.0 + ev.step * 0.25;
                if (ev.step % 2 == 1) base += swing * (1.0 / 12.0);

                const double jitter = (gauss() * pd.timingMs + pd.pushMs) * gp.looseness * msToPpq;
                const double start = std::max (0.0, base + jitter);
                if (start >= clip.lengthPpq) continue;

                const double rawLen = ev.len * 0.25 * (1.0 - 0.1 * gp.looseness * uni());
                const double len = std::max (0.03125, std::min (rawLen, clip.lengthPpq - start));
                const double velScale = 0.75 + 0.35 * gp.energy;
                auto makeVel = [&]
                {
                    return juce::jlimit (1, 127, (int) std::lround ((ev.vel + gauss() * pd.velVar * gp.looseness) * velScale));
                };

                const size_t si = slotIndexAt (base);
                const auto& voicing = voicings[si];

                if (pd.mode == "root")
                {
                    const int pitch = fitPitchToRegister (rootInRegister (slots[si].chord, pd.lo, pd.hi) + 12 * ev.oct, pd.lo, pd.hi);
                    clip.notes.push_back ({ partId, pitch, start, len, makeVel() });
                }
                else if (pd.mode == "arp")
                {
                    const int m = (int) voicing.size();
                    const int cycle = std::max (1, 2 * (m - 1));
                    const int q = fired % cycle;
                    const int ix = (m == 1) ? 0 : (q < m ? q : cycle - q);
                    const int pitch = fitPitchToRegister (voicing[(size_t) ix] + 12 * ev.oct, pd.lo, pd.hi);
                    clip.notes.push_back ({ partId, pitch, start, len, makeVel() });
                }
                else // chord | strum
                {
                    const bool down = (pd.mode == "strum") ? (fired % 2 == 0) : true;
                    for (size_t i = 0; i < voicing.size(); ++i)
                    {
                        const size_t o = down ? i : voicing.size() - 1 - i;
                        const double sp = (double) i * pd.strumMs * msToPpq;
                        if (start + sp >= clip.lengthPpq) continue;
                        const int pitch = fitPitchToRegister (voicing[o] + 12 * ev.oct, pd.lo, pd.hi);
                        const double noteLen = std::max (0.03125, std::min (len, clip.lengthPpq - (start + sp)));
                        clip.notes.push_back ({ partId, pitch, start + sp, noteLen, makeVel() });
                    }
                }
                ++fired;
            }
        }
    };

    renderPart (st.keys,   PartKeys);
    renderPart (st.bass,   PartBass);
    renderPart (st.guitar, PartGuitar);

    std::sort (clip.notes.begin(), clip.notes.end(),
               [] (const Note& a, const Note& b) { return a.startPpq < b.startPpq; });
    return clip;
}
