#pragma once

#include <array>
#include <cstdint>
#include <initializer_list>
#include <string>

namespace chording
{
enum class ChordQuality : std::uint8_t
{
    none,
    power,
    major,
    minor,
    diminished,
    augmented,
    suspended2,
    suspended4,
    major6,
    minor6,
    dominant7,
    major7,
    minor7,
    minorMajor7,
    diminished7,
    halfDiminished7,
    add9,
    dominant9,
    major9,
    minor9,
    dominant11,
    dominant13,
    majorFlat5,
    dominant7Flat5,
    dominant7Sharp5,
    dominant7Flat9,
    dominant7Sharp9,
    dominant7Sharp11,
    dominant7Flat13,
    // Saved projects store these values as numbers, so new ones go at the end.
    dominant7Sus4,
    dominant9Sus4,
    major69,
    minorAdd9,
    minor11,
    minor13,
    minor69,
    major13,
    major9Sharp11,
    minor7Add11,
    major7Add13,
    major7Sharp11,
    dominant7Add13
};

struct ChordResult
{
    int root = -1;
    int bass = -1;
    ChordQuality quality = ChordQuality::none;
    std::uint16_t pitchClassMask = 0;
    float confidence = 0.0f;

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] bool operator==(const ChordResult& other) const noexcept;
    [[nodiscard]] bool operator!=(const ChordResult& other) const noexcept;
};

class ChordDetector
{
public:
    [[nodiscard]] static ChordResult detect(std::uint16_t pitchClassMask,
                                            int bassPitchClass) noexcept;
    [[nodiscard]] static std::array<ChordResult, 3> detectAlternatives(
        std::uint16_t pitchClassMask, int bassPitchClass) noexcept;
    // All pitch classes of the chord, or 0 for an invalid root or quality.
    [[nodiscard]] static std::uint16_t pitchClassMaskFor(int root, ChordQuality quality) noexcept;
    [[nodiscard]] static std::string format(const ChordResult& chord,
                                            bool preferFlats);
    // What follows the root in a chord name, such as "m7b5".
    [[nodiscard]] static std::string qualitySuffix(ChordQuality quality);
    [[nodiscard]] static std::string pitchClassName(int pitchClass,
                                                    bool preferFlats);
};
} // namespace chording
