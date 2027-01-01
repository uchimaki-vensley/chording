#include "MelodyPhrase.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace chording
{
namespace
{
constexpr double shortestNoteMs = 80.0;

double weightOf(const MelodyNote& note) noexcept
{
    return std::clamp(note.lengthMs, shortestNoteMs, 2000.0);
}
} // namespace

void MelodyPhrase::noteOn(const int note, double timeMs)
{
    timeMs -= skippedMs_;
    // Keys pressed together are a chord, not a line: only the top note counts.
    constexpr double togetherMs = 35.0;
    if (! notes_.empty())
    {
        auto& last = notes_.back();
        if (held_ && last.note == note)
            return;
        if (held_ && timeMs - last.startMs < togetherMs)
        {
            last.note = std::max(last.note, note);
            return;
        }
        if (held_)
            last.lengthMs = timeMs - last.startMs;
        else if (const auto pause = timeMs - (last.startMs + last.lengthMs); pause >= longPauseMs)
        {
            skippedMs_ += pause;
            timeMs -= pause;
        }
    }
    if (notes_.size() == maximumNotes)
        notes_.erase(notes_.begin());
    notes_.push_back({ note, timeMs, 0.0 });
    held_ = true;
}

void MelodyPhrase::release(double timeMs) noexcept
{
    timeMs -= skippedMs_;
    if (held_ && ! notes_.empty())
        notes_.back().lengthMs = std::max(1.0, timeMs - notes_.back().startMs);
    held_ = false;
}

void MelodyPhrase::clear() noexcept
{
    notes_.clear();
    held_ = false;
    skippedMs_ = 0.0;
}

KeySignature MelodyPhrase::estimateKey(const std::span<const MelodyNote> notes,
                                       const KeySignature* const surrounding) noexcept
{
    if (notes.empty())
        return surrounding != nullptr ? *surrounding : KeySignature {};

    // Krumhansl and Kessler's ratings of how well each note fits a key.
    constexpr std::array<double, 12> majorProfile {
        6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88
    };
    constexpr std::array<double, 12> minorProfile {
        6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17
    };
    const auto surroundingBonus = surrounding != nullptr ? 0.2 + 0.25 * surrounding->confidence : 0.0;
    constexpr auto finalTonicBonus = 0.15;

    std::array<double, 12> heard {};
    for (const auto& note : notes)
        heard[static_cast<std::size_t>(note.note % 12)] += weightOf(note);

    const auto correlation = [&](const std::array<double, 12>& profile, const std::size_t root)
    {
        auto meanHeard = 0.0;
        auto meanProfile = 0.0;
        for (std::size_t pitch = 0; pitch < 12; ++pitch)
        {
            meanHeard += heard[pitch] / 12.0;
            meanProfile += profile[pitch] / 12.0;
        }
        auto product = 0.0;
        auto heardSquares = 0.0;
        auto profileSquares = 0.0;
        for (std::size_t pitch = 0; pitch < 12; ++pitch)
        {
            const auto h = heard[(pitch + root) % 12] - meanHeard;
            const auto p = profile[pitch] - meanProfile;
            product += h * p;
            heardSquares += h * h;
            profileSquares += p * p;
        }
        return heardSquares > 0.0 ? product / std::sqrt(heardSquares * profileSquares) : 0.0;
    };

    KeySignature best;
    auto bestScore = -std::numeric_limits<double>::infinity();
    auto secondScore = bestScore;
    for (const auto mode : { ScaleMode::major, ScaleMode::minor })
    {
        for (int root = 0; root < 12; ++root)
        {
            auto score = correlation(mode == ScaleMode::major ? majorProfile : minorProfile,
                                     static_cast<std::size_t>(root));
            if (notes.back().note % 12 == root)
                score += finalTonicBonus;
            if (surrounding != nullptr && surrounding->root == root && surrounding->mode == mode)
                score += surroundingBonus;
            if (score > bestScore)
            {
                secondScore = bestScore;
                bestScore = score;
                best = { root, mode, 0.0f };
            }
            else
                secondScore = std::max(secondScore, score);
        }
    }
    best.confidence = std::clamp(static_cast<float>((bestScore - secondScore) * 4.0), 0.0f, 1.0f);
    return best;
}

std::vector<MelodySegment> MelodyPhrase::split(const std::span<const MelodyNote> notes, const int chordCount)
{
    if (notes.empty())
        return {};

    constexpr double typicalBarMs = 2000.0;
    const auto start = notes.front().startMs;
    const auto duration = std::max(shortestNoteMs,
        notes.back().startMs + std::max(notes.back().lengthMs, shortestNoteMs) - start);
    const auto wanted = chordCount > 0 ? chordCount
        : std::max(2, static_cast<int>(std::lround(std::min(duration / typicalBarMs, 100.0))));
    const auto count = std::min(static_cast<std::size_t>(std::min(wanted, maximumChords)), notes.size());

    std::vector<MelodySegment> segments(count);
    std::size_t first = 0;
    for (std::size_t index = 0; index < count; ++index)
    {
        auto& segment = segments[index];
        segment.firstNote = first;
        auto end = notes.size();
        if (index + 1 < count)
        {
            // The next part begins on the note nearest to an even division, leaving
            // at least one note for each part after it.
            const auto boundary = start + duration * static_cast<double>(index + 1) / static_cast<double>(count);
            const auto last = notes.size() - (count - index - 1);
            end = first + 1;
            for (auto note = end; note <= last; ++note)
                if (std::abs(notes[note].startMs - boundary) < std::abs(notes[end].startMs - boundary))
                    end = note;
        }
        segment.noteCount = end - first;
        for (auto note = first; note < end; ++note)
            // The note under the chord change is heard most clearly against the chord.
            segment.weights[static_cast<std::size_t>(notes[note].note % 12)]
                += static_cast<float>(weightOf(notes[note]) * (note == first ? 1.5 : 1.0));
        first = end;
    }
    return segments;
}
} // namespace chording
