#pragma once
#include "Generator.h"
#include <array>
#include <atomic>
#include <memory>
#include <utility>

/** Lock-free, single-writer / multi-reader handoff of an immutable Clip.

    The message thread builds a fresh Clip and publishes it; the audio thread
    pins whichever clip is current for the whole block. Because every published
    clip is immutable and reference counted, a clip can never be mutated or
    destroyed while a reader still holds it — no matter how fast the writer
    regenerates. (The previous implementation rotated three mutable Clip slots,
    so two quick regenerations could overwrite the clip the audio thread was
    still reading.)

    Publishing is message-thread only. Reading is safe from any thread.
*/
class ClipSnapshot
{
public:
    using Ptr = std::shared_ptr<const Clip>;

    /** Returns the clip that is current right now, or nullptr before the first publish. */
    Ptr get() const noexcept
    {
        return std::atomic_load_explicit (&current, std::memory_order_acquire);
    }

    /** Publishes `next`, which must not be touched by the caller afterwards. */
    void publish (Clip next)
    {
        auto snapshot = std::make_shared<const Clip> (std::move (next));

        // Keep a short history alive on the writer side. The reader holds at most
        // a couple of references at a time, so in practice it is never the one
        // dropping the last reference — and therefore never the one freeing.
        retained[(size_t) retainedInsert] = snapshot;
        retainedInsert = (retainedInsert + 1) % (int) retained.size();

        std::atomic_store_explicit (&current, std::move (snapshot), std::memory_order_release);
    }

private:
    mutable Ptr current;
    std::array<Ptr, 8> retained;
    int retainedInsert = 0;
};
