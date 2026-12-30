#pragma once

#include "ChordDetector.h"

#include <array>
#include <span>

namespace chording
{
enum class ScaleMode : std::uint8_t { major, minor };
enum class SuggestionStyle : std::uint8_t { basic, pop, rock, jazz };
enum class Mood : std::uint8_t { neutral, bright, melancholy, tension, surprise };
enum class HarmonicRole : std::uint8_t
{
    tonic,
    predominant,
    dominant,
    relative,
    borrowed,
    colour
};

struct KeySignature
{
    int root = 0;
    ScaleMode mode = ScaleMode::major;
    float confidence = 0.0f;
};

// Why the chord is in the list, for showing next to its role.
enum class SuggestionReason : std::uint8_t
{
    diatonic,          // One of the seven chords of the key
    suspension,        // Sus4 that delays the chord on the same root
    inversion,         // Slash chord that keeps the bass line moving
    secondaryDominant, // Dominant of a chord other than the tonic
    relatedTwo,        // Minor chord that starts a ii-V towards another chord
    passing,           // Chord that connects two neighbours by semitone
    borrowed,          // From the parallel key
    tritoneSubstitute  // Dominant a semitone above the tonic, in place of V7
};

struct ChordSuggestion
{
    ChordResult chord;
    HarmonicRole role = HarmonicRole::colour;
    float score = 0.0f;
    SuggestionReason reason = SuggestionReason::diatonic;
    ChordResult resolution;         // Where the chord wants to go; invalid if nowhere in particular.
    bool commonProgression = false; // Continues a well-known progression.
    bool repeatsHistory = false;    // Followed the same chords earlier in the history.
};

// How strongly a suggestion is recommended relative to the others in the same list.
enum class RecommendationLevel : std::uint8_t { none, low, medium, high };

class HarmonyAdvisor
{
public:
    // A list whose scores span less than this is graded as if it spanned this much,
    // so tiny differences between near-equal candidates do not split the levels.
    static constexpr float minimumRecommendationSpread = 1.0f;

    [[nodiscard]] static std::array<RecommendationLevel, 6> recommendationLevels(
        const std::array<ChordSuggestion, 6>& suggestions) noexcept;
    [[nodiscard]] static KeySignature estimateKey(std::span<const ChordResult> history) noexcept;
    [[nodiscard]] static std::array<ChordSuggestion, 6> suggest(
        const ChordResult& current,
        KeySignature key,
        SuggestionStyle style,
        Mood mood,
        bool includeBorrowed,
        std::span<const ChordResult> history) noexcept;
};
} // namespace chording
