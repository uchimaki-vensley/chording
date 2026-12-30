// Replays well-known progressions and checks how often the chord that really
// comes next is among the suggestions. Guards the ranking against regressions.
// Run with --verbose to list every miss.
#include "ChordDetector.h"
#include "HarmonyAdvisor.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using chording::ChordQuality;
using chording::ChordResult;
using chording::HarmonyAdvisor;
using chording::Mood;
using chording::ScaleMode;
using chording::SuggestionStyle;

struct Progression
{
    SuggestionStyle style;
    ScaleMode mode; // Written in C major or A minor.
    bool borrowed;
    std::string_view chords;
};

constexpr auto basic = SuggestionStyle::basic;
constexpr auto pop = SuggestionStyle::pop;
constexpr auto rock = SuggestionStyle::rock;
constexpr auto jazz = SuggestionStyle::jazz;
constexpr auto major = ScaleMode::major;
constexpr auto minor = ScaleMode::minor;

// Used while choosing the weights.
constexpr std::array tuning {
    Progression { basic, major, false, "C F G C F G7 C" },
    Progression { basic, major, false, "C Am F G C Am F G C" },
    Progression { basic, major, false, "C Am Dm G7 C Am Dm G7 C" },
    Progression { basic, minor, false, "Am Dm E7 Am Dm E7 Am" },
    Progression { basic, minor, false, "Am G F E7 Am G F E7 Am" },
    Progression { pop, major, false, "F G Em Am F G Em Am" },
    Progression { pop, major, false, "Fmaj7 G7 Em7 Am7 Dm7 G7 C" },
    Progression { pop, major, false, "C G Am F C G Am F C" },
    Progression { pop, major, false, "Am F G C Am F G C" },
    Progression { pop, major, false, "C G Am Em F C F G C" },
    Progression { pop, major, false, "C G/B Am Em F C/E Dm G C" },
    Progression { pop, major, false, "Fmaj7 E7 Am7 C7 Fmaj7 E7 Am7 C7" },
    Progression { pop, major, true, "C Em F Fm C Em F Fm C" },
    Progression { pop, major, true, "C F Fm C Am Dm G C" },
    Progression { pop, major, false, "C E7 Am C7 F G C" },
    Progression { pop, major, false, "F G G#dim7 Am F G C" },
    Progression { pop, major, true, "C G Ab Bb C" },
    Progression { pop, minor, false, "Am F C G Am F C G Am" },
    Progression { pop, minor, false, "Am Em F G Am Em F G Am" },
    Progression { rock, major, true, "C Bb F C Bb F C" },
    Progression { rock, major, true, "C Eb F C Eb F C" },
    Progression { rock, major, true, "C Ab Bb C Ab Bb C" },
    Progression { rock, major, false, "C7 F7 C7 G7 F7 C7 G7 C7" },
    Progression { rock, minor, false, "Am G F G Am G F G Am" },
    Progression { rock, minor, true, "Am C D F Am E7 Am" },
    Progression { jazz, major, false, "Dm7 G7 Cmaj7 A7 Dm7 G7 Cmaj7" },
    Progression { jazz, major, false, "Cmaj7 Am7 Dm7 G7 Em7 A7 Dm7 G7 Cmaj7" },
    Progression { jazz, major, false, "Cmaj7 C#dim7 Dm7 G7 Cmaj7" },
    Progression { jazz, major, false, "Cmaj7 Gm7 C7 Fmaj7 Fm7 Bb7 Cmaj7" },
    Progression { jazz, minor, false, "Bm7b5 E7 Am7 Bm7b5 E7 Am7" },
    Progression { jazz, minor, false, "Am7 Dm7 G7 Cmaj7 Fmaj7 Bm7b5 E7 Am7" }
};

// Written before the weights were chosen and not used to adjust them.
constexpr std::array heldOut {
    Progression { basic, major, false, "C F C G C F G C" },
    Progression { basic, major, false, "C Em Am F Dm G7 C" },
    Progression { basic, minor, false, "Am E7 Am Dm Am E7 Am" },
    Progression { basic, minor, false, "Am E7 Am G C G Am E7 Am" },
    Progression { pop, major, false, "C D7 F C D7 F C" },
    Progression { pop, major, false, "F C G Am F C G Am" },
    Progression { pop, major, false, "C Bm7b5 E7 Am Gm7 C7 F G C" },
    Progression { pop, major, false, "Dm7 Em7 Fmaj7 G Dm7 Em7 Fmaj7 G C" },
    Progression { pop, major, false, "F Em Dm C F Em Dm C" },
    Progression { pop, major, false, "C Am7 F G7sus4 G7 C" },
    Progression { pop, major, true, "C G F Fm C G F Fm C" },
    Progression { pop, major, false, "Fmaj7 F#dim7 G E7 Am7 D7 Dm7 G7 C" },
    Progression { pop, minor, false, "F G Am F G Am F G Am" },
    Progression { pop, minor, false, "Am Dm G C F Bm7b5 E7 Am" },
    Progression { rock, major, false, "C F G F C F G F C" },
    Progression { rock, major, true, "C F Bb F C F Bb F C" },
    Progression { rock, major, false, "G F C G F C G F C" },
    Progression { rock, minor, false, "Am C G D Am C G D Am" },
    Progression { rock, minor, false, "Am F C G Am F C E7 Am" },
    Progression { jazz, major, false, "Cmaj7 D7 Dm7 G7 Cmaj7" },
    Progression { jazz, major, false, "E7 A7 D7 G7 Cmaj7 Am7 Dm7 G7 Cmaj7" },
    Progression { jazz, major, false, "Cmaj7 Fmaj7 Em7 A7 Dm7 G7 Cmaj7" },
    Progression { jazz, major, true, "Dm7 Db7 Cmaj7 Dm7 Db7 Cmaj7" },
    Progression { jazz, minor, false, "Am7 D7 Gmaj7 Cmaj7 Bm7b5 E7 Am7" },
    Progression { jazz, minor, false, "Am7 Dm7 Am7 A7 Dm7 Am7 F7 E7 Am7" }
};

[[noreturn]] void fail(const std::string& message)
{
    std::cerr << message << '\n';
    std::exit(EXIT_FAILURE);
}

ChordResult parse(const std::string& text, const int transpose)
{
    constexpr std::array naturals { 9, 11, 0, 2, 4, 5, 7 };
    const auto readPitch = [&](std::size_t& position)
    {
        auto pitch = naturals[static_cast<std::size_t>(text[position++] - 'A')];
        if (position < text.size() && text[position] == '#') { ++pitch; ++position; }
        else if (position < text.size() && text[position] == 'b') { --pitch; ++position; }
        return (pitch + transpose + 12) % 12;
    };

    struct Suffix { std::string_view text; ChordQuality quality; std::array<int, 4> notes; };
    constexpr std::array suffixes {
        Suffix { "", ChordQuality::major, { 0, 4, 7, 7 } },
        Suffix { "m", ChordQuality::minor, { 0, 3, 7, 7 } },
        Suffix { "7", ChordQuality::dominant7, { 0, 4, 7, 10 } },
        Suffix { "maj7", ChordQuality::major7, { 0, 4, 7, 11 } },
        Suffix { "m7", ChordQuality::minor7, { 0, 3, 7, 10 } },
        Suffix { "m7b5", ChordQuality::halfDiminished7, { 0, 3, 6, 10 } },
        Suffix { "dim7", ChordQuality::diminished7, { 0, 3, 6, 9 } },
        Suffix { "7sus4", ChordQuality::dominant7Sus4, { 0, 5, 7, 10 } }
    };

    std::size_t position = 0;
    const auto root = readPitch(position);
    const auto slash = text.find('/');
    const auto name = text.substr(position, slash == std::string::npos ? slash : slash - position);
    auto bass = root;
    if (slash != std::string::npos)
    {
        position = slash + 1;
        bass = readPitch(position);
    }
    for (const auto& suffix : suffixes)
    {
        if (suffix.text != name)
            continue;
        std::uint16_t mask = 0;
        for (const auto note : suffix.notes)
            mask |= static_cast<std::uint16_t>(1u << ((root + note) % 12));
        return { root, bass, suffix.quality, mask, 1.0f };
    }
    fail("Unknown chord in test data: " + text);
}

// C, C7 and Cmaj7 count as the same answer, as do Cm and Cm7, but C and Cm do not.
bool sameChord(const ChordResult& left, const ChordResult& right)
{
    const auto third = [](const ChordResult& chord)
    {
        const auto has = [&](const int interval)
        {
            return (chord.pitchClassMask & (1u << ((chord.root + interval) % 12))) != 0;
        };
        return has(4) ? 4 : has(3) ? (has(7) ? 3 : 2) : 0;
    };
    return left.root == right.root && third(left) == third(right);
}

struct Tally
{
    int total = 0;
    int first = 0;
    int topThree = 0;
    int listed = 0;
    int keyTotal = 0;
    int keyRight = 0;

    [[nodiscard]] static double percent(const int part, const int whole)
    {
        return whole == 0 ? 0.0 : 100.0 * part / whole;
    }
};

template <typename Progressions>
Tally measure(const Progressions& progressions, const bool automaticKey, const bool verbose)
{
    Tally tally;
    for (const auto& progression : progressions)
    {
        for (int transpose = 0; transpose < 12; ++transpose)
        {
            std::vector<ChordResult> chords;
            std::istringstream stream { std::string(progression.chords) };
            for (std::string name; stream >> name;)
                chords.push_back(parse(name, transpose));

            const chording::KeySignature written {
                (transpose + (progression.mode == major ? 0 : 9)) % 12, progression.mode, 1.0f };
            const auto whole = HarmonyAdvisor::estimateKey(chords);
            ++tally.keyTotal;
            if (whole.root == written.root && whole.mode == written.mode)
                ++tally.keyRight;
            else if (verbose && transpose == 0)
                std::cout << "  key miss: " << progression.chords << " -> " << whole.root
                          << (whole.mode == major ? " major\n" : " minor\n");

            for (std::size_t next = 1; next < chords.size(); ++next)
            {
                const std::vector<ChordResult> history(chords.begin(),
                                                       chords.begin() + static_cast<std::ptrdiff_t>(next));
                const auto key = automaticKey ? HarmonyAdvisor::estimateKey(history) : written;
                const auto suggestions = HarmonyAdvisor::suggest(
                    history.back(), key, progression.style, Mood::neutral, progression.borrowed, history);
                const auto found = std::ranges::find_if(suggestions, [&](const auto& suggestion)
                {
                    return sameChord(suggestion.chord, chords[next]);
                }) - suggestions.begin();
                ++tally.total;
                tally.first += found < 1;
                tally.topThree += found < 3;
                tally.listed += found < 6;
                if (verbose && transpose == 0 && found >= 3)
                {
                    std::cout << (found < 6 ? "  low : " : "  miss: ") << progression.chords << " @" << next << " want "
                              << chording::ChordDetector::format(chords[next], true) << " got";
                    for (const auto& suggestion : suggestions)
                        std::cout << ' ' << chording::ChordDetector::format(suggestion.chord, true)
                                  << '(' << suggestion.score << ')';
                    std::cout << '\n';
                }
            }
        }
    }
    return tally;
}

void report(const char* name, const Tally& tally)
{
    std::cout << name << ": 1st " << Tally::percent(tally.first, tally.total)
              << "%, top 3 " << Tally::percent(tally.topThree, tally.total)
              << "%, listed " << Tally::percent(tally.listed, tally.total)
              << "%, key " << Tally::percent(tally.keyRight, tally.keyTotal) << "%\n";
}
}

int main(const int argumentCount, char** arguments)
{
    const auto verbose = argumentCount > 1 && std::string_view(arguments[1]) == "--verbose";
    report("tuning,   fixed key", measure(tuning, false, verbose));
    report("tuning,   auto key ", measure(tuning, true, false));
    const auto fixed = measure(heldOut, false, false);
    const auto automatic = measure(heldOut, true, false);
    report("held out, fixed key", fixed);
    report("held out, auto key ", automatic);

    // A few points below the measured values, to leave room for adjusting weights.
    // Before the ranking looked at context, these were 60, 88 and 55.
    if (Tally::percent(fixed.topThree, fixed.total) < 78.0
        || Tally::percent(fixed.listed, fixed.total) < 88.0
        || Tally::percent(automatic.topThree, automatic.total) < 69.0
        || Tally::percent(automatic.keyRight, automatic.keyTotal) < 80.0)
        fail("Suggestion accuracy dropped");
    return EXIT_SUCCESS;
}
