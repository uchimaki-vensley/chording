#pragma once

#include "HarmonyAdvisor.h"

#include <string>

namespace chording
{
// Saved projects store these values as numbers, so new ones go at the end.
enum class Notation : std::uint8_t { automatic, sharps, flats };

// Chooses between names such as A# and Bb. Automatic notation follows the key and the
// chord a note belongs to; the other two use one kind of accidental throughout.
// Rare names (Cb, E#, double accidentals) are always replaced by the plain key name.
class NoteSpelling
{
public:
    NoteSpelling() = default;
    NoteSpelling(Notation notation, KeySignature key) noexcept : notation_(notation), key_(key) {}

    [[nodiscard]] std::string chord(const ChordResult& chord) const;
    // The name of a pitch class as a member of the chord, or of the key if the chord is invalid.
    [[nodiscard]] std::string note(int pitchClass, const ChordResult& chord = {}) const;
    // The chord's place in the key, such as IIm7, bVII or V7/IV. Counted from the major scale
    // on the tonic in both modes, so A minor has F as bVI. Does not depend on the notation.
    [[nodiscard]] std::string degree(const ChordResult& chord) const;
    [[nodiscard]] static std::string tonic(int root, ScaleMode mode, Notation notation);

private:
    Notation notation_ = Notation::automatic;
    KeySignature key_;
};
} // namespace chording
