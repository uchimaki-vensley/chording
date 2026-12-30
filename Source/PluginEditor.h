#pragma once

#include <JuceHeader.h>

#include "PluginProcessor.h"

#include <array>
#include <cstdint>
#include <tuple>
#include <vector>

class ChordingAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    static constexpr int defaultWidth = 1100;
    static constexpr int defaultHeight = 720;
    static constexpr int minimumWidth = 1000;
    static constexpr int minimumHeight = 660;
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

    // Two-segment switch: off selects sharp names, on selects flat names.
    class NotationSwitch final : public juce::Button
    {
    public:
        NotationSwitch();
        void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    };

    void timerCallback() override;
    void refreshModel();
    void refreshIfChanged();
    void updateHistoryButtons();
    [[nodiscard]] int suggestionAt(juce::Point<int>) const;
    [[nodiscard]] int previewedSuggestion() const;

    void paintHeader(juce::Graphics&) const;
    void paintCurrentChord(juce::Graphics&) const;
    void paintKeyboard(juce::Graphics&) const;
    void paintSuggestions(juce::Graphics&) const;
    void paintRecommendationLegend(juce::Graphics&, juce::Rectangle<int>) const;
    void paintSuggestion(juce::Graphics&, std::size_t index) const;
    void paintProgression(juce::Graphics&) const;
    void applyControls();
    void populateKeyMenu();
    void copyProgression() const;

    static juce::String chordName(const chording::ChordResult&, bool flats);
    static juce::String keyName(const chording::KeySignature&, bool flats);
    static juce::String roleText(chording::HarmonicRole);
    static juce::String roleDescription(chording::HarmonicRole);
    static juce::String suggestionDescription(const chording::ChordSuggestion&, bool flats);
    static juce::String pitchList(const chording::ChordResult&, bool flats);

    ChordingAudioProcessor& processor_;
    ChordingLookAndFeel lookAndFeel_;

    juce::ComboBox keyBox_;
    juce::ComboBox styleBox_;
    juce::ComboBox moodBox_;
    juce::ToggleButton borrowedToggle_;
    NotationSwitch notationButton_;
    juce::TextButton pauseButton_;
    juce::TextButton undoButton_;
    juce::TextButton clearButton_;
    juce::TextButton copyButton_;

    chording::ChordResult currentChord_;
    // The chord on display: the held one, or the last recorded one once the keys are released.
    chording::ChordResult displayedChord_;
    std::array<chording::ChordResult, 3> alternatives_ {};
    std::vector<chording::ChordResult> progression_;
    Suggestions suggestions_ {};
    RecommendationLevels recommendationLevels_ {};
    chording::KeySignature effectiveKey_;
    ChordingAudioProcessor::Settings settings_;
    std::uint64_t historyVersion_ = 0;
    std::uint64_t settingsVersion_ = 0;
    int activeNotes_ = 0;
    int copyFeedbackTicks_ = 0;

    std::array<juce::Rectangle<int>, suggestionCount> suggestionRows_ {};
    juce::Rectangle<int> titleArea_;
    juce::Rectangle<int> keyLabelArea_;
    juce::Rectangle<int> styleLabelArea_;
    juce::Rectangle<int> moodLabelArea_;
    juce::Rectangle<int> currentArea_;
    juce::Rectangle<int> keyboardArea_;
    juce::Rectangle<int> suggestionsArea_;
    juce::Rectangle<int> progressionArea_;
    juce::Rectangle<int> progressionHeading_;
    juce::Rectangle<int> chipArea_;
    chording::ChordResult selectedChord_;
    int hoveredSuggestion_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChordingAudioProcessorEditor)
};
