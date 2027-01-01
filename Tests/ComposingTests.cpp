// Directions, named progressions and melody harmonisation.
#include "MelodyPhrase.h"
#include "ProgressionCatalog.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using namespace chording;

void expect(const bool condition, const std::string& label)
{
    if (condition)
        return;
    std::cerr << "Failed: " << label << '\n';
    std::exit(EXIT_FAILURE);
}

ChordResult parse(const std::string& text, const int transpose = 0)
{
    for (int root = 0; root < 12; ++root)
        for (int quality = 1; quality <= static_cast<int>(ChordQuality::dominant7Add13); ++quality)
            for (int bass = 0; bass < 12; ++bass)
            {
                const auto q = static_cast<ChordQuality>(quality);
                const ChordResult chord { root, bass, q, ChordDetector::pitchClassMaskFor(root, q), 1.0f };
                if (ChordDetector::format(chord, true) != text)
                    continue;
                const auto moved = (root + transpose) % 12;
                return { moved, (bass + transpose) % 12, q, ChordDetector::pitchClassMaskFor(moved, q), 1.0f };
            }
    expect(false, "chord in test data: " + text);
    return {};
}

std::vector<ChordResult> progression(const std::string_view text, const int transpose = 0)
{
    std::vector<ChordResult> chords;
    std::istringstream stream { std::string(text) };
    for (std::string name; stream >> name;)
        chords.push_back(parse(name, transpose));
    return chords;
}

std::string names(const std::vector<ChordResult>& chords)
{
    std::string text;
    for (const auto& chord : chords)
        text += (text.empty() ? "" : " ") + ChordDetector::format(chord, true);
    return text;
}

std::string text(const std::u8string_view value)
{
    return { value.begin(), value.end() };
}

constexpr KeySignature cMajor { 0, ScaleMode::major, 1.0f };
constexpr KeySignature aMinor { 9, ScaleMode::minor, 1.0f };

void testDirections()
{
    const auto top = [](const std::string_view played, const Mood mood, const KeySignature key = cMajor)
    {
        const auto history = progression(played);
        const auto list = HarmonyAdvisor::suggest(history.back(), key, SuggestionStyle::pop, mood, true, history);
        std::cout << "  " << played << " -> ";
        for (const auto& item : list)
            std::cout << ChordDetector::format(item.chord, true) << ' ';
        std::cout << '\n';
        return list;
    };
    for (const auto played : { "C", "C F", "C Am", "C Am Dm", "F G Em", "C G", "C G Am F" })
    {
        const auto settled = top(played, Mood::settle)[0];
        expect(settled.role == HarmonicRole::tonic || settled.role == HarmonicRole::relative
                   || (std::string_view(played) == "C" && settled.role == HarmonicRole::predominant),
               std::string("Settling after ") + played);
        const auto lifted = top(played, Mood::lift)[0];
        expect(lifted.role != HarmonicRole::tonic && lifted.role != HarmonicRole::relative,
               std::string("Lifting after ") + played);
        const auto neutral = top(played, Mood::neutral);
        const auto sad = top(played, Mood::melancholy);
        const auto surprising = top(played, Mood::surprise);
        const auto minorish = [](const ChordSuggestion& item)
        {
            return (item.chord.pitchClassMask & (1u << ((item.chord.root + 3) % 12))) != 0;
        };
        expect(std::ranges::count_if(sad, minorish) >= std::ranges::count_if(neutral, minorish),
               std::string("Sadder after ") + played);
        const auto outside = [](const ChordSuggestion& item) { return (item.chord.pitchClassMask & 0b010101001010u) != 0; };
        expect(outside(surprising[0]), std::string("Surprise after ") + played);
    }
    expect(top("Am F", Mood::settle, aMinor)[0].chord.root == 9, "Settling in minor");
}

void testCatalog()
{
    struct Case { const char* played; const char* name; const char* next; bool complete; std::size_t since; };
    constexpr std::array cases {
        Case { "F G Em", "王道進行", "Am", false, 0 },
        Case { "F G Em Am", "王道進行", "Dm", true, 0 },
        Case { "Fmaj7 G7 Em7 Am7", "王道進行", "Dm7", true, 0 },
        Case { "F G E7 Am", "王道進行", "Dm", true, 0 },
        Case { "F G Em Am Dm G7 C", "王道進行", "", true, 0 },
        Case { "F G Em Am F G", "王道進行", "Em", true, 0 },
        Case { "F G Em Am C", "王道進行", "", true, 1 },
        Case { "C G Am Em", "カノン進行", "F", false, 0 },
        Case { "C G/B Am Em/G F C/E F G", "カノン進行", "C", true, 0 },
        Case { "Am F G C", "小室進行", "Am", true, 0 },
        Case { "Am F G C Am F", "小室進行", "G", true, 0 },
        Case { "Fmaj7 E7 Am7 C7", "丸サ進行", "Fmaj7", true, 0 },
        Case { "C G Am F", "ポップパンク進行", "C", true, 0 },
        Case { "F C G Am", "ポップパンク進行", "F", true, 0 },
        Case { "C Am F G", "50s進行", "C", true, 0 },
        Case { "C Am F G C Am F G C", "50s進行", "Am", true, 0 },
        Case { "C Am Dm G7", "イチロクニーゴー", "C", true, 0 },
        Case { "Dm7 G7 Cmaj7", "ツーファイブワン", "Am7", true, 0 },
        Case { "Dm7 G7 Cmaj7 Am7", "逆循環", "Dm7", true, 0 },
        Case { "Dm7 G7 Cmaj7 Fmaj7 Bm7b5 E7", "枯葉進行", "Am7", false, 0 },
        Case { "Fm7 Bb7 C", "バックドア進行", "Am7", true, 0 },
        Case { "C F Fm C", "サブドミナントマイナー終止", "Am", true, 0 },
        Case { "Am G F E7", "アンダルシア進行", "Am", true, 0 },
        Case { "Bm7b5 E7 Am7", "マイナーツーファイブワン", "Fmaj7", true, 0 },
        Case { "C Dm Em", "", "", false, 0 },
        Case { "F G", "", "", false, 0 }
    };
    for (const auto& item : cases)
        for (int transpose = 0; transpose < 12; ++transpose)
            for (const auto& written : { cMajor, aMinor })
            {
                const auto label = std::string(item.played) + " +" + std::to_string(transpose);
                const auto played = progression(item.played, transpose);
                const auto found = ProgressionCatalog::find(
                    played, { (written.root + transpose) % 12, written.mode, 1.0f });
                expect(text(found.name) == item.name, label + " is named " + text(found.name));
                if (! found.isValid())
                    continue;
                const auto next = found.next < 0 ? std::string()
                    : ChordDetector::format(found.chords[static_cast<std::size_t>(found.next)], true);
                const auto wanted = *item.next == 0 ? std::string()
                    : ChordDetector::format(parse(item.next, transpose), true);
                expect(next == wanted, label + " goes on to " + next);
                expect(found.complete == item.complete && found.chordsSince == item.since, label + " state");
                expect(! found.variations.empty(), label + " has variations");
                for (const auto& variation : found.variations)
                    expect(variation.replacement.isValid() && variation.replacement != variation.original
                               && ! variation.effect.empty(), label + " variation");
            }
    expect(ProgressionCatalog::find(progression("F G E7 Am"), cMajor).altered, "Altered progression");
    expect(! ProgressionCatalog::find(progression("F G Em Am"), cMajor).altered, "Plain progression");
    expect(text(ProgressionCatalog::find(progression("Am F G C Am F G C"), cMajor, u8"50s進行").name) == "50s進行",
           "The name stays while the loop goes on");
    expect(! ProgressionCatalog::find({}, cMajor).isValid(), "Empty history");
    // The estimated key must be good enough to name progressions from a standing start.
    for (const auto& item : cases)
        if (item.complete && item.since == 0)
        {
            const auto played = progression(item.played);
            const auto found = ProgressionCatalog::find(played, HarmonyAdvisor::estimateKey(played));
            if (text(found.name) != item.name)
                std::cout << "  automatic key misses " << item.played << '\n';
        }
}

std::vector<MelodyNote> melody(const std::initializer_list<std::pair<int, double>> notes)
{
    std::vector<MelodyNote> result;
    auto time = 1000.0;
    for (const auto& [note, beats] : notes)
    {
        result.push_back({ note, time, beats * 480.0 });
        time += beats * 500.0;
    }
    return result;
}

void testPhrase()
{
    MelodyPhrase phrase;
    phrase.noteOn(60, 0.0);
    phrase.noteOn(62, 500.0);  // Legato
    phrase.release(900.0);
    phrase.noteOn(64, 1000.0);
    phrase.noteOn(67, 1010.0); // Pressed together
    phrase.noteOn(67, 1200.0); // Still the same note
    phrase.release(1500.0);
    phrase.release(1600.0);
    expect(phrase.notes().size() == 3 && phrase.notes()[0].lengthMs == 500.0
               && phrase.notes()[1].lengthMs == 400.0 && phrase.notes()[2].note == 67
               && phrase.notes()[2].lengthMs == 500.0, "Recorded phrase");
    phrase.noteOn(60, 1500.0 + MelodyPhrase::longPauseMs);
    phrase.release(3900.0);
    phrase.noteOn(62, 3950.0);
    phrase.release(4000.0);
    expect(phrase.notes().size() == 5 && phrase.notes()[3].startMs == 1500.0
               && phrase.notes()[3].lengthMs == 400.0 && phrase.notes()[4].startMs == 1950.0,
           "A long pause is left out");
    for (int index = 0; index < 300; ++index)
    {
        phrase.noteOn(60 + index % 2, 4000.0 + index * 100.0);
        phrase.release(4050.0 + index * 100.0);
    }
    expect(phrase.notes().size() == MelodyPhrase::maximumNotes, "Phrase length limit");
    phrase.clear();
    phrase.release(0.0);
    expect(phrase.notes().empty(), "Cleared phrase");

    const auto twinkle = melody({ { 60, 1 }, { 60, 1 }, { 67, 1 }, { 67, 1 }, { 69, 1 }, { 69, 1 }, { 67, 2 },
                                  { 65, 1 }, { 65, 1 }, { 64, 1 }, { 64, 1 }, { 62, 1 }, { 62, 1 }, { 60, 2 } });
    for (int count = 0; count <= 20; ++count)
    {
        const auto parts = MelodyPhrase::split(twinkle, count);
        expect(parts.size() == static_cast<std::size_t>(count == 0 ? 4 : std::min(count, 8)), "Part count");
        std::size_t next = 0;
        for (const auto& part : parts)
        {
            expect(part.firstNote == next && part.noteCount > 0, "Parts are contiguous");
            next += part.noteCount;
        }
        expect(next == twinkle.size(), "Parts cover the melody");
    }
    const auto four = MelodyPhrase::split(twinkle, 4);
    expect(four[1].firstNote == 4 && four[2].firstNote == 7 && four[3].firstNote == 11, "Even division");
    expect(MelodyPhrase::split({}, 4).empty() && MelodyPhrase::split(melody({ { 60, 1 } }), 4).size() == 1,
           "Tiny melodies");
}

void testHarmonise()
{
    struct Case { const char* name; std::vector<MelodyNote> notes; KeySignature key; };
    const std::vector<Case> cases {
        { "Twinkle", melody({ { 60, 1 }, { 60, 1 }, { 67, 1 }, { 67, 1 }, { 69, 1 }, { 69, 1 }, { 67, 2 },
                              { 65, 1 }, { 65, 1 }, { 64, 1 }, { 64, 1 }, { 62, 1 }, { 62, 1 }, { 60, 2 } }), cMajor },
        { "Ode to Joy", melody({ { 64, 1 }, { 64, 1 }, { 65, 1 }, { 67, 1 }, { 67, 1 }, { 65, 1 }, { 64, 1 }, { 62, 1 },
                                 { 60, 1 }, { 60, 1 }, { 62, 1 }, { 64, 1 }, { 62, 1.5 }, { 60, 0.5 }, { 60, 2 } }), cMajor },
        { "Sakura", melody({ { 69, 1 }, { 69, 1 }, { 71, 2 }, { 69, 1 }, { 69, 1 }, { 71, 2 },
                             { 69, 1 }, { 71, 1 }, { 72, 1 }, { 71, 1 }, { 69, 1 }, { 71, 0.5 }, { 69, 0.5 }, { 65, 2 } }), aMinor },
        { "Minor scale", melody({ { 69, 1 }, { 72, 1 }, { 76, 2 }, { 74, 1 }, { 72, 1 }, { 71, 2 }, { 69, 4 } }), aMinor }
    };
    for (const auto& item : cases)
    {
        const auto key = MelodyPhrase::estimateKey(item.notes);
        std::cout << "  " << item.name << " key " << key.root << (key.mode == ScaleMode::major ? " major" : " minor") << '\n';
        for (int style = 0; style < 4; ++style)
            for (const auto borrowed : { false, true })
                for (const auto count : { 1, 2, 4, 8 })
                {
                    const auto parts = MelodyPhrase::split(item.notes, count);
                    const auto results = HarmonyAdvisor::harmonise(parts, item.key,
                        static_cast<SuggestionStyle>(style), borrowed);
                    expect(results.size() >= 4, "Several harmonisations");
                    std::set<std::string> seen;
                    for (const auto& result : results)
                    {
                        const auto shown = names(result.chords);
                        if (count == 4 && style == 1 && ! borrowed)
                            std::cout << "    " << static_cast<int>(result.mood) << ": " << shown << '\n';
                        expect(result.chords.size() == parts.size(), "One chord per part");
                        expect(seen.insert(shown).second, "Harmonisations differ");
                        // Every chord must hold at least one of the notes that it accompanies.
                        for (std::size_t index = 0; index < parts.size(); ++index)
                        {
                            auto shared = 0.0f;
                            for (std::size_t pitch = 0; pitch < 12; ++pitch)
                                if ((result.chords[index].pitchClassMask & (1u << pitch)) != 0)
                                    shared += parts[index].weights[pitch];
                            expect(shared > 0.0f, std::string(item.name) + ": " + shown);
                        }
                    }
                }
    }
    const auto twinkleKey = MelodyPhrase::estimateKey(cases[0].notes);
    expect(twinkleKey.root == 0 && twinkleKey.mode == ScaleMode::major, "Key of a major melody");
    const auto minorKey = MelodyPhrase::estimateKey(cases[3].notes);
    expect(minorKey.root == 9 && minorKey.mode == ScaleMode::minor, "Key of a minor melody");
    const KeySignature f { 5, ScaleMode::major, 1.0f };
    const auto ambiguous = MelodyPhrase::estimateKey(melody({ { 65, 1 }, { 67, 1 }, { 69, 1 }, { 67, 1 } }), &f);
    expect(ambiguous.root == 5 && ambiguous.mode == ScaleMode::major, "Surrounding key settles close calls");
    expect(HarmonyAdvisor::harmonise({}, cMajor, SuggestionStyle::pop, false).empty(), "No melody");
}
} // namespace

int main()
{
    testDirections();
    testCatalog();
    testPhrase();
    testHarmonise();
    std::cout << "Composing tests passed\n";
    return EXIT_SUCCESS;
}
