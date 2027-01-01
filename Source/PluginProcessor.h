#pragma once

#include <JuceHeader.h>

#include "ChordInputState.h"
#include "ChordDetector.h"
#include "HarmonyAdvisor.h"
#include "MelodyPhrase.h"
#include "NoteSpelling.h"

#include <array>
#include <atomic>
#include <mutex>
#include <span>
#include <vector>

class ChordingAudioProcessor final : public juce::AudioProcessor,
                                     private juce::Timer
{
public:
    struct Settings
    {
        chording::Notation notation = chording::Notation::automatic;
        bool automaticKey = true;
        int keyRoot = 0;
        chording::ScaleMode keyMode = chording::ScaleMode::major;
        chording::SuggestionStyle style = chording::SuggestionStyle::basic;
        chording::Mood mood = chording::Mood::neutral;
        bool includeBorrowed = false;
    };

    ChordingAudioProcessor();
    ~ChordingAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    [[nodiscard]] chording::ChordResult getCurrentChord() const noexcept;
    [[nodiscard]] int getActiveNoteCount() const noexcept;
    // MIDI Insert adapter publishes the same model without an audio processBlock.
    void publishMidiInput(const chording::ChordInputSnapshot&, std::uint64_t noteOns) noexcept;
    [[nodiscard]] std::vector<chording::ChordResult> getProgression() const;
    [[nodiscard]] std::uint64_t getHistoryVersion() const noexcept;
    void clearProgression();
    // Removes the last chord, or brings back a cleared history once there is none left.
    void undoProgression();
    [[nodiscard]] bool canRestoreProgression() const;
    void appendProgression(std::span<const chording::ChordResult> chords);

    // While on, notes are collected as a melody: they form no chords and leave the history alone.
    // These belong to the message thread.
    void setMelodyMode(bool enabled) noexcept;
    [[nodiscard]] bool isMelodyMode() const noexcept;
    [[nodiscard]] const std::vector<chording::MelodyNote>& getMelody() const noexcept { return melody_.notes(); }
    [[nodiscard]] std::uint64_t getMelodyVersion() const noexcept { return melodyVersion_; }
    void clearMelody() noexcept;

    [[nodiscard]] Settings getSettings() const noexcept;
    void setSettings(const Settings& settings) noexcept;
    [[nodiscard]] std::uint64_t getSettingsVersion() const noexcept;

    void setCapturePaused(bool paused) noexcept;
    [[nodiscard]] bool isCapturePaused() const noexcept;

    // Holds the suggestions for one chord, so several of them can be tried in turn: what is
    // played meanwhile is not recorded. Changing the history or starting a melody ends it.
    void holdSuggestions(const chording::ChordResult& chord);
    void releaseSuggestions();
    // The chord the suggestions are held for; invalid when they follow the playing.
    [[nodiscard]] chording::ChordResult getHeldSuggestionChord() const;
    // The last chord played without being recorded; invalid when the history is up to date.
    [[nodiscard]] chording::ChordResult getUnrecordedChord() const;

private:
    void timerCallback() override;
    void applyMidiMessage(const juce::MidiMessage& message) noexcept;
    void publishDetection() noexcept;
    void clearChannel(int zeroBasedChannel) noexcept;
    void queueMelody(int note) noexcept;
    void collectMelody();

    static std::uint64_t encodeChord(const chording::ChordResult&) noexcept;
    static chording::ChordResult decodeChord(std::uint64_t) noexcept;

    chording::ChordInputState inputState_;
    std::uint64_t pendingNoteOns_ = 0;

    std::atomic<std::uint64_t> publishedChord_ { 0 };
    std::atomic<std::uint64_t> noteOnRevision_ { 0 };
    std::atomic<int> activeNoteCount_ { 0 };

    mutable std::mutex historyMutex_;
    std::vector<chording::ChordResult> progression_;
    std::vector<chording::ChordResult> clearedProgression_;
    chording::ChordResult heldSuggestionChord_;
    chording::ChordResult unrecordedChord_;
    std::atomic<std::uint64_t> historyVersion_ { 0 };

    // Melody notes on their way from the MIDI thread to the message thread.
    struct MelodyEvent
    {
        int note = -1; // -1 when all keys are up.
        double timeMs = 0.0;
    };
    juce::AbstractFifo melodyFifo_ { 256 };
    std::array<MelodyEvent, 256> melodyEvents_ {};
    std::atomic<bool> melodyMode_ { false };
    chording::MelodyPhrase melody_;
    std::uint64_t melodyVersion_ = 0;

    chording::ChordResult candidate_;
    double candidateStartedMs_ = 0.0;
    std::uint64_t candidateRevision_ = 0;
    std::uint64_t committedRevision_ = 0;
    static constexpr double captureDelayMs = 140.0;

    std::atomic<int> notation_ { static_cast<int>(chording::Notation::automatic) };
    std::atomic<bool> automaticKey_ { true };
    std::atomic<int> keyRoot_ { 0 };
    std::atomic<int> keyMode_ { static_cast<int>(chording::ScaleMode::major) };
    std::atomic<int> style_ { static_cast<int>(chording::SuggestionStyle::basic) };
    std::atomic<int> mood_ { static_cast<int>(chording::Mood::neutral) };
    std::atomic<bool> includeBorrowed_ { false };
    std::atomic<bool> capturePaused_ { false };
    std::atomic<std::uint64_t> settingsVersion_ { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChordingAudioProcessor)
};
