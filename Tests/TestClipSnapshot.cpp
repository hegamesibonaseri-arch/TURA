#include "TestRunner.h"
#include "Engine/ClipSnapshot.h"
#include <atomic>
#include <thread>

namespace
{
// A clip whose contents are fully derived from its seed, so any torn read or
// use-after-free shows up as an inconsistent snapshot.
Clip makeClip (uint32_t seed)
{
    Clip c;
    c.seed = seed;
    c.lengthPpq = 16.0;
    c.styleName = "Snapshot";
    c.bpm = 120.0;

    const int noteCount = (int) (seed % 13u);
    for (int i = 0; i < noteCount; ++i)
        c.notes.push_back ({ i % 3, (int) (seed % 100u), (double) i, 1.0, 42 });

    c.chords.push_back ({ juce::String ((int) (seed % 100u)), 0.0, 16.0 });
    return c;
}

bool isIntact (const Clip& c)
{
    if (c.notes.size() != (size_t) (c.seed % 13u)) return false;
    if (c.chords.size() != 1) return false;
    if (c.chords.front().name != juce::String ((int) (c.seed % 100u))) return false;

    for (const auto& n : c.notes)
        if (n.vel != 42 || n.pitch != (int) (c.seed % 100u) || n.startPpq < 0.0 || n.startPpq >= 13.0)
            return false;

    return true;
}
} // namespace

TURA_TEST (clipSnapshot_isEmptyBeforeFirstPublish)
{
    ClipSnapshot snapshot;
    CHECK (snapshot.get() == nullptr);
}

TURA_TEST (clipSnapshot_returnsLatestPublishedClip)
{
    ClipSnapshot snapshot;
    snapshot.publish (makeClip (1));
    CHECK (snapshot.get() != nullptr);
    CHECK_EQ (snapshot.get()->seed, 1u);

    snapshot.publish (makeClip (9));
    CHECK_EQ (snapshot.get()->seed, 9u);
}

// The regression this class exists for: re-publishing must never invalidate a
// clip a reader is still holding, no matter how much faster the writer runs.
TURA_TEST (clipSnapshot_pinnedClipSurvivesLaterPublishes)
{
    ClipSnapshot snapshot;
    snapshot.publish (makeClip (3));
    const auto pinned = snapshot.get();
    CHECK (pinned != nullptr);

    for (uint32_t i = 0; i < 1000; ++i)
        snapshot.publish (makeClip (i));

    CHECK (isIntact (*pinned));
    CHECK_EQ (pinned->seed, 3u);
}

TURA_TEST (clipSnapshot_stressWriterAndReaderAgree)
{
    ClipSnapshot snapshot;
    snapshot.publish (makeClip (0));

    std::atomic<bool> stop { false };
    std::atomic<int> reads { 0 };
    std::atomic<int> corrupt { 0 };

    // Reader: behaves like the audio thread, pinning the clip for a "block".
    std::thread reader ([&]
    {
        while (! stop.load (std::memory_order_relaxed))
        {
            const auto clip = snapshot.get();
            if (clip == nullptr) continue;

            if (! isIntact (*clip))
                corrupt.fetch_add (1, std::memory_order_relaxed);

            reads.fetch_add (1, std::memory_order_relaxed);
        }
    });

    // Writer: behaves like the message thread after rapid parameter changes.
    for (uint32_t i = 1; i <= 20000; ++i)
        snapshot.publish (makeClip (i));

    stop.store (true, std::memory_order_relaxed);
    reader.join();

    CHECK_EQ (corrupt.load(), 0);
    CHECK (reads.load() > 0);
    CHECK (isIntact (*snapshot.get()));
}
