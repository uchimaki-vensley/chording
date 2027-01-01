#include "PluginEditor.h"

#include "ProgressionMidi.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace
{
const auto background = juce::Colour::fromRGB(18, 20, 21);
const auto panel = juce::Colour::fromRGB(27, 30, 31);
const auto panelRaised = juce::Colour::fromRGB(38, 42, 43);
const auto outline = juce::Colour::fromRGB(62, 68, 68);
const auto whiteKey = juce::Colour::fromRGB(70, 76, 77);
const auto textPrimary = juce::Colour::fromRGB(241, 239, 233);
const auto textMuted = juce::Colour::fromRGB(157, 163, 162);
const auto mint = juce::Colour::fromRGB(79, 211, 180);
const auto amber = juce::Colour::fromRGB(242, 180, 82);
const auto coral = juce::Colour::fromRGB(239, 116, 101);
// Mint always means "sounding now" and blue always means "what could come next":
// the recommendation levels and the previewed notes on the keyboard share it.
const auto recommend = juce::Colour::fromRGB(102, 156, 255);

template <std::size_t size>
juce::String utf8(const char8_t (&text)[size])
{
    return juce::String::fromUTF8(reinterpret_cast<const char*>(text),
                                  static_cast<int>(size - 1));
}

constexpr int margin = 24;
constexpr int chipHeight = 50;
constexpr int chipGap = 8;
constexpr int patternHeight = 50;

juce::String utf8(const std::u8string_view text)
{
    return juce::String::fromUTF8(reinterpret_cast<const char*>(text.data()), static_cast<int>(text.size()));
}

juce::Font font(const float size, const int style = juce::Font::plain)
{
    return juce::Font(juce::FontOptions("Yu Gothic UI", size, style));
}

// Shrinks the font just enough for the text to fit on one line, so long chord
// names are never truncated or squashed.
juce::Font fittedFont(const juce::String& text, const float size, const float maxWidth,
                      const int style = juce::Font::plain)
{
    const auto nominal = font(size, style);
    const auto width = juce::GlyphArrangement::getStringWidth(nominal, text);
    if (width <= maxWidth || width <= 0.0f)
        return nominal;
    return font(size * maxWidth / width * 0.98f, style);
}

struct LevelStyle
{
    juce::Colour bar;
    juce::Colour fill;
    juce::Colour name;
};

LevelStyle levelStyle(const chording::RecommendationLevel level)
{
    switch (level)
    {
        case chording::RecommendationLevel::high:
            return { recommend, recommend.withAlpha(0.3f), textPrimary };
        case chording::RecommendationLevel::medium:
            return { recommend.withAlpha(0.6f), recommend.withAlpha(0.12f), textPrimary.withAlpha(0.88f) };
        case chording::RecommendationLevel::low:
        case chording::RecommendationLevel::none:
            break;
    }
    return { juce::Colour::fromRGB(84, 90, 91), juce::Colours::transparentBlack, textPrimary.withAlpha(0.68f) };
}

juce::Colour roleColour(const chording::HarmonicRole role)
{
    if (role == chording::HarmonicRole::dominant) return amber;
    if (role == chording::HarmonicRole::borrowed) return coral;
    return textPrimary.withAlpha(0.86f);
}

bool isBlackKey(const int pitch)
{
    return pitch == 1 || pitch == 3 || pitch == 6 || pitch == 8 || pitch == 10;
}

// One octave drawn like a real keyboard: seven white keys with the black keys between them.
juce::Rectangle<float> keyBounds(const juce::Rectangle<int> area, const int pitch)
{
    constexpr std::array whiteIndex { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    const auto bounds = area.toFloat();
    const auto whiteWidth = bounds.getWidth() / 7.0f;
    const auto left = bounds.getX() + whiteWidth * static_cast<float>(whiteIndex[static_cast<std::size_t>(pitch)]);
    if (! isBlackKey(pitch))
        return { left + 1.0f, bounds.getY(), whiteWidth - 2.0f, bounds.getHeight() };
    const auto blackWidth = whiteWidth * 0.64f;
    return { left + whiteWidth - blackWidth * 0.5f, bounds.getY(), blackWidth, bounds.getHeight() * 0.6f };
}
} // namespace

ChordingAudioProcessorEditor::ChordingLookAndFeel::ChordingLookAndFeel()
{
    setDefaultSansSerifTypefaceName("Yu Gothic UI");
    setColour(juce::ComboBox::textColourId, textPrimary);
    setColour(juce::TextButton::buttonOnColourId, textPrimary);
    setColour(juce::PopupMenu::backgroundColourId, panelRaised);
    setColour(juce::PopupMenu::textColourId, textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, mint.withAlpha(0.22f));
    setColour(juce::PopupMenu::highlightedTextColourId, textPrimary);
}

void ChordingAudioProcessorEditor::ChordingLookAndFeel::drawButtonBackground(
    juce::Graphics& graphics, juce::Button& button, const juce::Colour&,
    const bool highlighted, const bool down)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const auto enabled = button.isEnabled();
    const auto on = button.findColour(juce::TextButton::buttonOnColourId);
    auto colour = button.getToggleState() ? on.withAlpha(0.2f) : panelRaised;
    if (highlighted && enabled) colour = colour.brighter(0.12f);
    if (down) colour = colour.darker(0.15f);
    graphics.setColour(colour.withMultipliedAlpha(enabled ? 1.0f : 0.45f));
    graphics.fillRoundedRectangle(bounds, 5.0f);
    if (button.getToggleState() || button.hasKeyboardFocus(false))
    {
        graphics.setColour(button.getToggleState() ? on : textMuted);
        graphics.drawRoundedRectangle(bounds.reduced(0.5f), 5.0f, 1.0f);
    }
}

void ChordingAudioProcessorEditor::ChordingLookAndFeel::drawButtonText(
    juce::Graphics& graphics, juce::TextButton& button, bool, bool)
{
    graphics.setFont(font(17.0f));
    graphics.setColour(textPrimary.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.4f));
    graphics.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(8, 2),
                            juce::Justification::centred, 1);
}

void ChordingAudioProcessorEditor::ChordingLookAndFeel::drawToggleButton(
    juce::Graphics& graphics, juce::ToggleButton& button, const bool highlighted, bool)
{
    auto bounds = button.getLocalBounds();
    const auto on = button.getToggleState();
    const auto track = bounds.removeFromLeft(34).withSizeKeepingCentre(34, 18).toFloat();
    graphics.setColour(on ? textPrimary : panelRaised.brighter(highlighted ? 0.15f : 0.0f));
    graphics.fillRoundedRectangle(track, 9.0f);
    graphics.setColour(on ? textPrimary : (button.hasKeyboardFocus(false) ? textMuted : outline));
    graphics.drawRoundedRectangle(track.reduced(0.5f), 8.5f, 1.0f);
    graphics.setColour(on ? background : textMuted);
    graphics.fillEllipse(on ? track.getRight() - 15.0f : track.getX() + 3.0f, track.getY() + 3.0f, 12.0f, 12.0f);

    graphics.setColour(on || highlighted ? textPrimary : textMuted);
    graphics.setFont(font(17.0f));
    graphics.drawText(button.getButtonText(), bounds.withTrimmedLeft(8), juce::Justification::centredLeft);
}

void ChordingAudioProcessorEditor::ChordingLookAndFeel::drawComboBox(
    juce::Graphics& graphics, const int width, const int height, bool,
    int, int, int, int, juce::ComboBox& combo)
{
    const auto bounds = juce::Rectangle<int>(width, height).toFloat();
    const auto active = combo.isMouseOver(true) || combo.isPopupActive();
    graphics.setColour(active ? panelRaised.brighter(0.12f) : panelRaised);
    graphics.fillRoundedRectangle(bounds, 5.0f);
    if (combo.hasKeyboardFocus(true))
    {
        graphics.setColour(textMuted);
        graphics.drawRoundedRectangle(bounds.reduced(0.5f), 5.0f, 1.0f);
    }

    const auto centreX = bounds.getRight() - 15.0f;
    const auto centreY = bounds.getCentreY();
    juce::Path arrow;
    arrow.startNewSubPath(centreX - 4.0f, centreY - 2.0f);
    arrow.lineTo(centreX, centreY + 2.5f);
    arrow.lineTo(centreX + 4.0f, centreY - 2.0f);
    graphics.setColour(textMuted);
    graphics.strokePath(arrow, juce::PathStrokeType(1.6f));
}

juce::Font ChordingAudioProcessorEditor::ChordingLookAndFeel::getComboBoxFont(juce::ComboBox&)
{
    return font(18.0f);
}

juce::Font ChordingAudioProcessorEditor::ChordingLookAndFeel::getPopupMenuFont()
{
    return font(18.0f);
}

void ChordingAudioProcessorEditor::ChordingLookAndFeel::positionComboBoxText(
    juce::ComboBox& combo, juce::Label& label)
{
    label.setBounds(6, 0, combo.getWidth() - 30, combo.getHeight());
    label.setFont(getComboBoxFont(combo));
}

ChordingAudioProcessorEditor::NotationSwitch::NotationSwitch() : juce::Button("notation") {}

void ChordingAudioProcessorEditor::NotationSwitch::setNotation(const chording::Notation notation)
{
    notation_ = notation;
    repaint();
}

void ChordingAudioProcessorEditor::NotationSwitch::mouseUp(const juce::MouseEvent& event)
{
    clickedSegment_ = std::clamp(event.x * segmentCount / std::max(1, getWidth()), 0, segmentCount - 1);
    juce::Button::mouseUp(event);
    clickedSegment_ = -1;
}

void ChordingAudioProcessorEditor::NotationSwitch::clicked()
{
    const auto segment = clickedSegment_ >= 0 ? clickedSegment_
        : (static_cast<int>(notation_) + 1) % segmentCount;
    setNotation(static_cast<chording::Notation>(segment));
    if (onNotationChange)
        onNotationChange();
}

void ChordingAudioProcessorEditor::NotationSwitch::paintButton(
    juce::Graphics& graphics, const bool highlighted, bool)
{
    const auto bounds = getLocalBounds();
    graphics.setColour(highlighted ? panelRaised.brighter(0.12f) : panelRaised);
    graphics.fillRoundedRectangle(bounds.toFloat(), 5.0f);
    if (hasKeyboardFocus(false))
    {
        graphics.setColour(textMuted);
        graphics.drawRoundedRectangle(bounds.toFloat().reduced(0.5f), 5.0f, 1.0f);
    }

    const std::array<juce::String, segmentCount> labels { utf8(u8"自動"), "C#", "Db" };
    graphics.setFont(font(18.0f));
    for (int index = 0; index < segmentCount; ++index)
    {
        const auto left = bounds.getWidth() * index / segmentCount;
        const auto right = bounds.getWidth() * (index + 1) / segmentCount;
        const auto segment = bounds.withLeft(left).withRight(right);
        const auto selected = index == static_cast<int>(notation_);
        if (selected)
        {
            graphics.setColour(textPrimary.withAlpha(0.2f));
            graphics.fillRoundedRectangle(segment.toFloat().reduced(3.0f), 3.5f);
        }
        graphics.setColour(selected ? textPrimary : textMuted);
        graphics.drawText(labels[static_cast<std::size_t>(index)], segment, juce::Justification::centred);
    }
}

void ChordingAudioProcessorEditor::MidiExportButton::mouseDown(const juce::MouseEvent& event)
{
    dragged_ = false;
    juce::TextButton::mouseDown(event);
}

void ChordingAudioProcessorEditor::MidiExportButton::mouseDrag(const juce::MouseEvent& event)
{
    if (dragged_ || ! isEnabled() || event.getDistanceFromDragStart() < 6)
        return;
    dragged_ = true;
    // The host takes over the mouse from here, so the release may never arrive.
    setState(buttonNormal);
    if (onDragOut)
        onDragOut();
}

void ChordingAudioProcessorEditor::MidiExportButton::clicked()
{
    if (! dragged_ && onSave)
        onSave();
}

ChordingAudioProcessorEditor::ChordingAudioProcessorEditor(ChordingAudioProcessor& owner)
    : AudioProcessorEditor(&owner), processor_(owner)
{
    setLookAndFeel(&lookAndFeel_);
    setOpaque(true);
    setResizable(true, true);
    setResizeLimits(minimumWidth, minimumHeight, maximumWidth, maximumHeight);
    for (auto* combo : { &keyBox_, &styleBox_ })
    {
        combo->setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(*combo);
    }

    styleBox_.addItem(utf8(u8"ベーシック"), 1);
    styleBox_.addItem(utf8(u8"ポップス"), 2);
    styleBox_.addItem(utf8(u8"ロック"), 3);
    styleBox_.addItem(utf8(u8"ジャズ"), 4);

    borrowedToggle_.setButtonText(utf8(u8"借用和音"));
    pauseButton_.setButtonText(utf8(u8"一時停止"));
    undoButton_.setButtonText(utf8(u8"1つ取り消す"));
    clearButton_.setButtonText(utf8(u8"消去"));
    copyButton_.setButtonText(utf8(u8"コピー"));
    midiButton_.setButtonText(utf8(u8"MIDIをドラッグ"));
    midiButton_.setTooltip(utf8(u8"トラックへドラッグすると進行をMIDIで配置します。クリックするとファイルに保存します"));

    melodyButton_.setButtonText(utf8(u8"メロディから作る"));
    melodyButton_.setTooltip(utf8(u8"弾いたメロディに合うコード進行を出します。その間の音は進行履歴に入りません"));
    melodyButton_.setColour(juce::TextButton::buttonOnColourId, mint);
    clearMelodyButton_.setButtonText(utf8(u8"メロディを消す"));
    clearMelodyButton_.setTooltip(utf8(u8"別のメロディを弾くときに押します"));
    useMelodyButton_.setButtonText(utf8(u8"進行履歴に追加"));
    useMelodyButton_.setTooltip(utf8(u8"選んでいる進行を履歴の最後に加えます。履歴からMIDIに書き出せます"));

    holdButton_.setButtonText(utf8(u8"候補を固定"));
    holdButton_.setTooltip(utf8(u8"候補を今のまま残します。固定中に弾いた音は進行履歴に入らないので、候補を順に試せます"));
    holdButton_.setColour(juce::TextButton::buttonOnColourId, recommend);

    const std::array<juce::Component*, 11> controls {
        &holdButton_, &melodyButton_, &clearMelodyButton_, &useMelodyButton_,
        &borrowedToggle_, &notationButton_, &pauseButton_,
        &undoButton_, &clearButton_, &copyButton_, &midiButton_
    };
    for (auto* component : controls)
        addAndMakeVisible(*component);

    for (std::size_t index = 0; index < directionButtons_.size(); ++index)
    {
        auto& button = directionButtons_[index];
        const auto mood = directionMoods[index];
        button.setButtonText(moodText(mood));
        button.setTooltip(utf8(u8"次にどうしたいかで候補を並べ替えます。もう一度押すと元の順に戻ります"));
        button.onClick = [this, mood]
        {
            settings_.mood = settings_.mood == mood ? chording::Mood::neutral : mood;
            applyControls();
        };
        addChildComponent(button);
    }
    for (std::size_t index = 0; index < countButtons_.size(); ++index)
    {
        auto& button = countButtons_[index];
        const auto count = chordCounts[index];
        button.setButtonText(count == 0 ? utf8(u8"自動") : juce::String(count));
        button.setTooltip(utf8(u8"メロディをいくつのコードに分けるかを選びます"));
        button.onClick = [this, count]
        {
            chordCount_ = count;
            refreshModel();
        };
        addChildComponent(button);
    }

    pauseButton_.setClickingTogglesState(true);
    pauseButton_.setColour(juce::TextButton::buttonOnColourId, coral);
    notationButton_.setTitle(utf8(u8"シャープ／フラット表記"));
    notationButton_.setTooltip(utf8(u8"「自動」はキーに合わせてシャープとフラットを選びます"));

    keyBox_.onChange = [this] { applyControls(); };
    styleBox_.onChange = [this] { applyControls(); };
    holdButton_.onClick = [this]
    {
        if (suggestionsHeld_)
            processor_.releaseSuggestions();
        else
            processor_.holdSuggestions(displayedChord_);
        refreshModel();
    };
    melodyButton_.onClick = [this]
    {
        processor_.setMelodyMode(! processor_.isMelodyMode());
        refreshModel();
    };
    clearMelodyButton_.onClick = [this]
    {
        processor_.clearMelody();
        refreshModel();
    };
    useMelodyButton_.onClick = [this]
    {
        if (const auto* shown = shownHarmonisation())
            processor_.appendProgression(shown->chords);
        refreshModel();
    };
    borrowedToggle_.onClick = [this] { applyControls(); };
    notationButton_.onNotationChange = [this]
    {
        applyControls();
        populateKeyMenu();
    };
    pauseButton_.onClick = [this]
    {
        processor_.setCapturePaused(pauseButton_.getToggleState());
        pauseButton_.setButtonText(pauseButton_.getToggleState()
            ? utf8(u8"再開") : utf8(u8"一時停止"));
        repaint();
    };
    undoButton_.onClick = [this] { processor_.undoProgression(); };
    clearButton_.onClick = [this] { processor_.clearProgression(); };
    copyButton_.onClick = [this]
    {
        copyProgression();
        copyFeedbackTicks_ = timerHz * 3 / 2;
        copyButton_.setButtonText(utf8(u8"コピーしました"));
    };
    midiButton_.onDragOut = [this] { dragProgressionOut(); };
    midiButton_.onSave = [this] { saveProgression(); };

    // The processor keeps its paused state while the editor is closed.
    if (processor_.isCapturePaused())
    {
        pauseButton_.setToggleState(true, juce::dontSendNotification);
        pauseButton_.setButtonText(utf8(u8"再開"));
    }

    settings_ = processor_.getSettings();
    notationButton_.setNotation(settings_.notation);
    borrowedToggle_.setToggleState(settings_.includeBorrowed, juce::dontSendNotification);
    styleBox_.setSelectedId(static_cast<int>(settings_.style) + 1, juce::dontSendNotification);
    populateKeyMenu();
    setSize(defaultWidth, defaultHeight);
    refreshModel();
    startTimerHz(timerHz);
}

ChordingAudioProcessorEditor::~ChordingAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void ChordingAudioProcessorEditor::populateKeyMenu()
{
    const auto selectedAutomatic = settings_.automaticKey;
    keyBox_.clear(juce::dontSendNotification);
    keyBox_.addItem(utf8(u8"自動"), 1);
    for (int root = 0; root < 12; ++root)
        keyBox_.addItem(keyName({ root, chording::ScaleMode::major, 1.0f }, settings_.notation), root + 2);
    for (int root = 0; root < 12; ++root)
        keyBox_.addItem(keyName({ root, chording::ScaleMode::minor, 1.0f }, settings_.notation), root + 14);

    const auto selectedId = selectedAutomatic ? 1
        : (settings_.keyMode == chording::ScaleMode::major ? settings_.keyRoot + 2
                                                           : settings_.keyRoot + 14);
    keyBox_.setSelectedId(selectedId, juce::dontSendNotification);
}

void ChordingAudioProcessorEditor::applyControls()
{
    const auto keyId = keyBox_.getSelectedId();
    settings_.automaticKey = keyId <= 1;
    if (keyId >= 2 && keyId <= 13)
    {
        settings_.keyRoot = keyId - 2;
        settings_.keyMode = chording::ScaleMode::major;
    }
    else if (keyId >= 14)
    {
        settings_.keyRoot = keyId - 14;
        settings_.keyMode = chording::ScaleMode::minor;
    }
    settings_.style = static_cast<chording::SuggestionStyle>(std::max(0, styleBox_.getSelectedId() - 1));
    settings_.includeBorrowed = borrowedToggle_.getToggleState();
    settings_.notation = notationButton_.getNotation();
    processor_.setSettings(settings_);
    refreshModel();
}

void ChordingAudioProcessorEditor::timerCallback()
{
    if (copyFeedbackTicks_ > 0 && --copyFeedbackTicks_ == 0)
        copyButton_.setButtonText(utf8(u8"コピー"));
    refreshIfChanged();
}

void ChordingAudioProcessorEditor::refreshIfChanged()
{
    if (processor_.getCurrentChord() != currentChord_
        || processor_.getActiveNoteCount() != activeNotes_
        || processor_.getHistoryVersion() != historyVersion_
        || processor_.isMelodyMode() != melodyMode_
        || processor_.getMelodyVersion() != melodyVersion_
        || processor_.getSettingsVersion() != settingsVersion_)
        refreshModel();
}

void ChordingAudioProcessorEditor::refreshModel()
{
    // Versions are read before the data, so a change in between only causes one extra refresh.
    historyVersion_ = processor_.getHistoryVersion();
    melodyVersion_ = processor_.getMelodyVersion();
    melodyMode_ = processor_.isMelodyMode();
    settingsVersion_ = processor_.getSettingsVersion();
    activeNotes_ = processor_.getActiveNoteCount();
    currentChord_ = processor_.getCurrentChord();
    progression_ = processor_.getProgression();
    settings_ = processor_.getSettings();

    const auto unrecorded = processor_.getUnrecordedChord();
    displayedChord_ = currentChord_.isValid() ? currentChord_
        : unrecorded.isValid() ? unrecorded
        : (progression_.empty() ? chording::ChordResult {} : progression_.back());
    const auto heldFor = processor_.getHeldSuggestionChord();
    suggestionsHeld_ = heldFor.isValid();
    suggestionSource_ = suggestionsHeld_ ? heldFor : displayedChord_;

    // Chords tried while the suggestions are held do not move the key either.
    auto keyHistory = progression_;
    if (suggestionSource_.isValid()
        && (keyHistory.empty() || keyHistory.back() != suggestionSource_))
        keyHistory.push_back(suggestionSource_);

    effectiveKey_ = settings_.automaticKey
        ? chording::HarmonyAdvisor::estimateKey(keyHistory)
        : chording::KeySignature { settings_.keyRoot, settings_.keyMode, 1.0f };

    spelling_ = { settings_.notation, effectiveKey_ };

    alternatives_ = chording::ChordDetector::detectAlternatives(displayedChord_.pitchClassMask,
                                                                 displayedChord_.bass);
    suggestions_ = chording::HarmonyAdvisor::suggest(suggestionSource_, effectiveKey_, settings_.style,
                                                      settings_.mood, settings_.includeBorrowed,
                                                      progression_);
    recommendationLevels_ = chording::HarmonyAdvisor::recommendationLevels(suggestions_);
    pattern_ = chording::ProgressionCatalog::find(progression_, effectiveKey_, pattern_.name);
    if (melodyMode_)
        refreshMelody();

    // The selection follows its chord, not its row, and ends when the chord leaves the list.
    if (std::none_of(suggestions_.begin(), suggestions_.end(),
                     [this](const auto& item) { return item.chord == selectedChord_; }))
        selectedChord_ = {};

    showMode();
    updateHistoryButtons();
    repaint();
}

void ChordingAudioProcessorEditor::refreshMelody()
{
    melody_ = processor_.getMelody();
    melodyKey_ = settings_.automaticKey
        ? chording::MelodyPhrase::estimateKey(melody_, progression_.empty() ? nullptr : &effectiveKey_)
        : effectiveKey_;
    melodySpelling_ = { settings_.notation, melodyKey_ };
    segments_ = chording::MelodyPhrase::split(melody_, chordCount_);
    harmonisations_ = chording::HarmonyAdvisor::harmonise(segments_, melodyKey_, settings_.style,
                                                          settings_.includeBorrowed);
    if (hoveredSegment_ >= static_cast<int>(segments_.size()))
        hoveredSegment_ = -1;
}

// The melody view takes over the areas of the current chord and the suggestions.
void ChordingAudioProcessorEditor::showMode()
{
    melodyButton_.setToggleState(melodyMode_, juce::dontSendNotification);
    for (std::size_t index = 0; index < directionButtons_.size(); ++index)
    {
        directionButtons_[index].setVisible(! melodyMode_);
        directionButtons_[index].setToggleState(directionMoods[index] == settings_.mood, juce::dontSendNotification);
    }
    for (std::size_t index = 0; index < countButtons_.size(); ++index)
    {
        countButtons_[index].setVisible(melodyMode_);
        countButtons_[index].setToggleState(chordCounts[index] == chordCount_, juce::dontSendNotification);
    }
    holdButton_.setVisible(! melodyMode_ && suggestionSource_.isValid());
    holdButton_.setToggleState(suggestionsHeld_, juce::dontSendNotification);
    clearMelodyButton_.setVisible(melodyMode_);
    useMelodyButton_.setVisible(melodyMode_);
    clearMelodyButton_.setEnabled(! melody_.empty());
    useMelodyButton_.setEnabled(! harmonisations_.empty());
}

void ChordingAudioProcessorEditor::updateHistoryButtons()
{
    const auto restores = processor_.canRestoreProgression();
    undoButton_.setButtonText(restores ? utf8(u8"消去を戻す") : utf8(u8"1つ取り消す"));
    undoButton_.setEnabled(restores || ! progression_.empty());
    for (auto* button : { &clearButton_, &copyButton_ })
        button->setEnabled(! progression_.empty());
    midiButton_.setEnabled(! progression_.empty());
}

void ChordingAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();

    auto header = bounds.removeFromTop(68).reduced(margin, 16);
    titleArea_ = header.removeFromLeft(124);
    const auto placeCombo = [&header](juce::Rectangle<int>& label, juce::ComboBox& combo,
                                      const int labelWidth, const int comboWidth)
    {
        label = header.removeFromLeft(labelWidth);
        combo.setBounds(header.removeFromLeft(comboWidth));
        header.removeFromLeft(20);
    };
    placeCombo(keyLabelArea_, keyBox_, 34, 122);
    placeCombo(styleLabelArea_, styleBox_, 62, 122);
    melodyButton_.setBounds(header.removeFromLeft(148));
    header.removeFromLeft(20);
    borrowedToggle_.setBounds(header.removeFromLeft(110));
    notationButton_.setBounds(header.removeFromRight(138));

    // Taller windows show a second row of history before the rest grows.
    const auto chipRows = getHeight() >= 870 ? 2 : 1;
    progressionArea_ = bounds.removeFromBottom(60 + chipRows * chipHeight + (chipRows - 1) * chipGap
                                              + patternHeight + 18);
    auto progression = progressionArea_.reduced(margin, 0).withTrimmedBottom(18);
    progressionHeading_ = progression.removeFromTop(60).reduced(0, 14);
    patternArea_ = progression.removeFromBottom(patternHeight).withTrimmedTop(8);
    chipArea_ = progression;
    auto actions = progressionHeading_;
    midiButton_.setBounds(actions.removeFromRight(136));
    actions.removeFromRight(8);
    copyButton_.setBounds(actions.removeFromRight(124));
    actions.removeFromRight(8);
    clearButton_.setBounds(actions.removeFromRight(72));
    actions.removeFromRight(8);
    undoButton_.setBounds(actions.removeFromRight(116));
    actions.removeFromRight(24);
    pauseButton_.setBounds(actions.removeFromRight(92));

    auto content = bounds.reduced(margin, 0).withTrimmedBottom(16);
    currentArea_ = content.removeFromLeft(std::clamp(content.getWidth() * 44 / 100, 410, 640));
    content.removeFromLeft(32);
    suggestionsArea_ = content;

    keyboardArea_ = currentArea_;
    keyboardArea_ = keyboardArea_.removeFromBottom(std::clamp(currentArea_.getHeight() * 36 / 100, 140, 240));

    melodyArea_ = currentArea_.withBottom(keyboardArea_.getY() - 16).withTrimmedTop(36);
    auto melodyActions = melodyArea_.removeFromBottom(34);
    melodyArea_.removeFromBottom(12);
    useMelodyButton_.setBounds(melodyActions.removeFromLeft(148));
    melodyActions.removeFromLeft(8);
    clearMelodyButton_.setBounds(melodyActions.removeFromLeft(136));

    holdButton_.setBounds(suggestionsArea_.withHeight(28).withTrimmedRight(186).removeFromRight(96).translated(0, -1));
    auto rows = suggestionsArea_.withTrimmedTop(34);
    choiceArea_ = rows.removeFromTop(32);
    rows.removeFromTop(10);
    const auto placeChoices = [](juce::Rectangle<int> area, auto& buttons)
    {
        constexpr auto gap = 6;
        const auto number = static_cast<int>(buttons.size());
        const auto width = (area.getWidth() - gap * (number - 1)) / number;
        for (auto& button : buttons)
        {
            button.setBounds(area.removeFromLeft(width));
            area.removeFromLeft(gap);
        }
    };
    placeChoices(choiceArea_, directionButtons_);
    placeChoices(choiceArea_.withTrimmedLeft(76), countButtons_);
    constexpr auto rowGap = 5;
    constexpr auto count = static_cast<int>(suggestionCount);
    const auto rowHeight = (rows.getHeight() - rowGap * (count - 1)) / count;
    for (auto& row : suggestionRows_)
    {
        row = rows.removeFromTop(rowHeight);
        rows.removeFromTop(rowGap);
    }
}

void ChordingAudioProcessorEditor::paint(juce::Graphics& graphics)
{
    graphics.fillAll(background);
    paintHeader(graphics);
    if (melodyMode_)
        paintMelody(graphics);
    else
        paintCurrentChord(graphics);
    paintKeyboard(graphics);
    if (melodyMode_)
        paintHarmonisations(graphics);
    else
        paintSuggestions(graphics);
    paintProgression(graphics);
    paintPattern(graphics);
}

void ChordingAudioProcessorEditor::paintHeader(juce::Graphics& graphics) const
{
    graphics.setColour(textPrimary);
    graphics.setFont(font(26.0f, juce::Font::bold));
    graphics.drawText("Chording", titleArea_, juce::Justification::centredLeft);

    graphics.setColour(textMuted);
    graphics.setFont(font(17.0f));
    graphics.drawText(utf8(u8"キー"), keyLabelArea_, juce::Justification::centredLeft);
    graphics.drawText(utf8(u8"スタイル"), styleLabelArea_, juce::Justification::centredLeft);
}

void ChordingAudioProcessorEditor::paintCurrentChord(juce::Graphics& graphics) const
{
    auto area = currentArea_.withBottom(keyboardArea_.getY() - 16);
    const auto held = currentChord_.isValid();
    const auto known = displayedChord_.isValid();

    auto heading = area.removeFromTop(26);
    graphics.setFont(font(18.0f, juce::Font::bold));
    graphics.setColour(textPrimary);
    graphics.drawText(known && ! held ? utf8(u8"直前のコード") : utf8(u8"現在のコード"), heading,
                      juce::Justification::centredLeft);
    if (held)
    {
        // Certain detections stay quiet; doubtful ones are worth noticing.
        const auto percent = juce::roundToInt(currentChord_.confidence * 100.0f);
        graphics.setColour(percent < 80 ? amber : textMuted);
        graphics.setFont(font(17.0f));
        graphics.drawText(utf8(u8"判定 ") + juce::String(percent) + "%", heading,
                          juce::Justification::centredRight);
    }

    if (! known)
    {
        graphics.setColour(textMuted);
        graphics.setFont(font(24.0f));
        graphics.drawText(utf8(u8"鍵盤でコードを弾いてください"), area, juce::Justification::centredLeft);
        return;
    }

    juce::String alternativeText;
    for (std::size_t index = 1; index < alternatives_.size(); ++index)
    {
        if (! alternatives_[index].isValid())
            continue;
        alternativeText += (alternativeText.isEmpty() ? utf8(u8"別解  ") : juce::String("   "))
            + chordName(alternatives_[index]);
    }
    // At least 88px tall for typical names; only names wider than the area shrink.
    const auto size = std::clamp(static_cast<float>(area.getHeight() - 60) * 0.9f, 88.0f, 210.0f);
    // The name, its notes and the alternatives stay together as one block.
    constexpr auto detailHeight = 60;
    auto block = area.withSizeKeepingCentre(area.getWidth(),
                                            std::min(area.getHeight(), static_cast<int>(size) + detailHeight));
    const auto details = block.removeFromBottom(detailHeight);
    const auto name = chordName(displayedChord_);
    graphics.setColour(held ? mint : mint.withAlpha(0.45f));
    graphics.setFont(fittedFont(name, size, static_cast<float>(block.getWidth()), juce::Font::bold));
    graphics.drawText(name, block, juce::Justification::centredLeft, false);

    graphics.setColour(textPrimary.withAlpha(held ? 1.0f : 0.6f));
    auto notesLine = details.withHeight(28);
    const auto degree = degreeName(displayedChord_);
    const auto degreeFont = font(23.0f, juce::Font::bold);
    graphics.setFont(degreeFont);
    graphics.drawText(degree, notesLine, juce::Justification::centredLeft);
    notesLine.removeFromLeft(juce::roundToInt(juce::GlyphArrangement::getStringWidth(degreeFont, degree)) + 18);
    graphics.setFont(font(23.0f));
    graphics.drawFittedText(pitchList(displayedChord_), notesLine, juce::Justification::centredLeft, 1);
    graphics.setColour(textMuted);
    graphics.setFont(font(18.0f));
    graphics.drawText(alternativeText, details.withTrimmedTop(30), juce::Justification::centredLeft);
}

void ChordingAudioProcessorEditor::paintKeyboard(juce::Graphics& graphics) const
{
    const chording::ChordResult noChord;
    auto previewChord = noChord;
    if (const auto* shown = shownHarmonisation(); melodyMode_ && shown != nullptr && hoveredSegment_ >= 0)
        previewChord = shown->chords[static_cast<std::size_t>(hoveredSegment_)];
    else if (const auto preview = previewedSuggestion(); ! melodyMode_ && preview >= 0)
        previewChord = suggestions_[static_cast<std::size_t>(preview)].chord;
    const auto previewMask = previewChord.pitchClassMask;
    const auto& spelling = melodyMode_ ? melodySpelling_ : spelling_;
    // Held notes light up even before they form a chord.
    const auto held = activeNotes_ > 0;
    const auto activeMask = held ? currentChord_.pitchClassMask
        : melodyMode_ ? std::uint16_t { 0 } : displayedChord_.pitchClassMask;

    for (const auto black : { false, true })
    {
        for (int pitch = 0; pitch < 12; ++pitch)
        {
            if (isBlackKey(pitch) != black)
                continue;
            const auto key = keyBounds(keyboardArea_, pitch);
            const auto active = (activeMask & (1u << pitch)) != 0;
            const auto next = (previewMask & (1u << pitch)) != 0;
            const auto base = black ? background : whiteKey;
            const auto fill = active ? (held ? mint : base.interpolatedWith(mint, 0.4f)) : base;

            if (black)
            {
                graphics.setColour(background);
                graphics.fillRoundedRectangle(key.expanded(2.0f, 0.0f).withBottom(key.getBottom() + 2.0f), 5.0f);
            }
            graphics.setColour(fill);
            graphics.fillRoundedRectangle(key, 4.0f);
            if (black && ! active)
            {
                graphics.setColour(outline);
                graphics.drawRoundedRectangle(key.reduced(0.5f), 4.0f, 1.0f);
            }
            if (next)
            {
                // A ringed dot stays visible on lit keys, so shared notes and new ones both show.
                const auto dot = juce::Rectangle<float>(18.0f, 18.0f)
                    .withCentre({ key.getCentreX(), key.getBottom() - 42.0f });
                graphics.setColour(background);
                graphics.fillEllipse(dot.expanded(2.5f));
                graphics.setColour(recommend);
                graphics.fillEllipse(dot);
            }

            graphics.setColour(active && held ? background : (active || next ? textPrimary : textMuted));
            graphics.setFont(font(black ? 16.0f : 18.0f, active || next ? juce::Font::bold : juce::Font::plain));
            const auto& owner = active && ! melodyMode_ ? displayedChord_ : next ? previewChord : noChord;
            graphics.drawText(juce::String(spelling.note(pitch, owner)),
                              key.withTop(key.getBottom() - 30.0f), juce::Justification::centred, false);
        }
    }
}

void ChordingAudioProcessorEditor::paintSuggestions(juce::Graphics& graphics) const
{
    auto heading = suggestionsArea_.withHeight(26);
    graphics.setColour(textPrimary);
    graphics.setFont(font(18.0f, juce::Font::bold));
    graphics.drawText(utf8(u8"次の候補"), heading.removeFromLeft(84), juce::Justification::centredLeft);

    if (! suggestionSource_.isValid())
    {
        graphics.setColour(textMuted);
        graphics.setFont(font(17.0f));
        graphics.drawText(utf8(u8"弾いたコードに合わせて並びます"), heading, juce::Justification::centredLeft);
    }
    else
    {
        paintRecommendationLegend(graphics, heading.removeFromRight(182));
        heading.setRight(holdButton_.getX() - 8);
        graphics.setColour(suggestionsHeld_ ? recommend : textMuted);
        graphics.setFont(font(17.0f));
        if (suggestionsHeld_)
            graphics.drawFittedText(chordName(suggestionSource_) + utf8(u8" の次で固定中"), heading,
                                    juce::Justification::centredLeft, 1);
        else
            graphics.drawText((settings_.automaticKey ? utf8(u8"推定キー ") : utf8(u8"固定キー "))
                                  + keyName(effectiveKey_, settings_.notation),
                              heading, juce::Justification::centredLeft);
    }

    for (std::size_t index = 0; index < suggestions_.size(); ++index)
        paintSuggestion(graphics, index);
}

void ChordingAudioProcessorEditor::paintRecommendationLegend(juce::Graphics& graphics,
                                                             juce::Rectangle<int> legend) const
{
    graphics.setColour(textMuted);
    graphics.setFont(font(16.0f));
    graphics.drawText(utf8(u8"おすすめ度"), legend.removeFromLeft(72), juce::Justification::centredLeft);
    constexpr std::array legendLevels {
        chording::RecommendationLevel::high,
        chording::RecommendationLevel::medium,
        chording::RecommendationLevel::low
    };
    for (const auto level : legendLevels)
    {
        auto item = legend.removeFromLeft(36);
        const auto style = levelStyle(level);
        graphics.setColour(style.bar);
        graphics.fillRoundedRectangle(item.removeFromLeft(10).withSizeKeepingCentre(10, 10).toFloat(), 2.0f);
        item.removeFromLeft(5);
        graphics.setColour(textMuted);
        graphics.drawText(level == chording::RecommendationLevel::high ? utf8(u8"高")
                          : level == chording::RecommendationLevel::medium ? utf8(u8"中") : utf8(u8"低"),
                          item, juce::Justification::centredLeft);
    }
}

void ChordingAudioProcessorEditor::paintSuggestion(juce::Graphics& graphics, const std::size_t index) const
{
    const auto& suggestion = suggestions_[index];
    if (! suggestion.chord.isValid())
        return;

    const auto row = suggestionRows_[index];
    // Before anything is played there is nothing to rank against, so no level is shown.
    const auto style = levelStyle(suggestionSource_.isValid() ? recommendationLevels_[index]
                                                            : chording::RecommendationLevel::none);
    const auto selected = suggestion.chord == selectedChord_;
    const auto hovered = static_cast<int>(index) == hoveredSuggestion_;

    graphics.setColour(hovered ? panelRaised : panel);
    graphics.fillRoundedRectangle(row.toFloat(), 6.0f);
    graphics.setColour(style.fill);
    graphics.fillRoundedRectangle(row.toFloat(), 6.0f);
    const auto tried = static_cast<int>(index) == triedSuggestion();
    if (tried || selected)
    {
        graphics.setColour(tried ? mint : recommend);
        graphics.drawRoundedRectangle(row.toFloat().reduced(1.0f), 5.0f, 2.0f);
    }

    auto content = row.reduced(8, 0);
    graphics.setColour(style.bar);
    graphics.fillRoundedRectangle(content.removeFromLeft(5).reduced(0, 9).toFloat(), 2.5f);
    content.removeFromLeft(15);

    const auto nameSize = std::clamp(static_cast<float>(row.getHeight()) * 0.55f, 26.0f, 58.0f);
    const auto nameArea = content.removeFromLeft(std::max(160, content.getWidth() * 34 / 100));
    const auto name = chordName(suggestion.chord);
    const auto degreeSize = std::clamp(static_cast<float>(row.getHeight()) * 0.25f, 16.0f, 24.0f);
    // The degree sits under the name; the pair is centred in the row.
    auto nameBlock = nameArea.withSizeKeepingCentre(
        nameArea.getWidth(), std::min(row.getHeight() - 4, static_cast<int>(nameSize + degreeSize)));
    const auto degreeArea = nameBlock.removeFromBottom(static_cast<int>(degreeSize) + 1);
    const auto degree = degreeName(suggestion.chord);
    graphics.setColour(textMuted);
    graphics.setFont(fittedFont(degree, degreeSize, static_cast<float>(degreeArea.getWidth())));
    graphics.drawText(degree, degreeArea, juce::Justification::centredLeft, false);
    graphics.setColour(style.name);
    graphics.setFont(fittedFont(name, nameSize, static_cast<float>(nameArea.getWidth()), juce::Font::bold));
    graphics.drawText(name, nameBlock, juce::Justification::centredLeft, false);
    content.removeFromLeft(12);

    const auto textSize = std::clamp(static_cast<float>(row.getHeight()) * 0.24f, 17.0f, 24.0f);
    auto lines = content.withSizeKeepingCentre(content.getWidth(), static_cast<int>(textSize * 2.7f));
    auto roleLine = lines.removeFromTop(lines.getHeight() / 2);
    const auto role = roleText(suggestion.role);
    graphics.setColour(roleColour(suggestion.role));
    graphics.setFont(font(textSize, juce::Font::bold));
    graphics.drawText(role, roleLine.removeFromLeft(static_cast<int>(textSize * 3.4f)), juce::Justification::centredLeft);
    graphics.setColour(textMuted);
    graphics.setFont(font(textSize));
    graphics.drawFittedText(suggestionDescription(suggestion), roleLine, juce::Justification::centredLeft, 1);
    const auto note = suggestion.repeatsHistory ? utf8(u8"前にも弾いた流れ")
        : suggestion.commonProgression ? utf8(u8"定番の進行") : juce::String();
    if (note.isNotEmpty())
        graphics.drawText(note, lines.removeFromRight(static_cast<int>(textSize * 7.0f)),
                          juce::Justification::centredRight);
    graphics.setColour(textPrimary.withAlpha(0.78f));
    graphics.setFont(font(textSize));
    graphics.drawFittedText(pitchList(suggestion.chord), lines,
                            juce::Justification::centredLeft, 1);
}

void ChordingAudioProcessorEditor::paintProgression(juce::Graphics& graphics) const
{
    graphics.setColour(panel);
    graphics.fillRect(progressionArea_);

    auto heading = progressionHeading_;
    graphics.setColour(textPrimary);
    graphics.setFont(font(18.0f, juce::Font::bold));
    graphics.drawText(utf8(u8"進行履歴"), heading.removeFromLeft(76), juce::Justification::centredLeft);
    graphics.setColour(textMuted);
    graphics.setFont(font(17.0f));
    graphics.drawText(juce::String(progression_.size()) + utf8(u8"コード"), heading.removeFromLeft(80),
                      juce::Justification::centredLeft);

    const auto paused = processor_.isCapturePaused();
    auto status = heading.withRight(pauseButton_.getX() - 12).removeFromRight(120);
    graphics.setColour(textMuted);
    const auto statusText = melodyMode_ ? utf8(u8"メロディ入力中")
        : paused ? utf8(u8"記録停止中") : suggestionsHeld_ ? utf8(u8"試し弾き中") : utf8(u8"記録中");
    graphics.drawText(statusText, status, juce::Justification::centredRight);
    const auto statusWidth = juce::roundToInt(juce::GlyphArrangement::getStringWidth(
        font(17.0f), statusText));
    graphics.setColour(melodyMode_ ? textMuted : paused ? coral : suggestionsHeld_ ? recommend : mint);
    graphics.fillEllipse(static_cast<float>(status.getRight() - statusWidth - 14),
                         static_cast<float>(status.getCentreY()) - 4.0f, 8.0f, 8.0f);

    if (progression_.empty())
    {
        graphics.setColour(textMuted);
        graphics.setFont(font(18.0f));
        graphics.drawText(melodyMode_ ? utf8(u8"メロディから作った進行を、ここに追加できます")
                          : paused ? utf8(u8"「再開」を押すと、弾いたコードをここに記録します")
                                 : utf8(u8"弾いたコードがここに順番に並びます"),
                          chipArea_.withHeight(chipHeight), juce::Justification::centredLeft);
        return;
    }

    struct Chip
    {
        juce::String name;
        juce::String degree;
        int row;
        int x;
        int width;
    };
    const auto chipFont = font(21.0f, juce::Font::bold);
    const auto degreeFont = font(16.0f);
    std::vector<int> widths;
    std::vector<juce::String> names;
    std::vector<juce::String> degrees;
    for (const auto& chord : progression_)
    {
        names.push_back(chordName(chord));
        degrees.push_back(degreeName(chord));
        const auto textWidth = std::max(juce::GlyphArrangement::getStringWidth(chipFont, names.back()),
                                        juce::GlyphArrangement::getStringWidth(degreeFont, degrees.back()));
        widths.push_back(std::max(56, juce::roundToInt(textWidth) + 28));
    }

    // Lays the chips out in reading order from the given chord; empty when they do not all fit.
    const auto rowCount = (chipArea_.getHeight() + chipGap) / (chipHeight + chipGap);
    const auto layoutFrom = [&](const std::size_t first)
    {
        std::vector<Chip> chips;
        const auto indent = first > 0 ? 24 : 0;
        auto x = indent;
        auto row = 0;
        for (auto index = first; index < names.size(); ++index)
        {
            if (x > 0 && x + widths[index] > chipArea_.getWidth())
            {
                x = 0;
                if (++row >= rowCount)
                    return std::vector<Chip> {};
            }
            chips.push_back({ names[index], degrees[index], row, x, widths[index] });
            x += widths[index] + chipGap;
        }
        return chips;
    };
    std::size_t first = 0;
    auto chips = layoutFrom(first);
    while (chips.empty() && first + 1 < names.size())
        chips = layoutFrom(++first);

    if (first > 0)
    {
        graphics.setColour(textMuted);
        graphics.setFont(font(21.0f));
        graphics.drawText(utf8(u8"…"), chipArea_.withSize(20, chipHeight), juce::Justification::centredLeft, false);
    }
    for (std::size_t index = 0; index < chips.size(); ++index)
    {
        const auto& chip = chips[index];
        const auto area = juce::Rectangle<int>(chipArea_.getX() + chip.x,
                                               chipArea_.getY() + chip.row * (chipHeight + chipGap),
                                               chip.width, chipHeight);
        const auto latest = index + 1 == chips.size();
        graphics.setColour(latest ? mint.withAlpha(0.18f) : panelRaised);
        graphics.fillRoundedRectangle(area.toFloat(), 5.0f);
        auto text = area.reduced(0, 5);
        graphics.setColour(textMuted);
        graphics.setFont(degreeFont);
        graphics.drawText(chip.degree, text.removeFromBottom(17), juce::Justification::centred, false);
        graphics.setColour(latest ? mint : textPrimary);
        graphics.setFont(chipFont);
        graphics.drawText(chip.name, text, juce::Justification::centred, false);
    }
}

void ChordingAudioProcessorEditor::paintPattern(juce::Graphics& graphics) const
{
    if (progression_.empty())
        return;
    auto line = patternArea_.withHeight(patternArea_.getHeight() / 2);
    const auto secondLine = line.translated(0, line.getHeight());
    if (! pattern_.isValid())
    {
        graphics.setColour(textMuted);
        graphics.setFont(font(17.0f));
        graphics.drawText(utf8(u8"定番の進行に当てはまると、ここに名前と続きが出ます"), line,
                          juce::Justification::centredLeft);
        return;
    }

    const auto draw = [&graphics](juce::Rectangle<int>& area, const juce::String& text,
                                  const juce::Font& textFont, const juce::Colour colour, const int gap)
    {
        const auto width = juce::roundToInt(std::ceil(juce::GlyphArrangement::getStringWidth(textFont, text))) + 1;
        graphics.setColour(colour);
        graphics.setFont(textFont);
        graphics.drawText(text, area.removeFromLeft(std::min(width, area.getWidth())),
                          juce::Justification::centredLeft, false);
        area.removeFromLeft(gap);
    };

    const auto passed = pattern_.chordsSince > 0;
    const auto plain = font(17.0f);
    draw(line, utf8(passed ? std::u8string_view { u8"直前の型" } : std::u8string_view { u8"進行の型" }), plain, textMuted, 12);
    draw(line, utf8(pattern_.name), font(20.0f, juce::Font::bold), textPrimary.withAlpha(passed ? 0.6f : 1.0f), 10);
    if (! pattern_.complete || pattern_.altered)
        draw(line, pattern_.complete ? utf8(u8"を崩した形") : utf8(u8"の途中"), plain, textMuted, 10);
    line.removeFromLeft(10);
    for (std::size_t index = 0; index < pattern_.chords.size(); ++index)
    {
        if (index == pattern_.repeatLength)
            draw(line, utf8(u8"→"), plain, textMuted, 10);
        const auto next = static_cast<int>(index) == pattern_.next;
        const auto current = ! passed && index == pattern_.position;
        // The same colours as everywhere: mint is where you are, blue is what could come next.
        draw(line, chordName(pattern_.chords[index]), font(20.0f, next || current ? juce::Font::bold : juce::Font::plain),
             next ? recommend : current ? mint : textPrimary.withAlpha(0.75f), 14);
    }

    auto variations = secondLine;
    draw(variations, utf8(u8"崩し方"), plain, textMuted, 12);
    for (const auto& variation : pattern_.variations)
    {
        draw(variations, chordName(variation.original) + utf8(u8" を "), plain, textPrimary.withAlpha(0.75f), 0);
        draw(variations, chordName(variation.replacement), font(18.0f, juce::Font::bold), textPrimary, 0);
        draw(variations, utf8(u8" に"), plain, textPrimary.withAlpha(0.75f), 8);
        draw(variations, utf8(variation.effect), plain, textMuted, 28);
    }
}

void ChordingAudioProcessorEditor::paintMelody(juce::Graphics& graphics) const
{
    graphics.setColour(textPrimary);
    graphics.setFont(font(18.0f, juce::Font::bold));
    graphics.drawText(utf8(u8"メロディとコード"), currentArea_.withHeight(26), juce::Justification::centredLeft);

    const auto* shown = shownHarmonisation();
    if (shown == nullptr)
    {
        auto area = melodyArea_.withSizeKeepingCentre(melodyArea_.getWidth(), 76);
        graphics.setColour(textMuted);
        graphics.setFont(font(24.0f));
        graphics.drawText(utf8(u8"メロディを1音ずつ弾いてください"), area.removeFromTop(40), juce::Justification::centredLeft);
        graphics.setFont(font(17.0f));
        graphics.drawText(utf8(u8"途中で間をあけても、続きから入力できます"), area, juce::Justification::centredLeft);
        return;
    }

    for (std::size_t index = 0; index < segments_.size(); ++index)
    {
        const auto cell = segmentCell(index);
        const auto hovered = static_cast<int>(index) == hoveredSegment_;
        graphics.setColour(hovered ? panelRaised : panel);
        graphics.fillRoundedRectangle(cell.toFloat(), 6.0f);
        auto text = cell.reduced(10, 6);
        const auto name = juce::String(melodySpelling_.chord(shown->chords[index]));
        const auto chordArea = text.removeFromTop(text.getHeight() * 55 / 100);
        graphics.setColour(recommend);
        graphics.setFont(fittedFont(name, std::clamp(static_cast<float>(chordArea.getHeight()) * 0.9f, 24.0f, 44.0f),
                                    static_cast<float>(chordArea.getWidth()), juce::Font::bold));
        graphics.drawText(name, chordArea, juce::Justification::centredLeft, false);

        juce::String notes;
        for (std::size_t note = 0; note < segments_[index].noteCount; ++note)
            notes += (note == 0 ? "" : " ")
                + juce::String(melodySpelling_.note(melody_[segments_[index].firstNote + note].note % 12,
                                                    shown->chords[index]));
        graphics.setColour(textPrimary.withAlpha(0.78f));
        graphics.setFont(font(18.0f));
        graphics.drawText(notes, text, juce::Justification::centredLeft, true);
    }
}

void ChordingAudioProcessorEditor::paintHarmonisations(juce::Graphics& graphics) const
{
    auto heading = suggestionsArea_.withHeight(26);
    graphics.setColour(textPrimary);
    graphics.setFont(font(18.0f, juce::Font::bold));
    graphics.drawText(utf8(u8"合うコード進行"), heading.removeFromLeft(130), juce::Justification::centredLeft);
    graphics.setColour(textMuted);
    graphics.setFont(font(17.0f));
    graphics.drawText(harmonisations_.empty() ? utf8(u8"弾くとここに並びます")
                          : (settings_.automaticKey ? utf8(u8"推定キー ") : utf8(u8"固定キー "))
                              + keyName(melodyKey_, settings_.notation),
                      heading, juce::Justification::centredLeft);
    graphics.drawText(utf8(u8"コード数"), choiceArea_.withWidth(76), juce::Justification::centredLeft);

    const auto* shown = shownHarmonisation();
    for (std::size_t index = 0; index < std::min(harmonisations_.size(), suggestionRows_.size()); ++index)
    {
        const auto& item = harmonisations_[index];
        const auto row = suggestionRows_[index];
        const auto selected = &item == shown;
        graphics.setColour(static_cast<int>(index) == hoveredSuggestion_ ? panelRaised : panel);
        graphics.fillRoundedRectangle(row.toFloat(), 6.0f);
        if (selected)
        {
            graphics.setColour(recommend.withAlpha(0.2f));
            graphics.fillRoundedRectangle(row.toFloat(), 6.0f);
            graphics.setColour(recommend);
            graphics.drawRoundedRectangle(row.toFloat().reduced(1.0f), 5.0f, 2.0f);
        }
        auto content = row.reduced(16, 0);
        graphics.setColour(selected ? textPrimary : textMuted);
        graphics.setFont(font(17.0f));
        graphics.drawText(moodText(item.mood), content.removeFromLeft(78), juce::Justification::centredLeft);

        // Columns line up between rows, so the differences stand out.
        const auto count = static_cast<int>(item.chords.size());
        const auto width = std::min(content.getWidth() / count, 130);
        graphics.setColour(textPrimary);
        for (const auto& chord : item.chords)
        {
            const auto cell = content.removeFromLeft(width).withTrimmedRight(6);
            const auto name = juce::String(melodySpelling_.chord(chord));
            graphics.setFont(fittedFont(name, 28.0f, static_cast<float>(cell.getWidth()), juce::Font::bold));
            graphics.drawText(name, cell, juce::Justification::centredLeft, false);
        }
    }
}

const chording::Harmonisation* ChordingAudioProcessorEditor::shownHarmonisation() const
{
    if (harmonisations_.empty())
        return nullptr;
    const auto found = std::ranges::find(harmonisations_, shownMood_, &chording::Harmonisation::mood);
    return found == harmonisations_.end() ? &harmonisations_.front() : &*found;
}

juce::Rectangle<int> ChordingAudioProcessorEditor::segmentCell(const std::size_t index) const
{
    constexpr auto gap = 6;
    const auto count = static_cast<int>(segments_.size());
    const auto rows = count > 4 ? 2 : 1;
    const auto columns = std::max(1, (count + rows - 1) / rows);
    const auto width = (melodyArea_.getWidth() - gap * (columns - 1)) / columns;
    const auto height = std::min((melodyArea_.getHeight() - gap * (rows - 1)) / rows, 104);
    const auto position = static_cast<int>(index);
    return { melodyArea_.getX() + position % columns * (width + gap),
             melodyArea_.getY() + position / columns * (height + gap), width, height };
}

int ChordingAudioProcessorEditor::segmentAt(const juce::Point<int> position) const
{
    if (melodyMode_)
        for (std::size_t index = 0; index < segments_.size(); ++index)
            if (segmentCell(index).contains(position))
                return static_cast<int>(index);
    return -1;
}

int ChordingAudioProcessorEditor::suggestionAt(const juce::Point<int> position) const
{
    if (melodyMode_)
    {
        for (std::size_t index = 0; index < std::min(harmonisations_.size(), suggestionRows_.size()); ++index)
            if (suggestionRows_[index].contains(position))
                return static_cast<int>(index);
        return -1;
    }
    for (std::size_t index = 0; index < suggestionRows_.size(); ++index)
        if (suggestions_[index].chord.isValid() && suggestionRows_[index].contains(position))
            return static_cast<int>(index);
    return -1;
}

int ChordingAudioProcessorEditor::previewedSuggestion() const
{
    if (hoveredSuggestion_ >= 0
        && suggestions_[static_cast<std::size_t>(hoveredSuggestion_)].chord.isValid())
        return hoveredSuggestion_;
    for (std::size_t index = 0; index < suggestions_.size(); ++index)
        if (selectedChord_.isValid() && suggestions_[index].chord == selectedChord_)
            return static_cast<int>(index);
    return -1;
}

// The row of the chord being tried while the suggestions are held. An inversion counts as
// its root position chord unless it is listed itself.
int ChordingAudioProcessorEditor::triedSuggestion() const
{
    if (! suggestionsHeld_ || ! displayedChord_.isValid() || displayedChord_ == suggestionSource_)
        return -1;
    auto sameChord = -1;
    for (std::size_t index = 0; index < suggestions_.size(); ++index)
    {
        const auto& chord = suggestions_[index].chord;
        if (chord.root != displayedChord_.root || chord.quality != displayedChord_.quality)
            continue;
        if (chord.bass == displayedChord_.bass)
            return static_cast<int>(index);
        if (chord.bass == chord.root)
            sameChord = static_cast<int>(index);
    }
    return sameChord;
}

void ChordingAudioProcessorEditor::mouseDown(const juce::MouseEvent& event)
{
    const auto index = suggestionAt(event.getPosition());
    if (index < 0)
        return;
    if (melodyMode_)
    {
        shownMood_ = harmonisations_[static_cast<std::size_t>(index)].mood;
        repaint();
        return;
    }
    const auto& chord = suggestions_[static_cast<std::size_t>(index)].chord;
    selectedChord_ = chord == selectedChord_ ? chording::ChordResult {} : chord;
    repaint();
}

void ChordingAudioProcessorEditor::mouseMove(const juce::MouseEvent& event)
{
    const auto index = suggestionAt(event.getPosition());
    const auto segment = segmentAt(event.getPosition());
    if (index == hoveredSuggestion_ && segment == hoveredSegment_)
        return;
    hoveredSuggestion_ = index;
    hoveredSegment_ = segment;
    repaint();
}

void ChordingAudioProcessorEditor::mouseExit(const juce::MouseEvent&)
{
    if (hoveredSuggestion_ < 0 && hoveredSegment_ < 0)
        return;
    hoveredSuggestion_ = -1;
    hoveredSegment_ = -1;
    repaint();
}

void ChordingAudioProcessorEditor::copyProgression() const
{
    juce::String text;
    for (std::size_t index = 0; index < progression_.size(); ++index)
    {
        if (index > 0) text += " - ";
        text += chordName(progression_[index]);
    }
    if (text.isNotEmpty())
        juce::SystemClipboard::copyTextToClipboard(text);
}

// One file name is reused, so dragging repeatedly does not pile up temporary files.
void ChordingAudioProcessorEditor::dragProgressionOut()
{
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("Chording").getChildFile("Chording progression.mid");
    if (file.getParentDirectory().createDirectory().wasOk() && writeProgression(file))
        juce::DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this);
}

void ChordingAudioProcessorEditor::saveProgression()
{
    fileChooser_ = std::make_unique<juce::FileChooser>(
        utf8(u8"進行をMIDIファイルに保存"),
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Chording progression.mid"),
        "*.mid");
    fileChooser_->launchAsync(
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
            | juce::FileBrowserComponent::warnAboutOverwriting,
        [this](const juce::FileChooser& chooser)
        {
            const auto file = chooser.getResult();
            if (file != juce::File() && ! writeProgression(file.withFileExtension("mid")))
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Chording",
                                                       utf8(u8"MIDIファイルを保存できませんでした"));
        });
}

bool ChordingAudioProcessorEditor::writeProgression(const juce::File& file) const
{
    const auto bytes = chording::ProgressionMidi::write(progression_);
    return ! bytes.empty() && file.replaceWithData(bytes.data(), bytes.size());
}

juce::String ChordingAudioProcessorEditor::chordName(const chording::ChordResult& chord) const
{
    return juce::String(spelling_.chord(chord));
}

juce::String ChordingAudioProcessorEditor::degreeName(const chording::ChordResult& chord) const
{
    return juce::String(spelling_.degree(chord));
}

juce::String ChordingAudioProcessorEditor::keyName(const chording::KeySignature& key,
                                                    const chording::Notation notation)
{
    return juce::String(chording::NoteSpelling::tonic(key.root, key.mode, notation))
        + (key.mode == chording::ScaleMode::major ? " major" : " minor");
}

juce::String ChordingAudioProcessorEditor::moodText(const chording::Mood mood)
{
    switch (mood)
    {
        case chording::Mood::neutral: return utf8(u8"素直");
        case chording::Mood::bright: return utf8(u8"明るい");
        case chording::Mood::melancholy: return utf8(u8"切ない");
        case chording::Mood::tension: return utf8(u8"緊張");
        case chording::Mood::surprise: return utf8(u8"意外");
        case chording::Mood::settle: return utf8(u8"落ち着く");
        case chording::Mood::lift: return utf8(u8"盛り上がる");
    }
    return {};
}

juce::String ChordingAudioProcessorEditor::roleText(const chording::HarmonicRole role)
{
    switch (role)
    {
        case chording::HarmonicRole::tonic: return utf8(u8"安定");
        case chording::HarmonicRole::predominant: return utf8(u8"展開");
        case chording::HarmonicRole::dominant: return utf8(u8"緊張");
        case chording::HarmonicRole::relative: return utf8(u8"滑らか");
        case chording::HarmonicRole::borrowed: return utf8(u8"意外性");
        case chording::HarmonicRole::colour: return utf8(u8"色彩");
    }
    return {};
}

juce::String ChordingAudioProcessorEditor::roleDescription(const chording::HarmonicRole role)
{
    switch (role)
    {
        case chording::HarmonicRole::dominant: return utf8(u8"解決へ向かう緊張感");
        case chording::HarmonicRole::predominant: return utf8(u8"次の展開を準備");
        case chording::HarmonicRole::borrowed: return utf8(u8"キー外の響きを加える");
        case chording::HarmonicRole::relative: return utf8(u8"共通音の多い移動");
        case chording::HarmonicRole::tonic:
        case chording::HarmonicRole::colour: return utf8(u8"安定した着地点");
    }
    return {};
}

juce::String ChordingAudioProcessorEditor::suggestionDescription(
    const chording::ChordSuggestion& suggestion) const
{
    if (suggestion.reason == chording::SuggestionReason::inversion)
        return utf8(u8"ベースを滑らかにつなぐ");
    if (! suggestion.resolution.isValid())
        return roleDescription(suggestion.role);

    const auto target = chordName(suggestion.resolution);
    switch (suggestion.reason)
    {
        case chording::SuggestionReason::suspension: return target + utf8(u8" へ進む前のタメ");
        case chording::SuggestionReason::secondaryDominant: return target + utf8(u8" へ強く向かう");
        case chording::SuggestionReason::relatedTwo: return target + utf8(u8" と組むツーファイブ");
        case chording::SuggestionReason::passing: return target + utf8(u8" へ半音でつなぐ");
        case chording::SuggestionReason::borrowed: return utf8(u8"キー外の響きから ") + target + utf8(u8" へ");
        case chording::SuggestionReason::tritoneSubstitute: return utf8(u8"裏コードで ") + target + utf8(u8" へ");
        case chording::SuggestionReason::diatonic:
        case chording::SuggestionReason::inversion: break;
    }
    return target + utf8(u8" へ向かう");
}

// Notes in ascending order from the root, the way a chord is usually spelled.
juce::String ChordingAudioProcessorEditor::pitchList(const chording::ChordResult& chord) const
{
    juce::String result;
    for (int interval = 0; interval < 12; ++interval)
    {
        const auto pitch = (std::max(0, chord.root) + interval) % 12;
        if ((chord.pitchClassMask & (1u << pitch)) == 0)
            continue;
        if (result.isNotEmpty()) result += "  ";
        result += juce::String(spelling_.note(pitch, chord));
    }
    return result;
}
