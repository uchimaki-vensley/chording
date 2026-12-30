#include "ProgressionMidi.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <string_view>

namespace chording
{
namespace
{
constexpr int lowestBass = 36;  // Two octaves below middle C
constexpr int lowestUpper = 55; // The chord starts between G and the F# above it
constexpr int middleC = 60;

void appendBigEndian(std::vector<std::uint8_t>& bytes, const std::uint32_t value, const int count)
{
    for (int shift = (count - 1) * 8; shift >= 0; shift -= 8)
        bytes.push_back(static_cast<std::uint8_t>((value >> shift) & 0xffu));
}

void appendDelta(std::vector<std::uint8_t>& bytes, const std::uint32_t ticks)
{
    for (int shift = 21; shift > 0; shift -= 7)
        if ((ticks >> shift) != 0)
            bytes.push_back(static_cast<std::uint8_t>(((ticks >> shift) & 0x7fu) | 0x80u));
    bytes.push_back(static_cast<std::uint8_t>(ticks & 0x7fu));
}

void appendText(std::vector<std::uint8_t>& bytes, const std::string_view text)
{
    bytes.insert(bytes.end(), text.begin(), text.end());
}

int movement(const std::vector<int>& notes, const std::span<const int> previous)
{
    // Without a previous chord, stay around middle C.
    if (previous.size() < 2)
        return std::abs(notes.front() - middleC);
    auto total = 0;
    const auto upper = previous.subspan(1);
    for (const auto note : notes)
    {
        auto nearest = std::numeric_limits<int>::max();
        for (const auto other : upper)
            nearest = std::min(nearest, std::abs(note - other));
        total += nearest;
    }
    return total;
}
} // namespace

std::vector<int> ProgressionMidi::voice(const ChordResult& chord, const std::span<const int> previous)
{
    const auto mask = ChordDetector::pitchClassMaskFor(chord.root, chord.quality);
    if (mask == 0)
        return {};

    std::vector<int> best;
    auto leastMovement = std::numeric_limits<int>::max();
    for (int start = lowestUpper; start < lowestUpper + 12; ++start)
    {
        if ((mask & (1u << (start % 12))) == 0)
            continue;
        std::vector<int> notes;
        for (int note = start; note < start + 12; ++note)
            if ((mask & (1u << (note % 12))) != 0)
                notes.push_back(note);
        const auto distance = movement(notes, previous);
        if (distance < leastMovement)
        {
            leastMovement = distance;
            best = std::move(notes);
        }
    }

    const auto bass = chord.bass >= 0 && chord.bass < 12 ? chord.bass : chord.root;
    best.insert(best.begin(), lowestBass + bass);
    return best;
}

std::vector<std::uint8_t> ProgressionMidi::write(const std::span<const ChordResult> progression)
{
    constexpr std::uint8_t velocity = 90;
    constexpr std::string_view trackName = "Chording";

    std::vector<std::uint8_t> track { 0x00, 0xff, 0x03, static_cast<std::uint8_t>(trackName.size()) };
    appendText(track, trackName);

    std::vector<int> previous;
    for (const auto& chord : progression)
    {
        auto notes = voice(chord, previous);
        if (notes.empty())
            continue;
        for (const auto note : notes)
        {
            appendDelta(track, 0);
            track.insert(track.end(), { 0x90, static_cast<std::uint8_t>(note), velocity });
        }
        for (std::size_t index = 0; index < notes.size(); ++index)
        {
            appendDelta(track, index == 0 ? ticksPerChord : 0);
            track.insert(track.end(), { 0x80, static_cast<std::uint8_t>(notes[index]), 0 });
        }
        previous = std::move(notes);
    }
    if (previous.empty())
        return {};
    track.insert(track.end(), { 0x00, 0xff, 0x2f, 0x00 });

    std::vector<std::uint8_t> file;
    appendText(file, "MThd");
    appendBigEndian(file, 6, 4);
    appendBigEndian(file, 0, 2);
    appendBigEndian(file, 1, 2);
    appendBigEndian(file, ticksPerQuarter, 2);
    appendText(file, "MTrk");
    appendBigEndian(file, static_cast<std::uint32_t>(track.size()), 4);
    file.insert(file.end(), track.begin(), track.end());
    return file;
}
} // namespace chording
