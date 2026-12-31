#pragma once

#include <JuceHeader.h>

#include "PluginProcessor.h"
#include "ProgressionCatalog.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <tuple>
#include <vector>

class ChordingAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    static constexpr int defaultWidth = 1100;
    static constexpr int defaultHeight = 770;
    static constexpr int minimumWidth = 1000;
    static constexpr int minimumHeight = 710;
    static constexpr int maximumWidth = 1600;
    static constexpr int maximumHeight = 1040;

    explicit ChordingAudioProcessorEditor(ChordingAudioProcessor&);
    ~ChordingAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;

private:
    using Suggestions = decltype(chording::HarmonyAdvisor::suggest({}, {}, {}, {}, false, {}));
    using RecommendationLevels = decltype(chording::HarmonyAdvisor::recommendationLevels(Suggestions {}));
    static constexpr int timerHz = 30;
    static constexpr auto suggestionCount = std::tuple_size_v<Suggestions>;

    class ChordingLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        ChordingLookAndFeel();
        void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                                  bool highlighted, bool down) override;
        void drawButtonText(juce::Graphics&, juce::TextButton&,
                            bool highlighted, bool down) override;
        void drawToggleButton(juce::Graphics&, juce::ToggleButton&,
                              bool highlighted, bool down) override;
        void drawComboBox(juce::Graphics&, int width, int height, bool down,
                          int buttonX, int buttonY, int buttonW, int buttonH,
                          juce::ComboBox&) override;
        juce::Font getComboBoxFont(juce::ComboBox&) override;
        juce::Font getPopupMenuFont() override;
        void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    };

    // Three segments: automatic, sharp names, flat names. Space and Return step through them.
    class NotationSwitch final : public juce::Button
    {
    public:
        NotationSwitch();
        void paintButton(juce::Graphics&, bool highlighted, bool down) override;
        void mouseUp(const juce::MouseEvent&) override;
        void setNotation(chording::Notation);
        [[nodiscard]] chording::Notation getNotation() const noexcept { return notation_; }

        std::function<void()> onNotationChange;

    private:
        static constexpr int segmentCount = 3;
        using juce::Button::clicked;
        void clicked() override;

        chording::Notation notation_ = chording::Notation::automatic;
        int clickedSegment_ = -1;
    };

    // Drag it out of the window to drop the progression into the host, or click to save a file.
    class MidiExportButton final : public juce::TextButton
    {
    public:
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;

        std::function<void()> onSave;
        std::function<void()> onDragOut;

    private:
        using juce::Button::clicked;
        void clicked() override;

        bool dragged_ = false;
    };

    void timerCallback() override;
    void refreshModel();
    void refreshMelody();
    void showMode();
    void refreshIfChanged();
    void updateHistoryButtons();
    [[nodiscard]] int suggestionAt(juce::Point<int>) const;
    [[nodiscard]] int segmentAt(juce::Point<int>) const;
    [[nodiscard]] juce::Rectangle<int> segmentCell(std::size_t index) const;
    [[nodiscard]] int previewedSuggestion() const;
    [[nodiscard]] int triedSuggestion() const;
    [[nodiscard]] const chording::Harmonisation* shownHarmonisation() const;

    void paintHeader(juce::Graphics&) const;
    void paintCurrentChord(juce::Graphics&) const;
    void paintKeyboard(juce::Graphics&) const;
    void paintSuggestions(juce::Graphics&) const;
    void paintRecommendationLegend(juce::Graphics&, juce::Rectangle<int>) const;
    void paintSuggestion(juce::Graphics&, std::size_t index) const;
    void paintProgression(juce::Graphics&) const;
    void paintPattern(juce::Graphics&) const;
    void paintMelody(juce::Graphics&) const;
    void paintHarmonisations(juce::Graphics&) const;
    void applyControls();
    void populateKeyMenu();
    void copyProgression() const;
    void dragProgressionOut();
    void saveProgression();
    [[nodiscard]] bool writeProgression(const juce::File&) const;

    [[nodiscard]] juce::String chordName(const chording::ChordResult&) const;
    [[nodiscard]] juce::String degreeName(const chording::ChordResult&) const;
    [[nodiscard]] static juce::String keyName(const chording::KeySignature&, chording::Notation);
    static juce::String moodText(chording::Mood);
    static juce::String roleText(chording::HarmonicRole);
    static juce::String roleDescription(chording::HarmonicRole);
    [[nodiscard]] juce::String suggestionDescription(const chording::ChordSuggestion&) const;
    [[nodiscard]] juce::String pitchList(const chording::ChordResult&) const;

    ChordingAudioProcessor& processor_;
    ChordingLookAndFeel lookAndFeel_;

    juce::ComboBox keyBox_;
    juce::ComboBox styleBox_;
    static constexpr std::array directionMoods {
        chording::Mood::settle, chording::Mood::lift, chording::Mood::melancholy,
        chording::Mood::surprise, chording::Mood::bright, chording::Mood::tension
    };
    static constexpr std::array chordCounts { 0, 2, 3, 4, 6, 8 }; // 0 is automatic.
    std::array<juce::TextButton, directionMoods.size()> directionButtons_;
    std::array<juce::TextButton, chordCounts.size()> countButtons_;
    juce::TextButton holdButton_;
    juce::TextButton melodyButton_;
    juce::TextButton clearMelodyButton_;
    juce::TextButton useMelodyButton_;
    juce::ToggleButton borrowedToggle_;
    NotationSwitch notationButton_;
    juce::TextButton pauseButton_;
    juce::TextButton undoButton_;
    juce::TextButton clearButton_;
    juce::TextButton copyButton_;
    MidiExportButton midiButton_;
    juce::TooltipWindow tooltip_ { this };
    std::unique_ptr<juce::FileChooser> fileChooser_;

    chording::ChordResult currentChord_;
    // The chord on display: the held one, or the last one played once the keys are released.
    chording::ChordResult displayedChord_;
    // The chord the suggestions follow: the one on display, unless they are held for another.
    chording::ChordResult suggestionSource_;
    bool suggestionsHeld_ = false;
    std::array<chording::ChordResult, 3> alternatives_ {};
    std::vector<chording::ChordResult> progression_;
    Suggestions suggestions_ {};
    RecommendationLevels recommendationLevels_ {};
    chording::KeySignature effectiveKey_;
    chording::NoteSpelling spelling_;
    ChordingAudioProcessor::Settings settings_;
    chording::ProgressionMatch pattern_;

    bool melodyMode_ = false;
    int chordCount_ = 0;
    std::vector<chording::MelodyNote> melody_;
    std::vector<chording::MelodySegment> segments_;
    std::vector<chording::Harmonisation> harmonisations_;
    chording::KeySignature melodyKey_;
    chording::NoteSpelling melodySpelling_;
    chording::Mood shownMood_ = chording::Mood::neutral;
    int hoveredSegment_ = -1;
    std::uint64_t melodyVersion_ = 0;
    std::uint64_t historyVersion_ = 0;
    std::uint64_t settingsVersion_ = 0;
    int activeNotes_ = 0;
    int copyFeedbackTicks_ = 0;

    std::array<juce::Rectangle<int>, suggestionCount> suggestionRows_ {};
    juce::Rectangle<int> titleArea_;
    juce::Rectangle<int> keyLabelArea_;
    juce::Rectangle<int> styleLabelArea_;
    juce::Rectangle<int> choiceArea_;
    juce::Rectangle<int> melodyArea_;
    juce::Rectangle<int> currentArea_;
    juce::Rectangle<int> keyboardArea_;
    juce::Rectangle<int> suggestionsArea_;
    juce::Rectangle<int> progressionArea_;
    juce::Rectangle<int> progressionHeading_;
    juce::Rectangle<int> chipArea_;
    juce::Rectangle<int> patternArea_;
    chording::ChordResult selectedChord_;
    int hoveredSuggestion_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChordingAudioProcessorEditor)
};
