#pragma once

#include "HarmonyAdvisor.h"

#include <span>
#include <vector>

namespace chording
{
struct MelodyNote
{
    int note = 0;          // MIDI number.
    double startMs = 0.0;
    double lengthMs = 0.0; // Zero while the key is held.
};

// Collects a single line of notes until it is cleared. A long pause is time to think rather
// than part of the melody, so the line carries on as if it had not happened.
class MelodyPhrase
{
public:
    static constexpr double longPauseMs = 2000.0;
    static constexpr std::size_t maximumNotes = 128;
    static constexpr int maximumChords = 8;

    void noteOn(int note, double timeMs);
    void release(double timeMs) noexcept;
    void clear() noexcept;
    [[nodiscard]] const std::vector<MelodyNote>& notes() const noexcept { return notes_; }

    // The key the melody suggests. Short phrases fit several keys, so the key of
    // the music around it, if known, settles close calls.
    [[nodiscard]] static KeySignature estimateKey(std::span<const MelodyNote> notes,
                                                  const KeySignature* surrounding = nullptr) noexcept;
    // Splits the phrase into parts of similar length that begin on a note. With a
    // chord count of zero, one part is about as long as a bar at a medium tempo.
    // There are never more parts than notes.
    [[nodiscard]] static std::vector<MelodySegment> split(std::span<const MelodyNote> notes, int chordCount);

private:
    std::vector<MelodyNote> notes_;
    bool held_ = false;
    double skippedMs_ = 0.0; // Long pauses left out so far.
};
} // namespace chording
