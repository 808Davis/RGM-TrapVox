#include "PluginEditor.h"

namespace
{
    juce::String noteName (float midi)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int n = juce::roundToInt (midi);
        return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
    }

    void styleSmallLabel (juce::Label& l, const juce::String& text, float size, juce::Colour c,
                          juce::Justification j = juce::Justification::centred)
    {
        l.setText (text, juce::dontSendNotification);
        l.setJustificationType (j);
        l.setFont (juce::Font (juce::FontOptions (size)));
        l.setColour (juce::Label::textColourId, c);
        l.setInterceptsMouseClicks (false, false);
    }
}

//==============================================================================
// LookAndFeel
//==============================================================================
TrapVoxLookAndFeel::TrapVoxLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId,        ui::text);
    setColour (juce::Slider::textBoxOutlineColourId,     juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId,  juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId,   ui::accent.withAlpha (0.4f));
    setColour (juce::Label::textColourId,                ui::text);
    setColour (juce::ComboBox::backgroundColourId,       ui::card);
    setColour (juce::ComboBox::textColourId,             ui::text);
    setColour (juce::ComboBox::outlineColourId,          ui::stroke);
    setColour (juce::ComboBox::arrowColourId,            ui::accent);
    setColour (juce::PopupMenu::backgroundColourId,      ui::card);
    setColour (juce::PopupMenu::textColourId,            ui::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, ui::accent.withAlpha (0.35f));
    setColour (juce::PopupMenu::highlightedTextColourId, ui::text);
}

void TrapVoxLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float startAngle, float endAngle,
                                           juce::Slider& slider)
{
    auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto  centre = bounds.getCentre();
    const float arcR   = radius - 3.0f;
    const float angle  = startAngle + sliderPos * (endAngle - startAngle);

    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    const float zeroPos = bipolar ? (float) slider.valueToProportionOfLength (0.0) : 0.0f;
    const float zeroAngle = startAngle + zeroPos * (endAngle - startAngle);

    // Pista
    juce::Path trackPath;
    trackPath.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (ui::track);
    g.strokePath (trackPath, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Valor
    const float a0 = bipolar ? juce::jmin (zeroAngle, angle) : startAngle;
    const float a1 = bipolar ? juce::jmax (zeroAngle, angle) : angle;
    if (a1 - a0 > 0.001f)
    {
        juce::Path valuePath;
        valuePath.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, a0, a1, true);
        g.setGradientFill (juce::ColourGradient (ui::accent2, centre.x, centre.y + arcR,
                                                 ui::accent,  centre.x, centre.y - arcR, false));
        g.strokePath (valuePath, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Cuerpo
    const float bodyR = radius * 0.66f;
    g.setGradientFill (juce::ColourGradient (ui::knobTop, centre.x, centre.y - bodyR,
                                             ui::knobBot, centre.x, centre.y + bodyR, false));
    g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
    g.setColour (ui::stroke);
    g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.0f);

    // Indicador
    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -bodyR + 3.0f, 3.0f, bodyR * 0.42f, 1.5f);
    g.setColour (ui::text);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
}

void TrapVoxLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const float h = 18.0f, w = 32.0f;
    auto pill = juce::Rectangle<float> (r.getX() + 2.0f, r.getCentreY() - h * 0.5f, w, h);
    const bool on = b.getToggleState();

    g.setColour (on ? ui::accent.withAlpha (0.85f) : ui::track);
    g.fillRoundedRectangle (pill, h * 0.5f);
    if (highlighted)
    {
        g.setColour (ui::text.withAlpha (0.15f));
        g.drawRoundedRectangle (pill, h * 0.5f, 1.0f);
    }

    const float d = h - 6.0f;
    const float cx = on ? pill.getRight() - 3.0f - d : pill.getX() + 3.0f;
    g.setColour (ui::text);
    g.fillEllipse (cx, pill.getY() + 3.0f, d, d);

    g.setColour (on ? ui::text : ui::dim);
    g.setFont (juce::Font (juce::FontOptions (12.5f)));
    const int tx = (int) (pill.getRight() + 6.0f);
    g.drawText (b.getButtonText(), tx, 0, b.getWidth() - tx, b.getHeight(), juce::Justification::centredLeft, false);
}

//==============================================================================
// Knob
//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, const juce::String& name)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 16);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f,
                                juce::MathConstants<float>::pi * 2.8f, true);
    slider.setMouseDragSensitivity (180);
    addAndMakeVisible (slider);

    styleSmallLabel (label, name, 12.5f, ui::dim);
    addAndMakeVisible (label);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, slider);
}

void Knob::resized()
{
    auto b = getLocalBounds();
    label.setBounds (b.removeFromBottom (18));
    slider.setBounds (b);
}

//==============================================================================
// TuneExtras
//==============================================================================
TuneExtras::TuneExtras (juce::AudioProcessorValueTreeState& apvts)
{
    styleSmallLabel (keyLabel,   "Key",   12.5f, ui::dim);
    styleSmallLabel (scaleLabel, "Scale", 12.5f, ui::dim);
    styleSmallLabel (readout,    "--",    12.5f, ui::accent2);
    addAndMakeVisible (keyLabel);
    addAndMakeVisible (scaleLabel);
    addAndMakeVisible (readout);

    keyBox.addItemList ({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
    scaleBox.addItemList ({ "Chromatic", "Major", "Minor", "Minor Pent.", "Major Pent.", "Harm. Minor" }, 1);
    addAndMakeVisible (keyBox);
    addAndMakeVisible (scaleBox);

    keyAttach   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ids::tuneKey, keyBox);
    scaleAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ids::tuneScale, scaleBox);
}

void TuneExtras::resized()
{
    auto b = getLocalBounds().reduced (4, 0);
    keyLabel.setBounds (b.removeFromTop (16));
    keyBox.setBounds (b.removeFromTop (26));
    b.removeFromTop (6);
    scaleLabel.setBounds (b.removeFromTop (16));
    scaleBox.setBounds (b.removeFromTop (26));
    b.removeFromTop (8);
    readout.setBounds (b.removeFromTop (20));
}

//==============================================================================
// AlignExtras
//==============================================================================
AlignExtras::AlignExtras (juce::AudioProcessorValueTreeState& apvts)
{
    styleSmallLabel (caption, "Sync to guide (sidechain)", 11.0f, ui::dim);
    styleSmallLabel (info1, "No sidechain", 12.0f, ui::dim);
    styleSmallLabel (info2, "", 12.0f, ui::accent2);
    addAndMakeVisible (caption);
    addAndMakeVisible (toggle);
    addAndMakeVisible (info1);
    addAndMakeVisible (info2);
    attach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ids::alignOn, toggle);
}

void AlignExtras::resized()
{
    auto b = getLocalBounds().reduced (4, 0);
    b.removeFromTop (14);
    toggle.setBounds (b.removeFromTop (26));
    b.removeFromTop (8);
    caption.setBounds (b.removeFromTop (16));
    b.removeFromTop (14);
    info1.setBounds (b.removeFromTop (18));
    info2.setBounds (b.removeFromTop (18));
}

//==============================================================================
// DelayExtras
//==============================================================================
DelayExtras::DelayExtras (juce::AudioProcessorValueTreeState& apvts)
{
    styleSmallLabel (timeLabel, "Time", 12.5f, ui::dim);
    addAndMakeVisible (timeLabel);

    timeBox.addItemList ({ "1/16", "1/8T", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" }, 1);
    addAndMakeVisible (timeBox);
    addAndMakeVisible (ping);

    timeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ids::dlyDiv, timeBox);
    pingAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ids::dlyPing, ping);
}

void DelayExtras::resized()
{
    auto b = getLocalBounds().reduced (4, 0);
    b.removeFromTop (22);
    timeLabel.setBounds (b.removeFromTop (18));
    timeBox.setBounds (b.removeFromTop (28));
    b.removeFromTop (14);
    ping.setBounds (b.removeFromTop (26));
}

//==============================================================================
// Meter
//==============================================================================
void Meter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto labelArea = b.removeFromBottom (16.0f);
    auto bar = b.reduced (b.getWidth() * 0.3f, 2.0f);

    g.setColour (ui::track);
    g.fillRoundedRectangle (bar, 3.0f);

    if (gr)
    {
        const float f = juce::jlimit (0.0f, 1.0f, value / 18.0f);
        auto fill = bar.withHeight (bar.getHeight() * f);
        g.setColour (ui::accent);
        g.fillRoundedRectangle (fill, 3.0f);
    }
    else
    {
        const float f = juce::jlimit (0.0f, 1.0f, (value + 60.0f) / 60.0f);
        auto fill = bar.withTrimmedTop (bar.getHeight() * (1.0f - f));
        g.setGradientFill (juce::ColourGradient (ui::hot, bar.getX(), bar.getY(),
                                                 ui::accent2, bar.getX(), bar.getBottom(), false));
        g.fillRoundedRectangle (fill, 3.0f);
    }

    g.setColour (ui::dim);
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    g.drawText (title, labelArea.toNearestInt(), juce::Justification::centred);
}

//==============================================================================
// Editor
//==============================================================================
TrapVoxAudioProcessorEditor::TrapVoxAudioProcessorEditor (TrapVoxAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      hpf       (p.apvts, ids::hpf,       "High-Pass"),
      deess     (p.apvts, ids::deess,     "De-Ess"),
      tuneSpeed (p.apvts, ids::tuneSpeed, "Speed"),
      tuneAmt   (p.apvts, ids::tuneAmt,   "Amount"),
      comp      (p.apvts, ids::comp,      "Compress"),
      punch     (p.apvts, ids::punch,     "Punch"),
      smash     (p.apvts, ids::smash,     "Smash"),
      mud       (p.apvts, ids::mud,       "Mud Cut"),
      body      (p.apvts, ids::body,      "Body"),
      presence  (p.apvts, ids::presence,  "Presence"),
      air       (p.apvts, ids::air,       "Air"),
      bright    (p.apvts, ids::bright,    "Bright"),
      drive     (p.apvts, ids::drive,     "Drive"),
      crisp     (p.apvts, ids::crisp,     "Crisp"),
      crispFreq (p.apvts, ids::crispFreq, "Crisp Freq"),
      crispColor (p.apvts, ids::crispColor, "Color"),
      doubler   (p.apvts, ids::doubler,   "Double"),
      dlyMix    (p.apvts, ids::dlyMix,    "Mix"),
      dlyFb     (p.apvts, ids::dlyFb,     "Feedback"),
      rvbMix    (p.apvts, ids::rvbMix,    "Mix"),
      rvbSize   (p.apvts, ids::rvbSize,   "Size"),
      rvbDamp   (p.apvts, ids::rvbDamp,   "Damp"),
      rvbPre    (p.apvts, ids::rvbPre,    "Pre-Delay"),
      duck      (p.apvts, ids::duck,      "FX Duck"),
      outGain   (p.apvts, ids::outGain,   "Output"),
      tuneExtras (p.apvts),
      alignExtras (p.apvts),
      delayExtras (p.apvts)
{
    setLookAndFeel (&laf);

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &hpf, &deess, &tuneExtras, &tuneSpeed, &tuneAmt, &comp, &punch, &smash,
             &mud, &body, &presence, &air, &bright, &drive, &crisp, &crispFreq, &crispColor,
             &doubler, &alignExtras, &dlyMix, &dlyFb, &delayExtras,
             &rvbMix, &rvbSize, &rvbDamp, &rvbPre, &duck, &outGain,
             &limiter, &meterIn, &meterGr, &meterOut, &presetBox, &presetLabel })
        addAndMakeVisible (c);

    limiterAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ids::limiter, limiter);

    secClean.items   = { &hpf, &deess };
    secTune.items    = { &tuneExtras, &tuneSpeed, &tuneAmt };
    secDyn.items     = { &comp, &punch, &smash };
    secTone.items    = { &mud, &body, &presence, &air, &bright };
    secExciter.items = { &drive, &crisp, &crispFreq, &crispColor };
    secVoices.items  = { &doubler, &alignExtras };
    secDelay.items   = { &dlyMix, &dlyFb, &delayExtras };
    secReverb.items  = { &rvbMix, &rvbSize, &rvbDamp, &rvbPre };

    // Presets
    styleSmallLabel (presetLabel, "PRESET", 11.0f, ui::dim, juce::Justification::centredRight);

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0) proc.setCurrentProgram (idx);
    };

    setSize (1200, 700);
    setResizable (false, false);
    startTimerHz (30);
}

TrapVoxAudioProcessorEditor::~TrapVoxAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TrapVoxAudioProcessorEditor::timerCallback()
{
    const float inP  = proc.meterIn.exchange (0.0f);
    const float outP = proc.meterOut.exchange (0.0f);
    const float gr   = proc.meterGr.exchange (0.0f);

    auto toDb = [] (float lin) { return lin > 1.0e-4f ? 20.0f * std::log10 (lin) : -60.0f; };

    dbIn  = juce::jmax (toDb (inP),  dbIn  - 2.0f);
    dbOut = juce::jmax (toDb (outP), dbOut - 2.0f);
    grDb  = juce::jmax (gr,          grDb  - 0.8f);

    meterIn.setValue (dbIn);
    meterOut.setValue (dbOut);
    meterGr.setValue (grDb);

    // Lecturas de afinación y alineación
    const float det = proc.infoDetMidi.load();
    const float tgt = proc.infoTgtMidi.load();
    tuneExtras.setReadout (det < 0.0f ? juce::String ("--") : noteName (det) + "  >  " + noteName (tgt));

    const bool guide = proc.infoGuide.load();
    alignExtras.setReadout (guide ? "Guide: OK" : "No sidechain",
                            guide ? juce::String (proc.infoAlignMs.load(), 1) + " ms shift" : juce::String());
}

void TrapVoxAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (ui::bgTop, 0.0f, 0.0f, ui::bg, 0.0f, (float) getHeight(), false));
    g.fillAll();

    // Título
    g.setColour (ui::text);
    g.setFont (juce::Font (juce::FontOptions (30.0f, juce::Font::bold)));
    g.drawText ("TRAPVOX", titleArea.withHeight (36), juce::Justification::centredLeft);
    g.setColour (ui::accent);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("VOCAL CHAIN  -  tune - clean - punch - crisp - fx", titleArea.withTrimmedTop (34),
                juce::Justification::topLeft);

    // Tarjetas
    for (auto* s : { &secClean, &secTune, &secDyn, &secTone, &secExciter, &secVoices, &secDelay, &secReverb, &secOut })
    {
        auto a = s->area.toFloat();
        g.setColour (ui::card);
        g.fillRoundedRectangle (a, 12.0f);
        g.setColour (ui::stroke);
        g.drawRoundedRectangle (a.reduced (0.5f), 12.0f, 1.0f);

        g.setColour (ui::dim);
        g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
        g.drawText (s->title, a.reduced (14.0f, 0.0f).withHeight (26.0f), juce::Justification::centredLeft);
        g.setColour (ui::accent);
        g.fillRoundedRectangle (a.getX() + 14.0f, a.getY() + 24.0f, 18.0f, 2.0f, 1.0f);
    }
}

void TrapVoxAudioProcessorEditor::layoutRow (juce::Rectangle<int> row, std::vector<Section*> sections)
{
    const int gap = 10;
    int units = 0;
    for (auto* s : sections) units += (int) s->items.size();

    const int usable = row.getWidth() - gap * ((int) sections.size() - 1);
    const float unitW = (float) usable / (float) units;

    int x = row.getX();
    for (auto* s : sections)
    {
        const int w = juce::roundToInt (unitW * (float) s->items.size());
        s->area = { x, row.getY(), w, row.getHeight() };

        auto inner = s->area.withTrimmedTop (30).reduced (6, 4);
        const int itemW = inner.getWidth() / (int) s->items.size();
        for (size_t i = 0; i < s->items.size(); ++i)
            s->items[i]->setBounds (inner.getX() + (int) i * itemW, inner.getY(), itemW, inner.getHeight());

        x += w + gap;
    }
}

void TrapVoxAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto header = area.removeFromTop (60);
    titleArea = header.removeFromLeft (440);
    auto presetArea = header.removeFromRight (330).withSizeKeepingCentre (330, 30);
    presetLabel.setBounds (presetArea.removeFromLeft (70));
    presetArea.removeFromLeft (8);
    presetBox.setBounds (presetArea);

    area.removeFromTop (6);

    // Panel de salida a la derecha (ocupa las 3 filas)
    auto right = area.removeFromRight (176);
    area.removeFromRight (10);
    secOut.area = right;
    {
        auto inner = right.withTrimmedTop (30).reduced (10, 4);
        auto meters = inner.removeFromTop (juce::jmax (150, inner.getHeight() - 190));
        const int mw = meters.getWidth() / 3;
        meterIn.setBounds  (meters.removeFromLeft (mw));
        meterGr.setBounds  (meters.removeFromLeft (mw));
        meterOut.setBounds (meters);

        inner.removeFromTop (6);
        auto knobs = inner.removeFromTop (118);
        duck.setBounds (knobs.removeFromLeft (knobs.getWidth() / 2));
        outGain.setBounds (knobs);

        inner.removeFromTop (6);
        limiter.setBounds (inner.removeFromTop (26));
    }

    // Tres filas de secciones
    const int rowGap = 10;
    const int rowH = (area.getHeight() - 2 * rowGap) / 3;
    auto row1 = area.removeFromTop (rowH);
    area.removeFromTop (rowGap);
    auto row2 = area.removeFromTop (rowH);
    area.removeFromTop (rowGap);
    auto row3 = area;

    layoutRow (row1, { &secClean, &secTune, &secDyn });
    layoutRow (row2, { &secTone, &secExciter, &secVoices });
    layoutRow (row3, { &secDelay, &secReverb });
}
