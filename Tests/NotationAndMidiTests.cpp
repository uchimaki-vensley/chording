#include "NoteSpelling.h"
#include "ProgressionMidi.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>

namespace
{
using chording::ChordDetector;
using chording::ChordQuality;
using chording::ChordResult;
using chording::KeySignature;
using chording::Notation;
using chording::NoteSpelling;
using chording::ProgressionMidi;
using chording::ScaleMode;

template <typename Value>
void expectEqual(const Value& expected, const Value& actual, const std::string& label)
{
    if (expected == actual)
        return;
    std::cerr << label;
    if constexpr (std::is_same_v<Value, std::string>)
        std::cerr << ": expected " << expected << ", got " << actual;
    std::cerr << '\n';
    std::exit(EXIT_FAILURE);
}

ChordResult chord(const int root, const ChordQuality quality, const int bass = -1)
{
    return { root, bass < 0 ? root : bass, quality, ChordDetector::pitchClassMaskFor(root, quality), 1.0f };
}

// The chord name followed by its notes from the root up.
std::string spell(const NoteSpelling& spelling, const ChordResult& item)
{
    auto text = spelling.chord(item) + ":";
    for (int interval = 0; interval < 12; ++interval)
        if (const auto pitch = (item.root + interval) % 12; (item.pitchClassMask & (1u << pitch)) != 0)
            text += " " + spelling.note(pitch, item);
    return text;
}

void testSpelling()
{
    using Q = ChordQuality;
    constexpr KeySignature c { 0, ScaleMode::major, 1.0f };
    constexpr KeySignature f { 5, ScaleMode::major, 1.0f };
    constexpr KeySignature aFlat { 8, ScaleMode::major, 1.0f };
    constexpr KeySignature e { 4, ScaleMode::major, 1.0f };
    constexpr KeySignature aMinor { 9, ScaleMode::minor, 1.0f };
    constexpr KeySignature cMinor { 0, ScaleMode::minor, 1.0f };

    struct Case { KeySignature key; ChordResult chord; const char* expected; };
    const std::vector<Case> cases {
        { f, chord(10, Q::major), "Bb: Bb D F" },
        { f, chord(0, Q::dominant7, 10), "C7/Bb: C E G Bb" },
        { f, chord(9, Q::dominant7), "A7: A C# E G" },
        { aFlat, chord(1, Q::major7), "Dbmaj7: Db F Ab C" },
        { e, chord(8, Q::minor7), "G#m7: G# B D# F#" },
        { e, chord(11, Q::major, 3), "B/D#: B D# F#" },
        // One key, both accidentals: secondary dominants are sharp, borrowed chords flat.
        { c, chord(4, Q::dominant7), "E7: E G# B D" },
        { c, chord(5, Q::minor), "Fm: F Ab C" },
        { c, chord(10, Q::major), "Bb: Bb D F" },
        { c, chord(8, Q::major), "Ab: Ab C Eb" },
        { c, chord(1, Q::dominant7), "Db7: Db F Ab B" },
        { c, chord(1, Q::diminished7), "C#dim7: C# E G Bb" },
        { c, chord(6, Q::halfDiminished7), "F#m7b5: F# A C E" },
        { c, chord(8, Q::diminished7), "G#dim7: G# B D F" },
        { c, chord(0, Q::augmented), "Caug: C E G#" },
        { c, chord(7, Q::dominant7Sharp9), "G7#9: G A# B D F" },
        { aMinor, chord(4, Q::dominant7), "E7: E G# B D" },
        { aMinor, chord(8, Q::diminished7), "G#dim7: G# B D F" },
        { cMinor, chord(3, Q::major7), "Ebmaj7: Eb G Bb D" },
        { cMinor, chord(7, Q::dominant7Flat9), "G7b9: G Ab B D F" },
    };
    for (const auto& item : cases)
        expectEqual<std::string>(item.expected, spell({ Notation::automatic, item.key }, item.chord), "Spelling");

    expectEqual<std::string>("A#: A# D F", spell({ Notation::sharps, f }, chord(10, Q::major)), "Fixed sharps");
    expectEqual<std::string>("E7: E Ab B D", spell({ Notation::flats, c }, chord(4, Q::dominant7)), "Fixed flats");
    expectEqual<std::string>("Bb", NoteSpelling(Notation::automatic, f).note(10), "Note without a chord");
    expectEqual<std::string>("--", NoteSpelling(Notation::automatic, f).chord({}), "Invalid chord");

    std::string majors;
    std::string minors;
    for (int root = 0; root < 12; ++root)
    {
        majors += NoteSpelling::tonic(root, ScaleMode::major, Notation::automatic) + " ";
        minors += NoteSpelling::tonic(root, ScaleMode::minor, Notation::automatic) + " ";
    }
    expectEqual<std::string>("C Db D Eb E F F# G Ab A Bb B ", majors, "Major keys");
    expectEqual<std::string>("C C# D Eb E F F# G G# A Bb B ", minors, "Minor keys");

    // Whatever the key and chord, a name must stand for the right pitch and be an everyday one.
    for (int key = 0; key < 12; ++key)
        for (const auto mode : { ScaleMode::major, ScaleMode::minor })
            for (int root = 0; root < 12; ++root)
                for (int quality = 1; quality <= static_cast<int>(Q::minorAdd9); ++quality)
                    for (int pitch = 0; pitch < 12; ++pitch)
                    {
                        const auto name = NoteSpelling(Notation::automatic, { key, mode, 1.0f })
                            .note(pitch, chord(root, static_cast<Q>(quality)));
                        if (name != ChordDetector::pitchClassName(pitch, false))
                            expectEqual(ChordDetector::pitchClassName(pitch, true), name, "Pitch name");
                    }
}

void testDegrees()
{
    using Q = ChordQuality;
    const auto degree = [](const int key, const ScaleMode mode, const ChordResult& item,
                           const Notation notation = Notation::automatic)
    {
        return NoteSpelling(notation, { key, mode, 1.0f }).degree(item);
    };
    struct Case { int interval; Q quality; int bassInterval; const char* expected; };
    const auto check = [&](const ScaleMode mode, const std::vector<Case>& cases)
    {
        // The same progression reads the same in every key.
        for (int key = 0; key < 12; ++key)
            for (const auto& item : cases)
                expectEqual<std::string>(item.expected,
                    degree(key, mode, chord((key + item.interval) % 12, item.quality, (key + item.bassInterval) % 12)),
                    "Degree");
    };
    check(ScaleMode::major, {
        { 0, Q::major, 0, "I" }, { 2, Q::minor7, 2, "IIm7" }, { 4, Q::minor, 4, "IIIm" },
        { 5, Q::major7, 5, "IVmaj7" }, { 7, Q::dominant7, 7, "V7" }, { 9, Q::minor, 9, "VIm" },
        { 11, Q::halfDiminished7, 11, "VIIm7b5" }, { 4, Q::dominant7, 4, "III7" }, { 5, Q::minor, 5, "IVm" },
        { 10, Q::major, 10, "bVII" }, { 8, Q::major, 8, "bVI" }, { 3, Q::major, 3, "bIII" },
        { 1, Q::dominant7, 1, "bII7" }, { 1, Q::diminished7, 1, "#Idim7" }, { 6, Q::halfDiminished7, 6, "#IVm7b5" },
        { 8, Q::diminished7, 8, "#Vdim7" }, { 0, Q::major, 4, "I/III" }, { 7, Q::major, 11, "V/VII" },
        { 7, Q::dominant7, 5, "V7/IV" }, { 2, Q::major, 6, "II/#IV" }, { 10, Q::major, 2, "bVII/II" },
    });
    check(ScaleMode::minor, {
        { 0, Q::minor, 0, "Im" }, { 2, Q::halfDiminished7, 2, "IIm7b5" }, { 3, Q::major, 3, "bIII" },
        { 5, Q::minor, 5, "IVm" }, { 7, Q::dominant7, 7, "V7" }, { 8, Q::major, 8, "bVI" },
        { 10, Q::major, 10, "bVII" }, { 11, Q::diminished7, 11, "VIIdim7" }, { 0, Q::minor, 3, "Im/bIII" },
    });
    expectEqual<std::string>("bVII", degree(0, ScaleMode::major, chord(10, Q::major), Notation::sharps),
                             "Degrees ignore the notation");
    expectEqual<std::string>("", degree(0, ScaleMode::major, {}), "Degree of an invalid chord");

    // Every root, quality and bass must give a numeral that stands for the right semitone.
    const auto semitone = [](std::string text)
    {
        auto offset = 0;
        if (text.front() == 'b' || text.front() == '#')
        {
            offset = text.front() == 'b' ? -1 : 1;
            text.erase(0, 1);
        }
        const std::vector<std::string> names { "I", "", "II", "", "III", "IV", "", "V", "", "VI", "", "VII" };
        const auto found = std::find(names.begin(), names.end(), text);
        expectEqual(true, found != names.end(), "Known numeral " + text);
        return (static_cast<int>(found - names.begin()) + offset + 12) % 12;
    };
    for (const auto mode : { ScaleMode::major, ScaleMode::minor })
        for (int root = 0; root < 12; ++root)
            for (int quality = 1; quality <= static_cast<int>(Q::minorAdd9); ++quality)
                for (int bass = 0; bass < 12; ++bass)
                {
                    const auto item = chord(root, static_cast<Q>(quality), bass);
                    const auto text = degree(0, mode, item);
                    const auto slash = text.rfind('/');
                    if (bass != root)
                        expectEqual(bass, semitone(text.substr(slash + 1)), "Bass numeral of " + text);
                    auto rootText = text.substr(0, bass != root ? slash : text.size());
                    rootText.resize(rootText.size() - ChordDetector::qualitySuffix(item.quality).size());
                    expectEqual(root, semitone(rootText), "Root numeral of " + text);
                }
}

struct Note { int start; int length; int pitch; };

// A small independent reader, so the test does not trust the writer's own arithmetic.
std::vector<Note> read(const std::vector<std::uint8_t>& file)
{
    const auto number = [&file](const std::size_t at, const int count)
    {
        std::size_t value = 0;
        for (int index = 0; index < count; ++index)
            value = value * 256 + file.at(at + static_cast<std::size_t>(index));
        return value;
    };
    expectEqual<std::string>("MThd", { file.begin(), file.begin() + 4 }, "Header");
    expectEqual<std::size_t>(1, number(10, 2), "Track count");
    expectEqual<std::size_t>(ProgressionMidi::ticksPerQuarter, number(12, 2), "Resolution");
    expectEqual<std::string>("MTrk", { file.begin() + 14, file.begin() + 18 }, "Track");
    expectEqual<std::size_t>(file.size() - 22, number(18, 4), "Track length");

    std::vector<Note> notes;
    std::size_t at = 22;
    int time = 0;
    while (true)
    {
        int delta = 0;
        std::uint8_t byte = 0;
        do
        {
            byte = file.at(at++);
            delta = delta * 128 + (byte & 0x7f);
        } while ((byte & 0x80) != 0);
        time += delta;
        const auto status = file.at(at++);
        if (status == 0xff)
        {
            const auto type = file.at(at++);
            at += file.at(at) + 1u;
            if (type == 0x2f)
                break;
            continue;
        }
        const int pitch = file.at(at);
        at += 2;
        if (status == 0x90)
            notes.push_back({ time, -1, pitch });
        else
            for (auto& note : notes)
                if (note.pitch == pitch && note.length < 0)
                    note.length = time - note.start;
    }
    expectEqual(file.size(), at, "Nothing after the end of the track");
    return notes;
}

void testMidi()
{
    using Q = ChordQuality;
    expectEqual<std::vector<int>>({ 36, 60, 64, 67 }, ProgressionMidi::voice(chord(0, Q::major)), "First voicing");
    expectEqual<std::vector<int>>({ 40, 60, 64, 67 }, ProgressionMidi::voice(chord(0, Q::major, 4)), "Slash chord bass");
    const std::vector<int> cMajor { 36, 60, 64, 67 };
    expectEqual<std::vector<int>>({ 41, 60, 65, 69 }, ProgressionMidi::voice(chord(5, Q::major), cMajor), "Keeps common notes");

    const std::vector progression {
        chord(0, Q::major), chord(9, Q::minor7), ChordResult {}, chord(5, Q::major, 9), chord(7, Q::dominant13)
    };
    const auto notes = read(ProgressionMidi::write(progression));
    std::size_t index = 0;
    int bar = 0;
    for (const auto& item : progression)
    {
        if (! item.isValid())
            continue;
        unsigned pitches = 0;
        auto lowest = 127;
        while (index < notes.size() && notes[index].start == bar * ProgressionMidi::ticksPerChord)
        {
            expectEqual(+ProgressionMidi::ticksPerChord, notes[index].length, "Chords last one bar");
            pitches |= 1u << (notes[index].pitch % 12);
            lowest = std::min(lowest, notes[index].pitch);
            ++index;
        }
        expectEqual<unsigned>(item.pitchClassMask, pitches, "Exported notes");
        expectEqual(item.bass, lowest % 12, "Exported bass");
        ++bar;
    }
    expectEqual(notes.size(), index, "No stray notes");

    // Long progressions must stay in the same register, with every pitch distinct and in order.
    std::vector<int> previous;
    for (int step = 0; step < 500; ++step)
    {
        const auto voiced = ProgressionMidi::voice(
            chord(step * 7 % 12, static_cast<Q>(1 + step % static_cast<int>(Q::minorAdd9))), previous);
        if (voiced.empty() || voiced.front() < 36 || voiced.back() > 77
            || std::adjacent_find(voiced.begin(), voiced.end(), std::greater_equal<>()) != voiced.end())
            expectEqual(true, false, "Voicing range");
        previous = voiced;
    }

    expectEqual(true, ProgressionMidi::write({}).empty(), "Empty progression");
    const std::vector unusable { ChordResult {}, chord(0, static_cast<Q>(99)) };
    expectEqual(true, ProgressionMidi::write(unusable).empty(), "Unusable chords");
}
} // namespace

int main()
{
    testSpelling();
    testDegrees();
    testMidi();
    std::cout << "Notation and MIDI tests passed\n";
    return EXIT_SUCCESS;
}
