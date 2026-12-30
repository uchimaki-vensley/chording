#pragma once

#include "ChordDetector.h"

#include <cstdint>
#include <span>
#include <vector>

namespace chording
{
// Turns a chord progression into a Standard MIDI File: one chord per 4/4 bar.
class ProgressionMidi
{
public:
    static constexpr int ticksPerQuarter = 480;
    static constexpr int ticksPerChord = ticksPerQuarter * 4;

    // MIDI notes in ascending order: the bass below, then the chord in close position.
    // The inversion is the one that moves least from the previous voicing.
    [[nodiscard]] static std::vector<int> voice(const ChordResult& chord,
                                                std::span<const int> previous = {});
    // The bytes of a .mid file; empty when no chord in the progression is valid.
    [[nodiscard]] static std::vector<std::uint8_t> write(std::span<const ChordResult> progression);
};
} // namespace chording
