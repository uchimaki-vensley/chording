#include "NoteSpelling.h"

#include <array>

namespace chording
{
namespace
{
// Names are worked out as steps along the line of fifths, where every spelling has its
// own place: ... Bb = -2, F = -1, C = 0, G = 1 ... F# = 6, C# = 7 ... A# = 10.
// Moving by an interval is an addition, so Bb and A# never get mixed up.
constexpr std::array plainSteps { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };

int tonicFifths(const int root, const ScaleMode mode) noexcept
{
    // Majors run from Db to F#, minors from Eb to G#.
    const auto lowest = mode == ScaleMode::major ? -5 : -3;
    auto fifths = (root * 7) % 12;
    while (fifths - 12 >= lowest)
        fifths -= 12;
    return fifths;
}

std::string nameFor(const int fifths, const int pitchClass)
{
    if (fifths >= 6 && fifths <= 10)
        return ChordDetector::pitchClassName(pitchClass, false);
    return ChordDetector::pitchClassName(pitchClass, true);
}

bool isDiminished(const ChordQuality quality) noexcept
{
    return quality == ChordQuality::diminished || quality == ChordQuality::diminished7
        || quality == ChordQuality::halfDiminished7;
}

// Steps along the line of fifths from the tonic to the root of a chord.
int rootSteps(const int root, const ChordQuality quality, const KeySignature key) noexcept
{
    const auto interval = (root - key.root + 12) % 12;
    auto steps = plainSteps[static_cast<std::size_t>(interval)];
    // Diminished chords outside the key lead up a semitone, so C#dim7 goes to Dm.
    const auto outside = interval == 1
        || (key.mode == ScaleMode::major && (interval == 3 || interval == 8 || interval == 10));
    if (outside && isDiminished(quality))
        steps += 12;
    return steps;
}

int rootFifths(const int root, const ChordQuality quality, const KeySignature key) noexcept
{
    return tonicFifths(key.root, key.mode) + rootSteps(root, quality, key);
}

// IV is one step below the tonic and VII five above it. Seven steps further up is the same
// numeral raised by a semitone.
std::string numeral(int steps)
{
    constexpr std::array names { "IV", "I", "V", "II", "VI", "III", "VII" };
    // Doubly altered degrees get their plain name, as note names do.
    if (steps < -8) steps += 12;
    if (steps > 12) steps -= 12;
    const auto position = steps + 8;
    const auto accidental = position / 7 - 1;
    return (accidental < 0 ? "b" : accidental > 0 ? "#" : "")
        + std::string(names[static_cast<std::size_t>(position % 7)]);
}

int intervalFifths(const int interval, const ChordQuality quality) noexcept
{
    switch (interval)
    {
        case 3:
            if (quality == ChordQuality::dominant7Sharp9) return 9;
            break;
        case 6:
            if (isDiminished(quality) || quality == ChordQuality::majorFlat5
                || quality == ChordQuality::dominant7Flat5) return -6;
            break;
        case 8:
            if (quality == ChordQuality::augmented || quality == ChordQuality::dominant7Sharp5) return 8;
            break;
        case 9:
            if (quality == ChordQuality::diminished7) return -9;
            break;
        default: break;
    }
    return plainSteps[static_cast<std::size_t>(interval)];
}
} // namespace

std::string NoteSpelling::note(const int pitchClass, const ChordResult& chord) const
{
    if (notation_ != Notation::automatic || pitchClass < 0 || pitchClass >= 12)
        return ChordDetector::pitchClassName(pitchClass, notation_ == Notation::flats);
    if (! chord.isValid())
        return nameFor(rootFifths(pitchClass, ChordQuality::none, key_), pitchClass);
    // Continue from the name the root is shown with, so a root written B is not treated as Cb.
    auto root = rootFifths(chord.root, chord.quality, key_);
    if (root > 10) root -= 12;
    if (root < -6) root += 12;
    return nameFor(root + intervalFifths((pitchClass - chord.root + 12) % 12, chord.quality), pitchClass);
}

std::string NoteSpelling::chord(const ChordResult& chord) const
{
    if (! chord.isValid())
        return "--";
    auto name = note(chord.root, chord);
    name += ChordDetector::qualitySuffix(chord.quality);
    if (chord.bass >= 0 && chord.bass != chord.root)
        name += "/" + note(chord.bass, chord);
    return name;
}

std::string NoteSpelling::degree(const ChordResult& chord) const
{
    if (! chord.isValid())
        return {};
    const auto root = rootSteps(chord.root, chord.quality, key_);
    auto name = numeral(root) + ChordDetector::qualitySuffix(chord.quality);
    if (chord.bass >= 0 && chord.bass != chord.root)
        name += "/" + numeral(root + intervalFifths((chord.bass - chord.root + 12) % 12, chord.quality));
    return name;
}

std::string NoteSpelling::tonic(const int root, const ScaleMode mode, const Notation notation)
{
    if (notation != Notation::automatic || root < 0 || root >= 12)
        return ChordDetector::pitchClassName(root, notation == Notation::flats);
    return nameFor(tonicFifths(root, mode), root);
}
} // namespace chording
