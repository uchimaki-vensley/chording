#include "ProgressionCatalog.h"

#include <algorithm>
#include <tuple>

namespace chording
{
namespace
{
using Q = ChordQuality;

struct Step
{
    int interval = -1; // Semitones above the tonic.
    Q quality = Q::none;
    int bass = -1;     // Semitones above the tonic; -1 for root position.
};

struct Alteration
{
    std::size_t step = 0;
    Step replacement;
    std::u8string_view effect;
};

struct Entry
{
    std::u8string_view name;
    ScaleMode mode;
    std::array<Step, 8> steps;
    std::array<Step, 3> follow; // Where it usually goes; empty when it repeats.
    std::array<Alteration, 2> alterations;
};

// Earlier entries win a tie, so the best-known names come first.
constexpr std::array catalog {
    Entry { u8"王道進行", ScaleMode::major,
            { { { 5, Q::major }, { 7, Q::major }, { 4, Q::minor }, { 9, Q::minor } } },
            { { { 2, Q::minor }, { 7, Q::dominant7 }, { 0, Q::major } } },
            { { { 2, { 4, Q::dominant7 }, u8"切なさが強まる" },
                { 1, { 7, Q::major, 5 }, u8"ベースを残して浮遊感" } } } },
    Entry { u8"カノン進行", ScaleMode::major,
            { { { 0, Q::major }, { 7, Q::major }, { 9, Q::minor }, { 4, Q::minor },
                { 5, Q::major }, { 0, Q::major }, { 5, Q::major }, { 7, Q::major } } },
            {},
            { { { 1, { 7, Q::major, 11 }, u8"ベースが順に下がる" },
                { 6, { 2, Q::minor }, u8"終わりが柔らかくなる" } } } },
    Entry { u8"小室進行", ScaleMode::major,
            { { { 9, Q::minor }, { 5, Q::major }, { 7, Q::major }, { 0, Q::major } } },
            {},
            { { { 1, { 2, Q::minor }, u8"出だしが柔らかくなる" },
                { 3, { 0, Q::major, 4 }, u8"着地をぼかして次へつなぐ" } } } },
    Entry { u8"丸サ進行", ScaleMode::major,
            { { { 5, Q::major7 }, { 4, Q::dominant7 }, { 9, Q::minor7 }, { 0, Q::dominant7 } } },
            {},
            { { { 1, { 4, Q::dominant7Flat9 }, u8"大人っぽい緊張感" },
                { 3, { 7, Q::minor7 }, u8"なめらかに頭へ戻る" } } } },
    Entry { u8"ポップパンク進行", ScaleMode::major,
            { { { 0, Q::major }, { 7, Q::major }, { 9, Q::minor }, { 5, Q::major } } },
            {},
            { { { 3, { 5, Q::minor }, u8"切ない余韻になる" },
                { 1, { 7, Q::major, 11 }, u8"ベースが順に下がる" } } } },
    Entry { u8"50s進行", ScaleMode::major,
            { { { 0, Q::major }, { 9, Q::minor }, { 5, Q::major }, { 7, Q::major } } },
            {},
            { { { 3, { 7, Q::suspended4 }, u8"着地の前にタメを作る" },
                { 2, { 5, Q::minor }, u8"切なさを混ぜる" } } } },
    Entry { u8"4561進行", ScaleMode::major,
            { { { 5, Q::major }, { 7, Q::major }, { 9, Q::minor }, { 0, Q::major } } },
            {},
            { { { 3, { 0, Q::major, 4 }, u8"着地をぼかして次へつなぐ" },
                { 0, { 2, Q::minor }, u8"出だしが柔らかくなる" } } } },
    Entry { u8"イチロクニーゴー", ScaleMode::major,
            { { { 0, Q::major }, { 9, Q::minor }, { 2, Q::minor }, { 7, Q::dominant7 } } },
            {},
            { { { 1, { 9, Q::dominant7 }, u8"次へ強く向かう" },
                { 0, { 4, Q::minor }, u8"頭の着地をぼかす" } } } },
    Entry { u8"逆循環", ScaleMode::major,
            { { { 2, Q::minor }, { 7, Q::dominant7 }, { 0, Q::major }, { 9, Q::minor } } },
            {},
            { { { 3, { 9, Q::dominant7 }, u8"頭へ強く戻る" },
                { 1, { 1, Q::dominant7 }, u8"裏コードで半音の下降" } } } },
    Entry { u8"枯葉進行", ScaleMode::major,
            { { { 2, Q::minor }, { 7, Q::dominant7 }, { 0, Q::major }, { 5, Q::major },
                { 11, Q::halfDiminished7 }, { 4, Q::dominant7 }, { 9, Q::minor } } },
            {},
            { { { 5, { 4, Q::dominant7Flat9 }, u8"大人っぽい緊張感" },
                { 1, { 1, Q::dominant7 }, u8"裏コードで半音の下降" } } } },
    Entry { u8"ツーファイブワン", ScaleMode::major,
            { { { 2, Q::minor }, { 7, Q::dominant7 }, { 0, Q::major } } },
            { { { 9, Q::minor } } },
            { { { 1, { 1, Q::dominant7 }, u8"裏コードで半音の下降" },
                { 0, { 2, Q::dominant7 }, u8"明るく押し上げる" } } } },
    Entry { u8"バックドア進行", ScaleMode::major,
            { { { 5, Q::minor }, { 10, Q::dominant7 }, { 0, Q::major } } },
            { { { 9, Q::minor } } },
            { { { 0, { 2, Q::halfDiminished7 }, u8"より陰のある入り" },
                { 2, { 4, Q::minor }, u8"着地を先延ばしにする" } } } },
    Entry { u8"サブドミナントマイナー終止", ScaleMode::major,
            { { { 5, Q::major }, { 5, Q::minor }, { 0, Q::major } } },
            { { { 9, Q::minor } } },
            { { { 1, { 10, Q::dominant7 }, u8"明るめの切なさになる" },
                { 1, { 2, Q::halfDiminished7 }, u8"より陰のある響き" } } } },
    Entry { u8"アンダルシア進行", ScaleMode::minor,
            { { { 0, Q::minor }, { 10, Q::major }, { 8, Q::major }, { 7, Q::dominant7 } } },
            {},
            { { { 3, { 7, Q::minor }, u8"緊張が和らぐ" },
                { 2, { 8, Q::dominant7 }, u8"半音下へ強く落ちる" } } } },
    Entry { u8"マイナーツーファイブワン", ScaleMode::minor,
            { { { 2, Q::halfDiminished7 }, { 7, Q::dominant7 }, { 0, Q::minor } } },
            { { { 8, Q::major } } },
            { { { 2, { 0, Q::major }, u8"最後だけ明るく終わる" },
                { 1, { 7, Q::dominant7Flat9 }, u8"緊張が強まる" } } } }
};

template <std::size_t size>
std::size_t lengthOf(const std::array<Step, size>& steps) noexcept
{
    return static_cast<std::size_t>(std::ranges::find_if(steps,
        [](const Step& step) { return step.interval < 0; }) - steps.begin());
}

enum class Third : std::uint8_t { other, major, dominant, minor, diminished };

// The chord without its extensions, read from its notes.
Third thirdOf(const Q quality) noexcept
{
    const auto notes = ChordDetector::pitchClassMaskFor(0, quality);
    const auto has = [notes](const int interval) { return (notes & (1u << interval)) != 0; };
    if (has(4))
        return has(10) ? Third::dominant : has(7) ? Third::major : Third::other;
    if (has(3))
        return has(7) ? Third::minor : Third::diminished;
    return Third::other;
}

bool plays(const ChordResult& chord, const Step& step, const int tonic) noexcept
{
    if (chord.root != (tonic + step.interval) % 12)
        return false;
    // Suspended chords only match a step that asks for them.
    const auto played = thirdOf(chord.quality);
    const auto expected = thirdOf(step.quality);
    if (played == Third::other || expected == Third::other)
        return chord.quality == step.quality;
    if (played == expected)
        return true;
    // V and V7 are interchangeable, but I and I7 are not.
    const auto isMajor = [](const Third third) { return third == Third::major || third == Third::dominant; };
    return isMajor(played) && isMajor(expected) && step.interval != 0;
}

ChordResult chordOn(const Step& step, const int tonic, const bool sevenths) noexcept
{
    auto quality = step.quality;
    if (sevenths && quality == Q::major)
        quality = step.interval == 7 && step.bass < 0 ? Q::dominant7 : step.bass < 0 ? Q::major7 : Q::major;
    else if (sevenths && quality == Q::minor)
        quality = Q::minor7;
    else if (! sevenths && quality == Q::major7)
        quality = Q::major;
    else if (! sevenths && quality == Q::minor7)
        quality = Q::minor;
    const auto root = (tonic + step.interval) % 12;
    const auto bass = step.bass < 0 ? root : (tonic + step.bass) % 12;
    return { root, bass, quality, ChordDetector::pitchClassMaskFor(root, quality), 1.0f };
}

struct Fit
{
    std::size_t matched = 0;
    std::size_t position = 0;
    int altered = 0;
    bool complete = false;
    bool preferred = false;
    bool fromStart = false; // The first chord that agrees is the first of the progression.

    [[nodiscard]] auto rank() const noexcept
    {
        return std::tuple(complete, matched, -altered, preferred, fromStart);
    }
};

// How the end of the history lines up with the progression.
Fit fit(const std::span<const ChordResult> played, const Entry& entry, const int tonic,
        const bool preferred) noexcept
{
    const auto body = lengthOf(entry.steps);
    const auto follow = lengthOf(entry.follow);
    // Counts back from the last chord. Returns how many chords agree.
    const auto matchBack = [&](const std::size_t position, const bool loops, int& altered)
    {
        std::size_t matched = 0;
        altered = 0;
        while (matched < played.size() && (loops || matched <= position))
        {
            const auto index = loops ? (position + body - matched % body) % body : position - matched;
            const auto& chord = played[played.size() - 1 - matched];
            const auto& step = index < body ? entry.steps[index] : entry.follow[index - body];
            if (! plays(chord, step, tonic))
            {
                const auto changed = std::ranges::any_of(entry.alterations, [&](const Alteration& item)
                {
                    return item.step == index && item.replacement.interval >= 0
                        && plays(chord, item.replacement, tonic);
                });
                // More than one change makes it another progression.
                if (! changed || (altered + 1) * static_cast<int>(body) > static_cast<int>(matched + body))
                    break;
                ++altered;
            }
            ++matched;
        }
        return matched;
    };

    Fit best;
    const auto consider = [&](const Fit& candidate)
    {
        if (candidate.rank() > best.rank())
            best = candidate;
    };
    for (std::size_t position = 0; position < body; ++position)
    {
        int altered = 0;
        if (const auto matched = matchBack(position, true, altered); matched >= body)
            consider({ matched, position, altered, true, preferred, matched % body == (position + 1) % body });
    }
    // From its first chord on, up to the chords that usually follow.
    for (std::size_t position = 2; position < body + follow; ++position)
    {
        int altered = 0;
        if (const auto matched = matchBack(position, false, altered); matched == position + 1)
            consider({ matched, position, altered, matched >= body, preferred, true });
    }
    return best;
}
} // namespace

ProgressionMatch ProgressionCatalog::find(const std::span<const ChordResult> history, const KeySignature key,
                                          const std::u8string_view previous)
{
    // Repeats and inversions of the same chord are one step of the progression.
    std::vector<ChordResult> played;
    for (const auto& chord : history)
    {
        if (! chord.isValid())
            continue;
        if (! played.empty() && played.back().root == chord.root
            && thirdOf(played.back().quality) == thirdOf(chord.quality))
            played.back() = chord;
        else
            played.push_back(chord);
    }

    constexpr std::size_t rememberedFor = 4;
    for (std::size_t since = 0; since <= rememberedFor && since + 3 <= played.size(); ++since)
    {
        const auto recent = std::span<const ChordResult>(played).first(played.size() - since);
        const Entry* entry = nullptr;
        Fit best;
        int tonic = 0;
        for (const auto& candidate : catalog)
        {
            // A minor key shares its chords with the major key three semitones up.
            const auto candidateTonic = candidate.mode == key.mode ? key.root
                : (key.root + (key.mode == ScaleMode::minor ? 3 : 9)) % 12;
            const auto found = fit(recent, candidate, candidateTonic, candidate.name == previous);
            if (found.matched == 0 || (since > 0 && ! found.complete) || found.rank() <= best.rank())
                continue;
            entry = &candidate;
            best = found;
            tonic = candidateTonic;
        }
        if (entry == nullptr)
            continue;

        const auto tail = recent.last(std::min(best.matched, recent.size()));
        const auto sevenths = std::ranges::any_of(tail, [](const ChordResult& chord)
        {
            // Sevenths on dominants are common among triads and say nothing about the rest.
            const auto notes = ChordDetector::pitchClassMaskFor(0, chord.quality);
            const auto third = thirdOf(chord.quality);
            return (third == Third::major && (notes & (1u << 11)) != 0)
                || (third == Third::minor && (notes & (1u << 10)) != 0);
        });

        ProgressionMatch match;
        match.name = entry->name;
        const auto body = lengthOf(entry->steps);
        const auto follow = lengthOf(entry->follow);
        for (std::size_t index = 0; index < body + follow; ++index)
            match.chords.push_back(chordOn(index < body ? entry->steps[index] : entry->follow[index - body],
                                           tonic, sevenths));
        const auto written = match.chords;
        // Show the chords of the current pass the way they were played.
        for (std::size_t back = 0; back < tail.size() && back <= best.position; ++back)
            match.chords[best.position - back] = tail[tail.size() - 1 - back];

        match.repeatLength = body;
        match.position = best.position;
        match.complete = best.complete;
        match.altered = best.altered > 0;
        match.chordsSince = since;
        if (since == 0)
            match.next = best.position + 1 < match.chords.size() ? static_cast<int>(best.position + 1)
                : best.position + 1 == body ? 0 : -1;
        for (const auto& item : entry->alterations)
        {
            const auto replacement = chordOn(item.replacement, tonic, sevenths);
            // Not worth suggesting what was just played.
            const auto& shown = match.chords[item.step];
            if (shown.root == replacement.root && shown.quality == replacement.quality
                && shown.bass == replacement.bass)
                continue;
            match.variations.push_back({ written[item.step], replacement, item.effect });
        }
        return match;
    }
    return {};
}
} // namespace chording
