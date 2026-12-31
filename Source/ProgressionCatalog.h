#pragma once

#include "HarmonyAdvisor.h"

#include <array>
#include <span>
#include <string_view>
#include <vector>

namespace chording
{
// A way to change one chord of a well-known progression.
struct ProgressionVariation
{
    ChordResult original;
    ChordResult replacement;
    std::u8string_view effect;
};

// A well-known progression found at the end of what was played.
struct ProgressionMatch
{
    std::u8string_view name;
    // The progression in the current key: the played chords as played, then the rest.
    std::vector<ChordResult> chords;
    std::size_t repeatLength = 0; // Chords after this many are what usually follows it.
    std::size_t position = 0;     // Index of the last chord played.
    int next = -1;                // Index of the chord to play next, or -1 when it has ended.
    bool complete = false;        // Every chord of the progression has been played.
    bool altered = false;         // Played with one of the variations.
    std::size_t chordsSince = 0;  // Chords played after it, when the music has moved on.
    std::vector<ProgressionVariation> variations;

    [[nodiscard]] bool isValid() const noexcept { return ! name.empty(); }
};

class ProgressionCatalog
{
public:
    // Recognises a progression from its first three chords on. One that was completed
    // stays available for a few chords, so its name does not vanish at once.
    // Some progressions are the same loop from different starting points. Those go by
    // where the player began, or by the previous name once that is no longer known.
    [[nodiscard]] static ProgressionMatch find(std::span<const ChordResult> history, KeySignature key,
                                               std::u8string_view previous = {});
};
} // namespace chording
