#include "HarmonyAdvisor.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <limits>
#include <tuple>
#include <utility>

namespace chording
{
namespace
{
// What a chord does, ignoring its extensions. Suspended chords are kept apart
// because they have no third.
enum class Family : std::uint8_t
{
    none, major, minor, dominant, diminished, halfDiminished, augmented, suspended, power
};

Family familyOf(const ChordQuality quality) noexcept
{
    switch (quality)
    {
        case ChordQuality::none: return Family::none;
        case ChordQuality::power: return Family::power;
        case ChordQuality::major:
        case ChordQuality::major6:
        case ChordQuality::major69:
        case ChordQuality::major7:
        case ChordQuality::major9:
        case ChordQuality::major13:
        case ChordQuality::major7Add13:
        case ChordQuality::major7Sharp11:
        case ChordQuality::major9Sharp11:
        case ChordQuality::add9:
        case ChordQuality::majorFlat5: return Family::major;
        case ChordQuality::minor:
        case ChordQuality::minor6:
        case ChordQuality::minor7:
        case ChordQuality::minor9:
        case ChordQuality::minorAdd9:
        case ChordQuality::minor11:
        case ChordQuality::minor13:
        case ChordQuality::minor69:
        case ChordQuality::minor7Add11:
        case ChordQuality::minorMajor7: return Family::minor;
        case ChordQuality::diminished:
        case ChordQuality::diminished7: return Family::diminished;
        case ChordQuality::halfDiminished7: return Family::halfDiminished;
        case ChordQuality::augmented: return Family::augmented;
        case ChordQuality::suspended2:
        case ChordQuality::suspended4:
        case ChordQuality::dominant7Sus4:
        case ChordQuality::dominant9Sus4: return Family::suspended;
        case ChordQuality::dominant7:
        case ChordQuality::dominant9:
        case ChordQuality::dominant11:
        case ChordQuality::dominant13:
        case ChordQuality::dominant7Add13:
        case ChordQuality::dominant7Flat5:
        case ChordQuality::dominant7Sharp5:
        case ChordQuality::dominant7Flat9:
        case ChordQuality::dominant7Sharp9:
        case ChordQuality::dominant7Sharp11:
        case ChordQuality::dominant7Flat13: return Family::dominant;
    }
    return Family::none;
}

int noteCount(const ChordQuality quality) noexcept
{
    return std::popcount(ChordDetector::pitchClassMaskFor(0, quality));
}

int wrap(const int pitchClass) noexcept
{
    return ((pitchClass % 12) + 12) % 12;
}

// ---------------------------------------------------------------------------
// Scale degrees

using Scale = std::array<int, 7>;
constexpr Scale majorIntervals { 0, 2, 4, 5, 7, 9, 11 };
constexpr Scale minorIntervals { 0, 2, 3, 5, 7, 8, 10 };

// The minor V is a major chord here: the raised leading note is the norm.
constexpr std::array majorFamilies {
    Family::major, Family::minor, Family::minor, Family::major,
    Family::major, Family::minor, Family::diminished
};
constexpr std::array minorFamilies {
    Family::minor, Family::diminished, Family::major, Family::minor,
    Family::major, Family::major, Family::major
};

const Scale& scaleFor(const ScaleMode mode) noexcept
{
    return mode == ScaleMode::major ? majorIntervals : minorIntervals;
}

int degreeOf(const int interval, const ScaleMode mode) noexcept
{
    const auto& scale = scaleFor(mode);
    const auto found = std::find(scale.begin(), scale.end(), interval);
    return found == scale.end() ? -1 : static_cast<int>(found - scale.begin());
}

// True when the chord is one of the seven chords of the key. Chords without a
// third are judged by their root alone.
bool isDiatonic(const int interval, const Family family, const ScaleMode mode) noexcept
{
    const auto degree = degreeOf(interval, mode);
    if (degree < 0 || family == Family::none || family == Family::augmented)
        return false;
    if (family == Family::suspended || family == Family::power)
        return true;

    const auto expected = (mode == ScaleMode::major ? majorFamilies : minorFamilies)
        [static_cast<std::size_t>(degree)];
    if (family == Family::halfDiminished)
        return expected == Family::diminished;
    if (family == Family::dominant)
        return degree == 4 || (mode == ScaleMode::minor && degree == 6);
    if (mode == ScaleMode::minor && degree == 4 && family == Family::minor)
        return true;
    return family == expected;
}

// ---------------------------------------------------------------------------
// How well one degree leads to another, from 0 (rare) to 6.5 (expected).
// Rows are the current degree and columns the next one, from I to VII.

using TransitionTable = std::array<std::array<float, 7>, 7>;
constexpr TransitionTable majorTransitions { {
    { 0.0f, 3.5f, 3.8f, 5.5f, 5.5f, 5.0f, 1.0f },
    { 3.0f, 0.0f, 3.0f, 3.0f, 6.5f, 2.0f, 1.0f },
    { 1.5f, 3.0f, 0.0f, 5.0f, 2.0f, 6.0f, 0.5f },
    { 5.5f, 3.0f, 3.5f, 0.0f, 6.0f, 2.5f, 1.5f },
    { 6.5f, 1.5f, 3.2f, 4.0f, 0.0f, 5.5f, 0.0f },
    { 3.5f, 4.5f, 3.5f, 6.0f, 4.5f, 0.0f, 0.5f },
    { 5.5f, 0.5f, 4.0f, 1.0f, 1.5f, 2.0f, 0.0f }
} };
constexpr TransitionTable minorTransitions { {
    { 0.0f, 2.5f, 4.2f, 5.0f, 5.0f, 5.5f, 5.0f },
    { 2.5f, 0.0f, 1.0f, 1.5f, 6.5f, 1.0f, 1.5f },
    { 2.5f, 1.5f, 0.0f, 4.5f, 3.0f, 5.0f, 5.0f },
    { 4.5f, 2.0f, 2.5f, 0.0f, 5.5f, 3.0f, 5.0f },
    { 6.5f, 1.0f, 2.0f, 2.5f, 0.0f, 4.5f, 1.5f },
    { 3.0f, 2.5f, 4.5f, 3.0f, 5.0f, 0.0f, 6.0f },
    { 5.5f, 0.5f, 5.5f, 2.5f, 2.5f, 5.0f, 0.0f }
} };

// ---------------------------------------------------------------------------
// Progressions worth completing. Steps are semitones above the key.

struct Step
{
    int interval = -1;
    Family family = Family::none;
};

struct Pattern
{
    ScaleMode mode;
    std::array<float, 4> weights; // basic, pop, rock, jazz
    std::array<Step, 8> steps;
};

constexpr Step M(const int interval) { return { interval, Family::major }; }
constexpr Step m(const int interval) { return { interval, Family::minor }; }
constexpr Step D(const int interval) { return { interval, Family::dominant }; }
constexpr Step h(const int interval) { return { interval, Family::halfDiminished }; }
constexpr Step o(const int interval) { return { interval, Family::diminished }; }

constexpr std::array patterns {
    // I-V-vi-IV and its rotations
    Pattern { ScaleMode::major, { 0.6f, 1.0f, 0.8f, 0.0f }, { M(0), M(7), m(9), M(5) } },
    // I-vi-IV-V
    Pattern { ScaleMode::major, { 1.0f, 0.8f, 0.6f, 0.0f }, { M(0), m(9), M(5), M(7) } },
    // vi-IV-V-I
    Pattern { ScaleMode::major, { 0.6f, 1.0f, 0.5f, 0.0f }, { m(9), M(5), M(7), M(0) } },
    // IV-V-iii-vi, continuing to ii-V-I
    Pattern { ScaleMode::major, { 0.6f, 1.2f, 0.3f, 0.3f },
              { M(5), M(7), m(4), m(9), m(2), M(7), M(0) } },
    // IV-iii-ii-I
    Pattern { ScaleMode::major, { 0.6f, 0.8f, 0.3f, 0.5f }, { M(5), m(4), m(2), M(0) } },
    // Canon
    Pattern { ScaleMode::major, { 1.0f, 1.0f, 0.5f, 0.0f },
              { M(0), M(7), m(9), m(4), M(5), M(0), M(5), M(7) } },
    // IVmaj7-III7-vi-I7
    Pattern { ScaleMode::major, { 0.2f, 1.2f, 0.2f, 0.8f }, { M(5), D(4), m(9), D(0) } },
    // I-IV-V-IV
    Pattern { ScaleMode::major, { 0.6f, 0.4f, 1.0f, 0.0f }, { M(0), M(5), M(7), M(5) } },
    // I-vi-ii-V
    Pattern { ScaleMode::major, { 1.0f, 0.7f, 0.3f, 1.0f }, { M(0), m(9), m(2), D(7) } },
    // I-VI7-ii-V and iii-VI7-ii-V
    Pattern { ScaleMode::major, { 0.2f, 0.4f, 0.0f, 1.0f }, { M(0), D(9), m(2), D(7) } },
    Pattern { ScaleMode::major, { 0.2f, 0.5f, 0.0f, 1.2f }, { m(4), D(9), m(2), D(7), M(0) } },
    // I-bVII-IV, I-bIII-IV and bVI-bVII-I
    Pattern { ScaleMode::major, { 0.3f, 0.4f, 1.2f, 0.0f }, { M(0), M(10), M(5) } },
    Pattern { ScaleMode::major, { 0.2f, 0.2f, 1.0f, 0.0f }, { M(0), M(3), M(5) } },
    Pattern { ScaleMode::major, { 0.3f, 0.8f, 1.0f, 0.2f }, { M(0), M(8), M(10) } },
    // I-iii-IV-iv
    Pattern { ScaleMode::major, { 0.4f, 1.0f, 0.4f, 0.3f }, { M(0), m(4), M(5), m(5) } },
    // Backdoor cadence and diminished ascent
    Pattern { ScaleMode::major, { 0.1f, 0.4f, 0.1f, 1.0f }, { M(5), m(5), D(10), M(0) } },
    Pattern { ScaleMode::major, { 0.3f, 0.6f, 0.1f, 1.0f }, { M(0), o(1), m(2), D(7) } },

    // i-bVII-bVI-V
    Pattern { ScaleMode::minor, { 1.0f, 0.8f, 1.0f, 0.4f }, { m(0), M(10), M(8), D(7) } },
    // i-bVI-bIII-bVII
    Pattern { ScaleMode::minor, { 0.6f, 1.0f, 1.0f, 0.0f }, { m(0), M(8), M(3), M(10) } },
    // bVI-bVII-i
    Pattern { ScaleMode::minor, { 0.6f, 1.0f, 1.0f, 0.2f }, { m(0), M(8), M(10) } },
    // i-bVII-bVI-bVII
    Pattern { ScaleMode::minor, { 0.4f, 0.6f, 1.2f, 0.0f }, { m(0), M(10), M(8), M(10) } },
    // i-iv-V
    Pattern { ScaleMode::minor, { 1.0f, 0.5f, 0.4f, 0.4f }, { m(0), m(5), D(7) } },
    // i-v-bVI-bVII
    Pattern { ScaleMode::minor, { 0.4f, 0.9f, 0.6f, 0.0f }, { m(0), m(7), M(8), M(10) } },
    // ii-V-i
    Pattern { ScaleMode::minor, { 0.6f, 0.5f, 0.1f, 1.2f }, { h(2), D(7), m(0) } },
    // Cycle of fifths
    Pattern { ScaleMode::minor, { 0.6f, 0.8f, 0.2f, 1.2f },
              { m(0), m(5), M(10), M(3), M(8), h(2), D(7) } }
};

// ---------------------------------------------------------------------------

struct Context
{
    KeySignature key;
    std::array<Step, 16> sequence {}; // Oldest first, relative to the key.
    std::size_t length = 0;
    int currentBass = -1;             // Pitch class, not relative to the key.
    int richness = 0;                 // 0 triads, 1 sevenths, 2 ninths.
    bool blues = false;               // I7 and IV7 are at rest rather than leading on.
    SuggestionStyle style = SuggestionStyle::basic;
    Mood mood = Mood::neutral;

    [[nodiscard]] const Step& current() const noexcept { return sequence[length - 1]; }
};

bool sameFunction(const Step& played, const Step& expected) noexcept
{
    if (played.interval != expected.interval)
        return false;
    if (played.family == expected.family)
        return true;
    const auto hasMajorThird = [](const Family family)
    {
        return family == Family::major || family == Family::dominant;
    };
    // V and V7 are interchangeable, but C7 is not the I of a progression.
    if (hasMajorThird(played.family) && hasMajorThird(expected.family))
        return expected.interval != 0;
    return played.family == Family::power
        || (played.family == Family::diminished && expected.family == Family::halfDiminished)
        || (played.family == Family::halfDiminished && expected.family == Family::diminished);
}

Context makeContext(const ChordResult& current, const KeySignature key,
                    const SuggestionStyle style, const Mood mood,
                    const std::span<const ChordResult> history) noexcept
{
    Context context;
    context.key = key;
    context.style = style;
    context.mood = mood;

    int counted = 0;
    int sevenths = 0;
    int ninths = 0;
    bool tonicSeventh = false;
    bool subdominantSeventh = false;
    const auto append = [&](const ChordResult& chord)
    {
        if (! chord.isValid())
            return;
        const Step step { wrap(chord.root - key.root), familyOf(chord.quality) };
        // Repeats and inversions of the same chord are one step of the progression.
        if (context.length > 0 && context.current().interval == step.interval
            && context.current().family == step.family)
            return;
        if (context.length == context.sequence.size())
        {
            std::move(context.sequence.begin() + 1, context.sequence.end(), context.sequence.begin());
            --context.length;
        }
        context.sequence[context.length++] = step;

        const auto notes = noteCount(chord.quality);
        ++counted;
        // Plain sevenths on dominants and diminished chords are common among triads,
        // so they say nothing about the player's taste.
        if (notes >= 4 && step.family != Family::dominant && step.family != Family::diminished)
            ++sevenths;
        if (notes >= 5)
            ++ninths;
        tonicSeventh |= step.interval == 0 && step.family == Family::dominant;
        subdominantSeventh |= step.interval == 5 && step.family == Family::dominant;
    };

    const auto recent = history.size() > 16 ? history.last(16) : history;
    for (const auto& chord : recent)
        append(chord);
    append(current);

    context.currentBass = current.isValid() ? (current.bass >= 0 ? current.bass : current.root) : -1;
    context.richness = style == SuggestionStyle::jazz ? 1 : 0;
    if (sevenths > 0 && sevenths * 3 >= counted)
        context.richness = std::max(context.richness, 1);
    if (ninths > 0 && ninths * 3 >= counted)
        context.richness = 2;
    context.blues = key.mode == ScaleMode::major && tonicSeventh
        && (subdominantSeventh || style == SuggestionStyle::rock);
    return context;
}

// ---------------------------------------------------------------------------
// Scoring

struct Candidate
{
    int interval = 0;
    ChordQuality quality = ChordQuality::none;
    HarmonicRole role = HarmonicRole::colour;
    float prior = 0.0f;   // How usual the chord is in this key and style.
    int bassInterval = -1; // Relative to the key; -1 for root position.
    bool chromatic = false;
};

// Resolution of chords that point somewhere by themselves, whatever the key.
float pullScore(const Step& from, const int toInterval, const Family to) noexcept
{
    const auto motion = wrap(toInterval - from.interval);
    const auto stable = to == Family::major || to == Family::minor;
    switch (from.family)
    {
        case Family::dominant:
            if (motion == 5) return to == Family::dominant ? 5.5f : stable ? 6.5f : 2.0f;
            if (motion == 11) return stable || to == Family::dominant ? 4.0f : 1.0f;
            if ((motion == 1 && to == Family::major) || (motion == 2 && to == Family::minor))
                return 4.0f;
            if (motion == 0 && to == Family::minor) return 3.0f;
            return 1.0f;
        case Family::suspended:
            if (motion == 0) return stable || to == Family::dominant ? 6.5f : 1.0f;
            if (motion == 5) return stable ? 5.5f : 2.0f;
            return 1.5f;
        case Family::diminished:
            if (motion == 1) return stable || to == Family::dominant ? 6.5f : 2.0f;
            if (motion == 11 && to == Family::minor) return 4.5f;
            if (motion == 0) return 2.5f;
            return 1.0f;
        case Family::halfDiminished:
            if (motion == 5 && to == Family::dominant) return 6.5f;
            if (motion == 11) return 4.5f;
            return 1.0f;
        case Family::augmented:
            if (motion == 5) return 6.0f;
            if (motion == 9 && to == Family::minor) return 5.0f;
            return 1.5f;
        case Family::none:
        case Family::major:
        case Family::minor:
        case Family::power: break;
    }
    return 0.0f;
}

// Departures from chords borrowed from the parallel key.
float borrowedDeparture(const Step& from, const int to, const Family family,
                        const ScaleMode mode) noexcept
{
    const auto towards = [&](const int interval, const Family expected, const float score)
    {
        return sameFunction({ to, family }, { interval, expected }) ? score : 0.0f;
    };
    const auto best = [](const std::initializer_list<float> scores)
    {
        return std::max(1.5f, std::max(scores));
    };

    if (mode == ScaleMode::major)
    {
        if (from.family == Family::minor && from.interval == 5)
            return best({ towards(0, Family::major, 6.5f), towards(10, Family::dominant, 4.5f),
                          towards(7, Family::major, 4.0f), towards(4, Family::minor, 3.5f) });
        // Vm7 is the ii of IV, so C7 usually follows it.
        if (from.family == Family::minor && from.interval == 7)
            return best({ to == 0 && family == Family::dominant ? 6.5f : 0.0f,
                          towards(5, Family::major, 4.0f) });
        if (from.interval == 10)
            return best({ towards(0, Family::major, 5.5f), towards(5, Family::major, 5.0f),
                          towards(8, Family::major, 3.0f), towards(3, Family::major, 2.5f) });
        if (from.interval == 8)
            return best({ towards(10, Family::major, 6.0f), towards(7, Family::major, 4.5f),
                          towards(0, Family::major, 3.5f), towards(5, Family::minor, 3.0f) });
        if (from.interval == 3)
            return best({ towards(5, Family::major, 5.5f), towards(8, Family::major, 4.5f),
                          towards(10, Family::major, 4.0f), towards(2, Family::minor, 3.0f) });
    }
    else
    {
        if (from.family == Family::major && from.interval == 5)
            return best({ towards(0, Family::minor, 5.0f), towards(8, Family::major, 4.0f),
                          towards(7, Family::dominant, 4.0f), towards(10, Family::major, 3.5f) });
        if (from.family == Family::major && from.interval == 0)
            return best({ towards(5, Family::minor, 5.5f), towards(8, Family::major, 3.0f) });
    }
    if (from.interval == 1)
        return best({ to == 0 ? 5.5f : 0.0f, towards(7, Family::dominant, 4.5f) });
    return 1.5f;
}

// Arrivals on chords outside the key: they are worth more where they lead on
// naturally from the current chord.
float chromaticArrival(const Step& from, const Candidate& candidate, const ScaleMode mode) noexcept
{
    const auto to = candidate.interval;
    const auto family = familyOf(candidate.quality);
    const auto motion = wrap(to - from.interval);
    const auto fromMinorish = from.family == Family::minor || from.family == Family::halfDiminished;

    if (family == Family::diminished)
        return motion == 1 ? 5.0f : motion == 11 ? 2.5f : 1.0f;
    if (family == Family::halfDiminished)
        return motion == 1 || motion == 9 ? 3.5f : 1.5f;
    if (family == Family::augmented)
        return motion == 0 ? 4.0f : 0.5f;
    if (family == Family::dominant)
    {
        if (mode == ScaleMode::major && to == 10 && from.interval == 5 && from.family == Family::minor)
            return 6.0f;
        if (motion == 5 && fromMinorish) return 5.0f;    // ii-V towards another chord
        if (motion == 5 && from.family == Family::dominant) return 5.0f;
        if (motion == 0) return 4.0f;                    // the same root gains a pull
        if (motion == 11 && mode == ScaleMode::major) return 4.0f; // IV-III7, ii-bII7
        if (motion == 4 && from.interval == 0) return 4.0f;  // I-III7
        if (motion == 9 && from.interval == 0) return 3.5f;  // I-VI7
        if (motion == 3 || motion == 4) return 3.0f;
        return 2.0f;
    }
    if (family == Family::minor && to == 5 && mode == ScaleMode::major)
        return from.interval == 5 ? 5.5f : from.interval == 0 ? 3.5f : 2.5f;
    if (family == Family::minor && to == 7 && mode == ScaleMode::major)
        return from.interval == 0 || from.interval == 9 ? 3.0f : 1.0f;
    if (to == 10 && mode == ScaleMode::major)
        return from.interval == 8 ? 6.0f : from.interval == 0 || from.interval == 5 ? 4.5f : 2.5f;
    if (to == 8 && mode == ScaleMode::major)
        return from.interval == 0 || from.interval == 3 || from.interval == 7 ? 4.5f : 3.0f;
    if (to == 3 && mode == ScaleMode::major)
        return from.interval == 0 ? 4.5f : from.interval == 10 ? 3.5f : 2.5f;
    if (to == 5 && mode == ScaleMode::minor)
        return from.interval == 10 || from.interval == 3 || from.interval == 0 ? 4.5f : 3.0f;
    if (to == 0 && mode == ScaleMode::minor)
        return from.interval == 7 ? 4.0f : 1.0f;
    if (to == 1)
        return from.interval == 5 || from.interval == 8 || from.interval == 2 ? 4.0f : 2.0f;
    return 1.5f;
}

float transitionScore(const Context& context, const Candidate& candidate) noexcept
{
    if (context.length == 0)
        return candidate.interval == 0 ? 2.0f : 0.0f;

    const auto mode = context.key.mode;
    auto from = context.current();
    const auto to = candidate.interval;
    const auto family = familyOf(candidate.quality);
    if (context.blues && from.family == Family::dominant && (from.interval == 0 || from.interval == 5))
        from.family = Family::major;

    // Sus4 delays the chord on the same root, so it arrives like that chord does.
    if (family == Family::suspended && from.interval == to)
        return from.family == Family::suspended ? 0.0f : 3.0f;

    const auto fromDegree = degreeOf(from.interval, mode);
    const auto toDegree = degreeOf(to, mode);
    const auto fromDiatonic = isDiatonic(from.interval, from.family, mode);
    const auto& table = mode == ScaleMode::major ? majorTransitions : minorTransitions;
    const auto tabled = fromDegree >= 0 && toDegree >= 0
        ? table[static_cast<std::size_t>(fromDegree)][static_cast<std::size_t>(toDegree)]
        : 0.0f;

    if (candidate.chromatic)
    {
        // A chord that already leads somewhere keeps its pull towards chromatic chords.
        const auto arrival = chromaticArrival(from, candidate, mode);
        const auto pull = fromDiatonic ? 0.0f
            : std::max(pullScore(from, to, family), borrowedDeparture(from, to, family, mode));
        return std::max(arrival, pull);
    }

    if (from.family == Family::suspended)
        return std::max(pullScore(from, to, family), tabled * 0.6f);
    if (from.family == Family::halfDiminished)
        return std::max(pullScore(from, to, family), tabled * 0.7f);
    if (fromDiatonic)
        return tabled;

    const auto pull = pullScore(from, to, family);
    if (pull > 0.0f)
        return from.interval == 10 || from.interval == 1
            ? std::max(pull, borrowedDeparture(from, to, family, mode)) : pull;
    return std::max(borrowedDeparture(from, to, family, mode), tabled * 0.5f);
}

float patternScore(const Context& context, const Candidate& candidate) noexcept
{
    const Step next { candidate.interval, familyOf(candidate.quality) };
    auto best = 0.0f;
    for (const auto& pattern : patterns)
    {
        const auto weight = pattern.weights[static_cast<std::size_t>(context.style)];
        if (pattern.mode != context.key.mode || weight <= 0.0f)
            continue;
        const auto size = static_cast<std::size_t>(std::ranges::find_if(pattern.steps,
            [](const Step& step) { return step.interval < 0; }) - pattern.steps.begin());

        for (std::size_t position = 0; position < size; ++position)
        {
            if (! sameFunction(next, pattern.steps[position]))
                continue;
            std::size_t matched = 0;
            while (matched < std::min(context.length, size)
                   && sameFunction(context.sequence[context.length - 1 - matched],
                                   pattern.steps[(position + size - 1 - matched % size) % size]))
                ++matched;
            constexpr std::array bonuses { 0.0f, 0.4f, 1.6f, 2.8f, 3.4f };
            best = std::max(best, weight * bonuses[std::min(matched, bonuses.size() - 1)]);
        }
    }
    return best;
}

// When the player has already been through the last few chords, what they played
// next time round is the best guess.
float repetitionScore(const Context& context, const Candidate& candidate) noexcept
{
    if (context.length < 3)
        return 0.0f;
    const Step next { candidate.interval, familyOf(candidate.quality) };
    auto best = 0.0f;
    for (std::size_t position = 1; position < context.length; ++position)
    {
        if (! sameFunction(context.sequence[position], next)
            && ! sameFunction(next, context.sequence[position]))
            continue;
        std::size_t matched = 0;
        while (matched < position
               && sameFunction(context.sequence[context.length - 1 - matched],
                               context.sequence[position - 1 - matched]))
            ++matched;
        constexpr std::array bonuses { 0.0f, 0.8f, 3.5f, 7.0f };
        best = std::max(best, bonuses[std::min(matched, bonuses.size() - 1)]);
    }
    return best;
}

float moodScore(const Context& context, const Candidate& candidate) noexcept
{
    const auto mood = context.mood;
    const auto family = familyOf(candidate.quality);
    const auto dark = family == Family::minor || family == Family::halfDiminished;
    const auto tense = family == Family::dominant || family == Family::diminished
        || family == Family::augmented;
    switch (mood)
    {
        case Mood::neutral: return 0.0f;
        case Mood::bright:
            return family == Family::major ? (candidate.role == HarmonicRole::borrowed ? 0.5f : 2.5f)
                : dark || family == Family::diminished ? -1.0f : 0.0f;
        case Mood::melancholy:
            return dark ? (candidate.role == HarmonicRole::borrowed ? 3.5f : 2.5f)
                : candidate.chromatic && family == Family::dominant ? 1.0f : 0.0f;
        case Mood::tension:
            return tense ? 3.0f : family == Family::suspended ? 2.0f
                : candidate.role == HarmonicRole::dominant ? 2.0f : 0.0f;
        case Mood::surprise:
            return candidate.chromatic ? 6.0f : 0.0f;
        case Mood::settle:
            if (candidate.chromatic)
                return -4.0f;
            if (candidate.role == HarmonicRole::tonic)
                return candidate.bassInterval < 0 ? 5.0f : 2.0f;
            return candidate.role == HarmonicRole::relative ? 2.0f
                : candidate.role == HarmonicRole::predominant ? 0.5f : -3.0f;
        case Mood::lift:
        {
            // Energy comes from chords that push on, and from a root that climbs by step.
            const auto climb = context.length == 0 ? 0 : wrap(candidate.interval - context.current().interval);
            const auto climbing = climb == 1 || climb == 2 ? 1.5f : 0.0f;
            if (family == Family::diminished || family == Family::halfDiminished)
                return climbing - 1.0f;
            if (candidate.role == HarmonicRole::dominant)
                return climbing + (family == Family::minor ? 0.0f : candidate.chromatic ? 2.5f : 3.5f);
            if (candidate.role == HarmonicRole::predominant || candidate.role == HarmonicRole::borrowed)
                return climbing + (family == Family::major ? 3.0f : 0.0f);
            return climbing - 2.0f;
        }
    }
    return 0.0f;
}

float voiceLeadingScore(const Context& context, const ChordResult& current,
                        const ChordResult& next) noexcept
{
    if (context.length == 0)
        return 0.0f;
    const auto shared = std::popcount(static_cast<std::uint16_t>(current.pitchClassMask & next.pitchClassMask));
    auto score = 0.8f * static_cast<float>(shared)
        / static_cast<float>(std::max(1, std::popcount(next.pitchClassMask)));
    if (context.currentBass >= 0)
    {
        const auto step = wrap(next.bass - context.currentBass);
        // An inversion is usually there to keep the bass line moving.
        if (step == 1 || step == 2 || step == 10 || step == 11)
            score += current.bass >= 0 && current.bass != current.root ? 2.0f : 0.4f;
    }
    return score;
}

// ---------------------------------------------------------------------------
// Candidates

struct CandidateList
{
    std::array<Candidate, 40> items {};
    std::size_t size = 0;

    void add(const Candidate& candidate) noexcept
    {
        if (size < items.size())
            items[size++] = candidate;
    }
};

ChordQuality diatonicQuality(const Context& context, const int degree) noexcept
{
    const auto richness = context.richness;
    if (context.key.mode == ScaleMode::major)
    {
        if (context.blues && (degree == 0 || degree == 3))
            return ChordQuality::dominant7;
        switch (degree)
        {
            case 0:
            case 3: return richness == 0 ? ChordQuality::major
                : richness == 1 ? ChordQuality::major7 : ChordQuality::major9;
            case 4: return richness == 2 ? ChordQuality::dominant9 : ChordQuality::dominant7;
            case 6: return richness == 0 ? ChordQuality::diminished : ChordQuality::halfDiminished7;
            // The ninth of iii is outside the key.
            case 2: return richness == 0 ? ChordQuality::minor : ChordQuality::minor7;
            default: return richness == 0 ? ChordQuality::minor
                : richness == 1 ? ChordQuality::minor7 : ChordQuality::minor9;
        }
    }
    switch (degree)
    {
        case 0:
        case 3: return richness == 0 ? ChordQuality::minor
            : richness == 1 ? ChordQuality::minor7 : ChordQuality::minor9;
        case 1: return richness == 0 ? ChordQuality::diminished : ChordQuality::halfDiminished7;
        case 4: return richness == 2 ? ChordQuality::dominant7Flat9 : ChordQuality::dominant7;
        case 6: return richness == 0 ? ChordQuality::major
            : richness == 1 ? ChordQuality::dominant7 : ChordQuality::dominant9;
        default: return richness == 0 ? ChordQuality::major
            : richness == 1 ? ChordQuality::major7 : ChordQuality::major9;
    }
}

HarmonicRole roleForDegree(const int degree) noexcept
{
    if (degree == 0)
        return HarmonicRole::tonic;
    if (degree == 1 || degree == 3)
        return HarmonicRole::predominant;
    if (degree == 4 || degree == 6)
        return HarmonicRole::dominant;
    return HarmonicRole::relative;
}

CandidateList collectCandidates(const Context& context, const bool includeBorrowed) noexcept
{
    CandidateList list;
    const auto style = static_cast<std::size_t>(context.style);
    const auto rich = context.richness > 0;
    const auto& scale = scaleFor(context.key.mode);

    using StylePriors = std::array<std::array<float, 7>, 4>;
    constexpr StylePriors majorPriors { {
        { 2.0f, 1.0f, 0.5f, 2.0f, 2.0f, 1.5f, -1.5f },
        { 2.0f, 1.0f, 1.4f, 2.2f, 2.0f, 2.0f, -2.0f },
        { 2.5f, 0.0f, 0.0f, 2.5f, 2.5f, 1.0f, -2.5f },
        { 2.0f, 2.5f, 1.0f, 1.0f, 2.5f, 1.0f, -0.5f }
    } };
    constexpr StylePriors minorPriors { {
        { 2.0f, 0.0f, 1.0f, 1.8f, 1.8f, 1.5f, 1.5f },
        { 2.0f, -0.5f, 1.5f, 1.5f, 1.2f, 2.2f, 2.0f },
        { 2.5f, -2.0f, 1.8f, 1.5f, 1.0f, 2.2f, 2.5f },
        { 2.0f, 2.0f, 1.0f, 2.0f, 2.5f, 1.0f, 0.5f }
    } };
    const auto& priors = (context.key.mode == ScaleMode::major ? majorPriors : minorPriors)[style];
    for (int degree = 0; degree < 7; ++degree)
    {
        const auto index = static_cast<std::size_t>(degree);
        list.add({ scale[index], diatonicQuality(context, degree), roleForDegree(degree), priors[index] });
    }

    // For each style: basic, pop, rock, jazz.
    const auto chromatic = [&](const int interval, const ChordQuality quality, const HarmonicRole role,
                               const std::array<float, 4>& styled)
    {
        list.add({ interval, quality, role, styled[style], -1, true });
    };
    const auto variant = [&](const int interval, const ChordQuality quality, const HarmonicRole role,
                             const std::array<float, 4>& styled, const int bass = -1)
    {
        list.add({ interval, quality, role, styled[style], bass, false });
    };
    const auto pick = [&](const ChordQuality plain, const ChordQuality seventh)
    {
        return rich ? seventh : plain;
    };
    // Dominants of minor chords take the flat ninth, which belongs to the key.
    const auto dominantOf = [&](const Family target)
    {
        return context.richness < 2 ? ChordQuality::dominant7
            : target == Family::minor ? ChordQuality::dominant7Flat9 : ChordQuality::dominant9;
    };

    if (context.key.mode == ScaleMode::major)
    {
        // Secondary dominants.
        chromatic(4, dominantOf(Family::minor), HarmonicRole::dominant, { 0.0f, 1.5f, -0.5f, 0.5f });
        chromatic(9, dominantOf(Family::minor), HarmonicRole::dominant, { -0.5f, 0.5f, -1.0f, 1.5f });
        chromatic(2, dominantOf(Family::major), HarmonicRole::dominant, { 0.0f, 0.5f, 0.0f, 1.0f });
        chromatic(11, dominantOf(Family::minor), HarmonicRole::dominant, { -2.0f, -1.0f, -2.0f, -0.5f });
        if (! context.blues)
            chromatic(0, dominantOf(Family::major), HarmonicRole::dominant, { -0.5f, 0.5f, 0.0f, 0.5f });
        // The ii of a ii-V towards IV.
        chromatic(7, pick(ChordQuality::minor, ChordQuality::minor7), HarmonicRole::predominant,
                  { -2.0f, 0.0f, -2.0f, 1.0f });
        // Passing chords.
        chromatic(1, ChordQuality::diminished7, HarmonicRole::dominant, { -1.5f, -0.5f, -2.0f, 0.3f });
        chromatic(6, ChordQuality::diminished7, HarmonicRole::dominant, { -1.5f, 0.0f, -2.0f, 0.3f });
        chromatic(8, ChordQuality::diminished7, HarmonicRole::dominant, { -1.0f, 0.8f, -2.0f, -1.5f });
        chromatic(6, ChordQuality::halfDiminished7, HarmonicRole::predominant,
                  { -3.0f, -0.5f, -3.0f, 0.5f });
        chromatic(0, ChordQuality::augmented, HarmonicRole::tonic, { -2.0f, -0.5f, -2.0f, -2.0f });

        variant(7, context.richness == 2 ? ChordQuality::dominant9Sus4
                    : rich ? ChordQuality::dominant7Sus4 : ChordQuality::suspended4,
                HarmonicRole::dominant, { -1.0f, 0.5f, 0.0f, 0.0f });
        if (context.style != SuggestionStyle::jazz)
        {
            variant(7, ChordQuality::major, HarmonicRole::dominant, { -1.0f, 0.0f, -0.8f, 0.0f }, 11);
            variant(0, ChordQuality::major, HarmonicRole::tonic, { -2.0f, -1.0f, -2.0f, 0.0f }, 4);
        }

        if (includeBorrowed)
        {
            const auto borrowed = HarmonicRole::borrowed;
            chromatic(10, context.style == SuggestionStyle::jazz ? ChordQuality::dominant7 : ChordQuality::major,
                      borrowed, { 1.0f, 1.5f, 3.0f, 1.0f });
            chromatic(8, pick(ChordQuality::major, ChordQuality::major7), borrowed, { 0.5f, 1.5f, 2.5f, 0.0f });
            chromatic(3, pick(ChordQuality::major, ChordQuality::major7), borrowed, { 0.5f, 0.5f, 2.5f, 0.0f });
            chromatic(5, context.style == SuggestionStyle::jazz ? ChordQuality::minor7
                        : pick(ChordQuality::minor, ChordQuality::minor6),
                      borrowed, { 1.0f, 2.0f, 0.5f, 1.5f });
            // Neapolitan, or in jazz the tritone substitute of V7.
            chromatic(1, context.style == SuggestionStyle::jazz ? ChordQuality::dominant7
                        : pick(ChordQuality::major, ChordQuality::major7),
                      borrowed, { -1.0f, -0.5f, -0.5f, 2.0f });
        }
        return list;
    }

    // The natural v keeps the scale unaltered, which pop and rock often prefer.
    variant(7, pick(ChordQuality::minor, ChordQuality::minor7), HarmonicRole::dominant,
            { -0.5f, 1.2f, 1.2f, -0.5f });
    variant(7, rich ? ChordQuality::dominant7Sus4 : ChordQuality::suspended4,
            HarmonicRole::dominant, { -1.0f, -0.3f, -0.5f, -0.5f });
    if (context.style != SuggestionStyle::jazz)
        variant(10, ChordQuality::major, HarmonicRole::dominant, { -1.5f, -0.8f, -1.2f, 0.0f }, 2);

    chromatic(0, dominantOf(Family::minor), HarmonicRole::dominant, { -0.5f, 0.0f, -1.0f, 1.0f });
    chromatic(2, dominantOf(Family::major), HarmonicRole::dominant, { -0.5f, 0.0f, -0.5f, 0.5f });
    chromatic(3, dominantOf(Family::major), HarmonicRole::dominant, { -1.0f, 0.0f, -1.0f, 0.0f });
    chromatic(8, ChordQuality::dominant7, HarmonicRole::predominant, { -1.5f, -0.5f, -1.0f, 1.0f });
    chromatic(11, ChordQuality::diminished7, HarmonicRole::dominant, { 0.0f, 0.2f, -1.5f, 0.5f });
    chromatic(9, ChordQuality::halfDiminished7, HarmonicRole::relative, { -1.5f, 0.0f, -1.5f, 0.0f });

    if (includeBorrowed)
    {
        const auto borrowed = HarmonicRole::borrowed;
        chromatic(5, pick(ChordQuality::major, ChordQuality::dominant7), borrowed, { 1.0f, 1.5f, 2.5f, 1.0f });
        chromatic(1, pick(ChordQuality::major, ChordQuality::major7), borrowed, { 0.5f, 0.5f, 1.0f, 0.5f });
        chromatic(0, pick(ChordQuality::major, ChordQuality::major7), borrowed, { 0.5f, 0.5f, 0.0f, 0.0f });
    }
    return list;
}

SuggestionReason reasonFor(const Candidate& candidate, const SuggestionStyle style) noexcept
{
    const auto family = familyOf(candidate.quality);
    if (candidate.bassInterval >= 0)
        return SuggestionReason::inversion;
    if (family == Family::suspended)
        return SuggestionReason::suspension;
    if (candidate.role == HarmonicRole::borrowed)
        return style == SuggestionStyle::jazz && candidate.interval == 1 && family == Family::dominant
            ? SuggestionReason::tritoneSubstitute : SuggestionReason::borrowed;
    if (! candidate.chromatic)
        return SuggestionReason::diatonic;
    if (family == Family::dominant)
        return SuggestionReason::secondaryDominant;
    return family == Family::minor ? SuggestionReason::relatedTwo : SuggestionReason::passing;
}

// The chord that the candidate leads to, or an invalid chord.
ChordResult resolutionOf(const Context& context, const Candidate& candidate) noexcept
{
    const auto family = familyOf(candidate.quality);
    const auto isMajorKey = context.key.mode == ScaleMode::major;
    const auto chordOn = [&](const int interval, const ChordQuality quality)
    {
        const auto root = wrap(context.key.root + interval);
        return ChordResult { root, root, quality, ChordDetector::pitchClassMaskFor(root, quality), 1.0f };
    };
    const auto diatonicOn = [&](const int interval)
    {
        const auto degree = degreeOf(wrap(interval), context.key.mode);
        return degree < 0 ? ChordResult {} : chordOn(interval, diatonicQuality(context, degree));
    };

    if (candidate.bassInterval >= 0)
        return {};
    if (family == Family::suspended)
        return diatonicOn(candidate.interval);
    if (family == Family::dominant)
    {
        if (context.blues && ! candidate.chromatic && candidate.interval != 7)
            return {};
        // bVII7 in major leads to I; bII7 and the bVI7 of minor fall a semitone.
        if (isMajorKey && candidate.interval == 10)
            return diatonicOn(0);
        if (candidate.interval == 1 || (! isMajorKey && candidate.interval == 8))
            return diatonicOn(candidate.interval - 1);
        return diatonicOn(candidate.interval + 5);
    }
    if (family == Family::diminished && candidate.chromatic)
        return diatonicOn(candidate.interval + 1);
    if (family == Family::halfDiminished)
        return candidate.chromatic ? diatonicOn(candidate.interval - 1)
            : isMajorKey ? chordOn(4, ChordQuality::dominant7) : diatonicOn(7);
    if (family == Family::minor && candidate.chromatic && candidate.role != HarmonicRole::borrowed)
        return chordOn(candidate.interval + 5, ChordQuality::dominant7);
    return {};
}

// ---------------------------------------------------------------------------
// Harmonising a melody

// How well a chord accompanies a segment, from about -20 (clashes) to 12 (all chord tones).
float melodyFit(const MelodySegment& segment, const ChordResult& chord, const KeySignature key) noexcept
{
    auto total = 0.0f;
    auto fit = 0.0f;
    auto shared = false;
    for (int pitch = 0; pitch < 12; ++pitch)
    {
        const auto weight = segment.weights[static_cast<std::size_t>(pitch)];
        if (weight <= 0.0f)
            continue;
        total += weight;
        const auto has = [&](const int pitchClass)
        {
            return (chord.pitchClassMask & (1u << wrap(pitchClass))) != 0;
        };
        if (has(pitch))
        {
            fit += weight;
            shared = true;
        }
        else if (has(pitch - 1))
            fit -= weight; // A semitone above a chord tone is the harshest clash.
        else
            fit -= weight * (degreeOf(wrap(pitch - key.root), key.mode) >= 0 ? 0.3f : 0.6f);
    }
    // A chord without any note of the melody sounds like a mistake.
    return total > 0.0f ? 12.0f * fit / total - (shared ? 0.0f : 8.0f) : 0.0f;
}

bool sameHarmony(const std::vector<ChordResult>& left, const std::vector<ChordResult>& right) noexcept
{
    return std::ranges::equal(left, right, [](const auto& a, const auto& b)
    {
        return a.root == b.root && familyOf(a.quality) == familyOf(b.quality);
    });
}

// The best progression for the melody in one mood that is not among those taken.
std::vector<ChordResult> harmoniseIn(const Mood mood, const std::span<const MelodySegment> melody,
                                     const KeySignature key, const SuggestionStyle style,
                                     const bool includeBorrowed, const std::span<const Harmonisation> taken)
{
    struct Path
    {
        std::vector<ChordResult> chords;
        float score = 0.0f;
        int chromatic = 0;
    };
    constexpr std::size_t beamWidth = 24;
    const auto chromaticLimit = std::max(1, static_cast<int>(melody.size()) / (mood == Mood::surprise ? 2 : 4));

    // The plain moods leave the key only where the melody itself does.
    const auto plain = mood == Mood::settle || mood == Mood::bright
        || (mood == Mood::neutral && style != SuggestionStyle::jazz);

    std::vector<Path> beam(1);
    for (std::size_t position = 0; position < melody.size(); ++position)
    {
        std::vector<Path> extended;
        for (const auto& path : beam)
        {
            const auto current = path.chords.empty() ? ChordResult {} : path.chords.back();
            const auto context = makeContext(current, key, style, mood, path.chords);
            const auto candidates = collectCandidates(context, includeBorrowed);
            for (std::size_t index = 0; index < candidates.size; ++index)
            {
                const auto& candidate = candidates.items[index];
                const auto root = wrap(key.root + candidate.interval);
                const auto bass = candidate.bassInterval < 0 ? root : wrap(key.root + candidate.bassInterval);
                const ChordResult chord { root, bass, candidate.quality,
                                          ChordDetector::pitchClassMaskFor(root, candidate.quality), 1.0f };
                const auto family = familyOf(candidate.quality);
                if (context.length > 0 && context.current().interval == candidate.interval
                    && context.current().family == family)
                    continue;
                if (candidate.chromatic && path.chromatic >= chromaticLimit)
                    continue;

                auto score = path.score + candidate.prior + transitionScore(context, candidate)
                    + patternScore(context, candidate) + moodScore(context, candidate)
                    + voiceLeadingScore(context, current, chord)
                    + melodyFit(melody[position], chord, key);
                // Phrases begin and end on firm ground, most often on the tonic at the end.
                const auto firm = candidate.bassInterval < 0 && ! candidate.chromatic && family != Family::suspended;
                if ((position == 0 || position + 1 == melody.size()) && ! firm)
                    score -= 10.0f;
                if (position + 1 == melody.size() && candidate.role == HarmonicRole::tonic)
                    score += 4.0f;
                if (candidate.chromatic && plain)
                    score -= 6.0f;
                // Suspended chords clash with little, so they would otherwise turn up everywhere.
                if (family == Family::suspended)
                    score -= 3.0f;

                auto next = path;
                next.chords.push_back(chord);
                next.score = score;
                next.chromatic += candidate.chromatic ? 1 : 0;
                extended.push_back(std::move(next));
            }
        }
        std::ranges::stable_sort(extended, std::ranges::greater {}, &Path::score);
        if (extended.size() > beamWidth)
            extended.resize(beamWidth);
        beam = std::move(extended);
    }

    for (auto& path : beam)
        if (std::ranges::none_of(taken, [&](const auto& other) { return sameHarmony(other.chords, path.chords); }))
            return std::move(path.chords);
    return {};
}

// ---------------------------------------------------------------------------
// Key estimation

float keyFit(const Step& step, const ScaleMode mode) noexcept
{
    const auto degree = degreeOf(step.interval, mode);
    if (isDiatonic(step.interval, step.family, mode))
    {
        // A chord without a third is weaker evidence.
        if (step.family == Family::suspended || step.family == Family::power)
            return degree == 0 ? 3.5f : 2.5f;
        // V7 occurs on only one degree of the major scale.
        if (step.family == Family::dominant && degree == 4)
            return 5.5f;
        return degree == 0 ? 5.5f : 4.5f;
    }

    // Common visitors cost little, so one of them does not overturn the key.
    if (step.family == Family::dominant)
    {
        if (mode == ScaleMode::major && step.interval == 0)
            return 4.5f; // Blues tonic, or V7 of IV
        if (mode == ScaleMode::major && step.interval == 5)
            return 2.5f;
        return degree >= 0 ? 1.0f : 0.0f;
    }
    if (mode == ScaleMode::major)
    {
        if (step.family == Family::minor && step.interval == 5)
            return 1.0f;
        if (step.family == Family::major
            && (step.interval == 10 || step.interval == 8 || step.interval == 3))
            return 1.5f;
    }
    else if (step.family == Family::major && step.interval == 5)
        return 1.0f;
    if (step.family == Family::diminished || step.family == Family::augmented)
        return 0.0f;
    return degree >= 0 ? -1.0f : -2.0f;
}

float cadenceFit(const Step& from, const Step& to, const ScaleMode mode) noexcept
{
    const auto tonic = mode == ScaleMode::major ? Family::major : Family::minor;
    if (from.interval == 7 && to.interval == 0 && to.family == tonic)
        return from.family == Family::dominant ? 3.0f : from.family == Family::major ? 1.5f : 0.0f;
    // ii-V names its key before the tonic is heard.
    if (from.interval == 2 && to.interval == 7 && to.family == Family::dominant)
        return from.family == (mode == ScaleMode::major ? Family::minor : Family::halfDiminished)
            ? 2.0f : 0.0f;
    if (mode == ScaleMode::minor && from.interval == 10 && to.interval == 0 && to.family == tonic)
        return 1.0f;
    return 0.0f;
}
} // namespace

KeySignature HarmonyAdvisor::estimateKey(const std::span<const ChordResult> history) noexcept
{
    // Each chord counts a little less than the one after it, so the estimate
    // follows a modulation without being swayed by a single chord.
    constexpr auto decay = 0.93f;
    // Progressions tend to start and end on the tonic.
    constexpr auto openingBonus = 2.5f;

    const auto hasChord = std::ranges::any_of(history, [](const auto& chord) { return chord.isValid(); });
    if (! hasChord)
        return {};

    float bestScore = -std::numeric_limits<float>::infinity();
    float secondScore = bestScore;
    KeySignature best;
    for (const auto mode : { ScaleMode::major, ScaleMode::minor })
    {
        for (int keyRoot = 0; keyRoot < 12; ++keyRoot)
        {
            float score = 0.0f;
            auto opening = 0.0f;
            Step previous;
            for (const auto& chord : history)
            {
                if (! chord.isValid())
                    continue;
                const Step step { wrap(chord.root - keyRoot), familyOf(chord.quality) };
                score *= decay;
                score += keyFit(step, mode);
                if (previous.interval >= 0)
                    score += cadenceFit(previous, step, mode);
                else if (step.interval == 0)
                    opening = openingBonus;
                previous = step;
            }
            score += opening;

            if (score > bestScore)
            {
                secondScore = bestScore;
                bestScore = score;
                best = { keyRoot, mode, 0.0f };
            }
            else if (score > secondScore)
            {
                secondScore = score;
            }
        }
    }

    best.confidence = std::clamp((bestScore - secondScore + 1.0f) / 6.0f, 0.0f, 1.0f);
    return best;
}

std::array<RecommendationLevel, 6> HarmonyAdvisor::recommendationLevels(
    const std::array<ChordSuggestion, 6>& suggestions) noexcept
{
    const auto usable = [](const ChordSuggestion& suggestion)
    {
        return suggestion.chord.isValid() && std::isfinite(suggestion.score);
    };

    auto top = -std::numeric_limits<float>::infinity();
    auto bottom = std::numeric_limits<float>::infinity();
    for (const auto& suggestion : suggestions)
    {
        if (! usable(suggestion))
            continue;
        top = std::max(top, suggestion.score);
        bottom = std::min(bottom, suggestion.score);
    }

    // Levels depend only on the distance from the top score, normalised by the
    // spread of this list, because absolute scores shift with style and mood.
    const auto spread = std::max(top - bottom, minimumRecommendationSpread);
    std::array<RecommendationLevel, 6> levels {};
    for (std::size_t index = 0; index < suggestions.size(); ++index)
    {
        if (! usable(suggestions[index]))
            continue;
        const auto distance = (top - suggestions[index].score) / spread;
        levels[index] = distance <= 1.0f / 3.0f ? RecommendationLevel::high
            : distance <= 2.0f / 3.0f ? RecommendationLevel::medium
            : RecommendationLevel::low;
    }
    return levels;
}

std::array<ChordSuggestion, 6> HarmonyAdvisor::suggest(
    const ChordResult& current, const KeySignature key,
    const SuggestionStyle style, const Mood mood, const bool includeBorrowed,
    const std::span<const ChordResult> history) noexcept
{
    const auto context = makeContext(current, key, style, mood, history);
    const auto candidates = collectCandidates(context, includeBorrowed);

    struct Ranked
    {
        ChordSuggestion suggestion;
        bool chromatic = false;
        bool used = false;
    };
    std::array<Ranked, std::tuple_size_v<decltype(candidates.items)>> ranked {};
    std::size_t rankedSize = 0;

    for (std::size_t index = 0; index < candidates.size; ++index)
    {
        const auto& candidate = candidates.items[index];
        const auto root = wrap(key.root + candidate.interval);
        const auto bass = candidate.bassInterval < 0 ? root : wrap(key.root + candidate.bassInterval);
        const ChordResult chord { root, bass, candidate.quality,
                                  ChordDetector::pitchClassMaskFor(root, candidate.quality), 1.0f };
        const auto family = familyOf(candidate.quality);
        // Adding a seventh to the chord being played is not a move.
        if (context.length > 0 && context.current().interval == candidate.interval
            && (context.current().family == family || (family == Family::major && ! candidate.chromatic)
                || (context.current().family == Family::diminished && family == Family::halfDiminished)))
            continue;
        if (current.isValid() && current.root == root && current.quality == candidate.quality)
            continue;

        // Reached only when at least two chords in a row agree.
        constexpr auto recognisedPattern = 1.5f;
        constexpr auto recognisedRepetition = 3.5f;
        const auto pattern = patternScore(context, candidate);
        const auto repetition = repetitionScore(context, candidate);
        const auto score = 6.0f + candidate.prior
            + transitionScore(context, candidate)
            + pattern + repetition
            + moodScore(context, candidate)
            + voiceLeadingScore(context, current, chord);
        ranked[rankedSize++] = { { chord, candidate.role, score, reasonFor(candidate, style),
                                   resolutionOf(context, candidate), pattern >= recognisedPattern,
                                   repetition >= recognisedRepetition },
                                 candidate.chromatic, false };
    }
    std::stable_sort(ranked.begin(), ranked.begin() + static_cast<std::ptrdiff_t>(rankedSize),
        [](const Ranked& left, const Ranked& right)
        { return left.suggestion.score > right.suggestion.score; });

    // Keep the list varied: a limited number of chords from outside the key, and
    // no more than two versions of a chord on the same root.
    const auto chromaticLimit = (mood == Mood::surprise ? 3 : 2) + (includeBorrowed ? 1 : 0);
    std::array<ChordSuggestion, 6> suggestions {};
    for (auto& item : suggestions)
        item.score = -std::numeric_limits<float>::infinity();
    std::size_t filled = 0;
    int chromaticCount = 0;
    std::array<int, 12> perRoot {};
    for (const auto relaxed : { false, true })
    {
        for (std::size_t index = 0; index < rankedSize && filled < suggestions.size(); ++index)
        {
            auto& item = ranked[index];
            auto& rootCount = perRoot[static_cast<std::size_t>(item.suggestion.chord.root)];
            if (item.used || (! relaxed && ((item.chromatic && chromaticCount >= chromaticLimit)
                                             || rootCount >= 2)))
                continue;
            item.used = true;
            ++rootCount;
            chromaticCount += item.chromatic ? 1 : 0;
            suggestions[filled++] = item.suggestion;
        }
    }
    std::stable_sort(suggestions.begin(), suggestions.end(),
        [](const ChordSuggestion& left, const ChordSuggestion& right) { return left.score > right.score; });
    return suggestions;
}

std::vector<Harmonisation> HarmonyAdvisor::harmonise(
    const std::span<const MelodySegment> melody, const KeySignature key,
    const SuggestionStyle style, const bool includeBorrowed)
{
    std::vector<Harmonisation> results;
    if (melody.empty())
        return results;
    for (const auto mood : { Mood::neutral, Mood::settle, Mood::lift, Mood::melancholy,
                             Mood::bright, Mood::surprise })
        if (auto chords = harmoniseIn(mood, melody, key, style, includeBorrowed, results); ! chords.empty())
            results.push_back({ mood, std::move(chords) });
    return results;
}
} // namespace chording
