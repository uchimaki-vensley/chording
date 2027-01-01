#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <utility>

ChordingAudioProcessor::ChordingAudioProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    progression_.reserve(64);
    publishedChord_.store(encodeChord({}), std::memory_order_relaxed);
    startTimerHz(30);
}

ChordingAudioProcessor::~ChordingAudioProcessor()
{
    stopTimer();
}

void ChordingAudioProcessor::prepareToPlay(double, int)
{
    inputState_.clearAll();
    publishDetection();
}

void ChordingAudioProcessor::releaseResources()
{
    inputState_.clearAll();
    publishDetection();
}

bool ChordingAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();
    return (input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo())
        && input == output;
}

void ChordingAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    for (auto channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear(channel, 0, buffer.getNumSamples());

    for (const auto metadata : midiMessages)
        applyMidiMessage(metadata.getMessage());

    publishDetection();
}

void ChordingAudioProcessor::applyMidiMessage(const juce::MidiMessage& message) noexcept
{
    const auto channel = std::clamp(message.getChannel() - 1, 0, 15);
    if (message.isNoteOn())
    {
        inputState_.noteOn(channel, message.getNoteNumber());
        ++pendingNoteOns_;
        return;
    }

    if (message.isNoteOff())
    {
        inputState_.noteOff(channel, message.getNoteNumber());
        return;
    }

    if (message.isController() && message.getControllerNumber() == 64)
    {
        inputState_.sustainPedalChanged(channel, message.getControllerValue() >= 64);
        return;
    }

    if (message.isAllNotesOff() || message.isAllSoundOff())
        clearChannel(channel);
}

void ChordingAudioProcessor::clearChannel(const int channel) noexcept
{
    inputState_.clearChannel(channel);
}

void ChordingAudioProcessor::publishDetection() noexcept
{
    publishMidiInput(inputState_.snapshot(), std::exchange(pendingNoteOns_, 0));
}

void ChordingAudioProcessor::publishMidiInput(const chording::ChordInputSnapshot& input,
                                            const std::uint64_t noteOns) noexcept
{
    noteOnRevision_.fetch_add(noteOns, std::memory_order_relaxed);
    const auto melody = melodyMode_.load(std::memory_order_relaxed);
    if (melody && noteOns > 0 && input.top >= 0)
        queueMelody(input.top);
    else if (melody && input.noteCount == 0 && activeNoteCount_.load(std::memory_order_relaxed) > 0)
        queueMelody(-1);
    // A melody only lights the keys: overlapping notes must not pass for a chord.
    const auto chord = melody
        ? chording::ChordResult { -1, input.bass, chording::ChordQuality::none, input.pitchClassMask, 0.0f }
        : chording::ChordDetector::detect(input.pitchClassMask, input.bass);
    activeNoteCount_.store(input.noteCount, std::memory_order_relaxed);
    publishedChord_.store(encodeChord(chord), std::memory_order_release);
}

void ChordingAudioProcessor::queueMelody(const int note) noexcept
{
    const auto scope = melodyFifo_.write(1);
    if (scope.blockSize1 > 0)
        melodyEvents_[static_cast<std::size_t>(scope.startIndex1)]
            = { note, juce::Time::getMillisecondCounterHiRes() };
}

void ChordingAudioProcessor::collectMelody()
{
    const auto scope = melodyFifo_.read(melodyFifo_.getNumReady());
    scope.forEach([this](const int index)
    {
        const auto& event = melodyEvents_[static_cast<std::size_t>(index)];
        if (event.note >= 0)
            melody_.noteOn(event.note, event.timeMs);
        else
            melody_.release(event.timeMs);
        ++melodyVersion_;
    });
}

void ChordingAudioProcessor::setMelodyMode(const bool enabled) noexcept
{
    melodyMode_.store(enabled, std::memory_order_relaxed);
    releaseSuggestions();
    // Keys held during the switch belong to neither the melody nor the history.
    publishedChord_.store(encodeChord({}), std::memory_order_release);
    committedRevision_ = noteOnRevision_.load(std::memory_order_relaxed);
}

bool ChordingAudioProcessor::isMelodyMode() const noexcept
{
    return melodyMode_.load(std::memory_order_relaxed);
}

void ChordingAudioProcessor::clearMelody() noexcept
{
    melody_.clear();
    ++melodyVersion_;
}

void ChordingAudioProcessor::timerCallback()
{
    collectMelody();

    const auto current = getCurrentChord();
    const auto revision = noteOnRevision_.load(std::memory_order_relaxed);
    const auto now = juce::Time::getMillisecondCounterHiRes();

    if (current != candidate_)
    {
        candidate_ = current;
        candidateStartedMs_ = now;
        candidateRevision_ = revision;
        return;
    }

    if (! current.isValid() || candidateRevision_ == committedRevision_ || now - candidateStartedMs_ < captureDelayMs)
        return;

    {
        const std::scoped_lock lock(historyMutex_);
        if (capturePaused_.load(std::memory_order_relaxed) || heldSuggestionChord_.isValid())
        {
            unrecordedChord_ = current;
        }
        else
        {
            if (progression_.size() == 64)
                progression_.erase(progression_.begin());
            progression_.push_back(current);
        }
    }
    committedRevision_ = candidateRevision_;
    historyVersion_.fetch_add(1, std::memory_order_release);
}

chording::ChordResult ChordingAudioProcessor::getCurrentChord() const noexcept
{
    return decodeChord(publishedChord_.load(std::memory_order_acquire));
}

int ChordingAudioProcessor::getActiveNoteCount() const noexcept
{
    return activeNoteCount_.load(std::memory_order_relaxed);
}

std::vector<chording::ChordResult> ChordingAudioProcessor::getProgression() const
{
    const std::scoped_lock lock(historyMutex_);
    return progression_;
}

std::uint64_t ChordingAudioProcessor::getHistoryVersion() const noexcept
{
    return historyVersion_.load(std::memory_order_acquire);
}

void ChordingAudioProcessor::clearProgression()
{
    {
        const std::scoped_lock lock(historyMutex_);
        // Clearing twice keeps what the first time removed.
        if (! progression_.empty())
            clearedProgression_ = std::exchange(progression_, {});
        heldSuggestionChord_ = {};
        unrecordedChord_ = {};
    }
    committedRevision_ = noteOnRevision_.load(std::memory_order_relaxed);
    historyVersion_.fetch_add(1, std::memory_order_release);
}

void ChordingAudioProcessor::undoProgression()
{
    {
        const std::scoped_lock lock(historyMutex_);
        if (! progression_.empty())
            progression_.pop_back();
        else if (! clearedProgression_.empty())
            progression_ = std::exchange(clearedProgression_, {});
        else
            return;
        heldSuggestionChord_ = {};
        unrecordedChord_ = {};
    }
    historyVersion_.fetch_add(1, std::memory_order_release);
}

bool ChordingAudioProcessor::canRestoreProgression() const
{
    const std::scoped_lock lock(historyMutex_);
    return progression_.empty() && ! clearedProgression_.empty();
}

void ChordingAudioProcessor::appendProgression(const std::span<const chording::ChordResult> chords)
{
    {
        const std::scoped_lock lock(historyMutex_);
        for (const auto& chord : chords)
        {
            if (progression_.size() == 64)
                progression_.erase(progression_.begin());
            progression_.push_back(chord);
        }
        heldSuggestionChord_ = {};
        unrecordedChord_ = {};
    }
    historyVersion_.fetch_add(1, std::memory_order_release);
}

ChordingAudioProcessor::Settings ChordingAudioProcessor::getSettings() const noexcept
{
    return {
        static_cast<chording::Notation>(notation_.load(std::memory_order_relaxed)),
        automaticKey_.load(std::memory_order_relaxed),
        keyRoot_.load(std::memory_order_relaxed),
        static_cast<chording::ScaleMode>(keyMode_.load(std::memory_order_relaxed)),
        static_cast<chording::SuggestionStyle>(style_.load(std::memory_order_relaxed)),
        static_cast<chording::Mood>(mood_.load(std::memory_order_relaxed)),
        includeBorrowed_.load(std::memory_order_relaxed)
    };
}

void ChordingAudioProcessor::setSettings(const Settings& settings) noexcept
{
    notation_.store(static_cast<int>(settings.notation), std::memory_order_relaxed);
    automaticKey_.store(settings.automaticKey, std::memory_order_relaxed);
    keyRoot_.store(std::clamp(settings.keyRoot, 0, 11), std::memory_order_relaxed);
    keyMode_.store(static_cast<int>(settings.keyMode), std::memory_order_relaxed);
    style_.store(static_cast<int>(settings.style), std::memory_order_relaxed);
    mood_.store(static_cast<int>(settings.mood), std::memory_order_relaxed);
    includeBorrowed_.store(settings.includeBorrowed, std::memory_order_relaxed);
    settingsVersion_.fetch_add(1, std::memory_order_release);
}

std::uint64_t ChordingAudioProcessor::getSettingsVersion() const noexcept
{
    return settingsVersion_.load(std::memory_order_acquire);
}

void ChordingAudioProcessor::setCapturePaused(const bool paused) noexcept
{
    capturePaused_.store(paused, std::memory_order_relaxed);
    {
        const std::scoped_lock lock(historyMutex_);
        unrecordedChord_ = {};
    }
    committedRevision_ = noteOnRevision_.load(std::memory_order_relaxed);
    historyVersion_.fetch_add(1, std::memory_order_release);
}

void ChordingAudioProcessor::holdSuggestions(const chording::ChordResult& chord)
{
    {
        const std::scoped_lock lock(historyMutex_);
        heldSuggestionChord_ = chord;
        unrecordedChord_ = {};
    }
    committedRevision_ = noteOnRevision_.load(std::memory_order_relaxed);
    historyVersion_.fetch_add(1, std::memory_order_release);
}

void ChordingAudioProcessor::releaseSuggestions()
{
    holdSuggestions({});
}

chording::ChordResult ChordingAudioProcessor::getHeldSuggestionChord() const
{
    const std::scoped_lock lock(historyMutex_);
    return heldSuggestionChord_;
}

chording::ChordResult ChordingAudioProcessor::getUnrecordedChord() const
{
    const std::scoped_lock lock(historyMutex_);
    return unrecordedChord_;
}

bool ChordingAudioProcessor::isCapturePaused() const noexcept
{
    return capturePaused_.load(std::memory_order_relaxed);
}

std::uint64_t ChordingAudioProcessor::encodeChord(const chording::ChordResult& chord) noexcept
{
    const auto root = chord.root < 0 ? 15u : static_cast<unsigned>(chord.root);
    const auto bass = chord.bass < 0 ? 15u : static_cast<unsigned>(chord.bass);
    const auto quality = static_cast<unsigned>(chord.quality);
    const auto confidence = static_cast<unsigned>(std::clamp(chord.confidence, 0.0f, 1.0f) * 255.0f);
    return static_cast<std::uint64_t>(chord.pitchClassMask & 0x0fffu)
        | (static_cast<std::uint64_t>(root) << 12u)
        | (static_cast<std::uint64_t>(bass) << 16u)
        | (static_cast<std::uint64_t>(quality & 0x3fu) << 20u)
        | (static_cast<std::uint64_t>(confidence & 0xffu) << 26u);
}

chording::ChordResult ChordingAudioProcessor::decodeChord(const std::uint64_t encoded) noexcept
{
    const auto root = static_cast<int>((encoded >> 12u) & 0x0fu);
    const auto bass = static_cast<int>((encoded >> 16u) & 0x0fu);
    return {
        root == 15 ? -1 : root,
        bass == 15 ? -1 : bass,
        static_cast<chording::ChordQuality>((encoded >> 20u) & 0x3fu),
        static_cast<std::uint16_t>(encoded & 0x0fffu),
        static_cast<float>((encoded >> 26u) & 0xffu) / 255.0f
    };
}

void ChordingAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    const auto settings = getSettings();
    juce::XmlElement state("CHORDING_STATE");
    state.setAttribute("version", 1);
    state.setAttribute("notation", static_cast<int>(settings.notation));
    // Versions up to 0.2.0 only read this one.
    state.setAttribute("flats", settings.notation == chording::Notation::flats);
    state.setAttribute("autoKey", settings.automaticKey);
    state.setAttribute("keyRoot", settings.keyRoot);
    state.setAttribute("keyMode", static_cast<int>(settings.keyMode));
    state.setAttribute("style", static_cast<int>(settings.style));
    state.setAttribute("mood", static_cast<int>(settings.mood));
    state.setAttribute("borrowed", settings.includeBorrowed);

    const auto history = getProgression();
    auto* progression = state.createNewChildElement("PROGRESSION");
    for (const auto& chord : history)
    {
        auto* item = progression->createNewChildElement("CHORD");
        item->setAttribute("root", chord.root);
        item->setAttribute("bass", chord.bass);
        item->setAttribute("quality", static_cast<int>(chord.quality));
        item->setAttribute("mask", static_cast<int>(chord.pitchClassMask));
        item->setAttribute("confidence", chord.confidence);
    }
    copyXmlToBinary(state, destination);
}

void ChordingAudioProcessor::setStateInformation(const void* data, const int size)
{
    const auto state = getXmlFromBinary(data, size);
    if (state == nullptr || ! state->hasTagName("CHORDING_STATE"))
        return;

    auto settings = getSettings();
    // Projects without the attribute only stored flats or not, and sharps were the default
    // rather than a choice, so those switch to automatic.
    const auto olderNotation = state->getBoolAttribute("flats", false) ? chording::Notation::flats
                                                                      : chording::Notation::automatic;
    settings.notation = static_cast<chording::Notation>(
        std::clamp(state->getIntAttribute("notation", static_cast<int>(olderNotation)), 0, 2));
    settings.automaticKey = state->getBoolAttribute("autoKey", true);
    settings.keyRoot = state->getIntAttribute("keyRoot", 0);
    settings.keyMode = static_cast<chording::ScaleMode>(
        std::clamp(state->getIntAttribute("keyMode", 0), 0, 1));
    settings.style = static_cast<chording::SuggestionStyle>(
        std::clamp(state->getIntAttribute("style", 0), 0, 3));
    settings.mood = static_cast<chording::Mood>(
        std::clamp(state->getIntAttribute("mood", 0), 0, 6));
    settings.includeBorrowed = state->getBoolAttribute("borrowed", false);
    setSettings(settings);

    std::vector<chording::ChordResult> restored;
    if (const auto* progression = state->getChildByName("PROGRESSION"))
    {
        for (const auto* item : progression->getChildIterator())
        {
            if (! item->hasTagName("CHORD"))
                continue;
            restored.push_back({
                item->getIntAttribute("root", -1),
                item->getIntAttribute("bass", -1),
                static_cast<chording::ChordQuality>(item->getIntAttribute("quality", 0)),
                static_cast<std::uint16_t>(item->getIntAttribute("mask", 0)),
                static_cast<float>(item->getDoubleAttribute("confidence", 0.0))
            });
            if (restored.size() == 64)
                break;
        }
    }

    {
        const std::scoped_lock lock(historyMutex_);
        progression_ = std::move(restored);
        clearedProgression_.clear();
        heldSuggestionChord_ = {};
        unrecordedChord_ = {};
    }
    historyVersion_.fetch_add(1, std::memory_order_release);
}

juce::AudioProcessorEditor* ChordingAudioProcessor::createEditor()
{
    return new ChordingAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ChordingAudioProcessor();
}
