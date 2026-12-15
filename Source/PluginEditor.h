#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <vector>

#include "PluginProcessor.h"

//==============================================================================
namespace ui
{
    const juce::Colour bg        { 0xff0b0c11 };
    const juce::Colour bgTop     { 0xff151826 };
    const juce::Colour card      { 0xff141722 };
    const juce::Colour stroke    { 0xff262a3b };
    const juce::Colour track     { 0xff2a2e42 };
    const juce::Colour text      { 0xffe8eaf2 };
    const juce::Colour dim       { 0xff7c819a };
    const juce::Colour accent    { 0xffa78bfa };   // violeta
    const juce::Colour accent2   { 0xff22d3ee };   // cian
    const juce::Colour hot       { 0xfffb7185 };   // rojo/rosa para medidores
    const juce::Colour knobTop   { 0xff30354d };
    const juce::Colour knobBot   { 0xff1a1d2c };
}

//==============================================================================
class TrapVoxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TrapVoxLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

//==============================================================================
// Perilla con nombre y valor, enlazada a un parámetro.
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, const juce::String& name);
    void resized() override;

private:
    juce::Slider slider;
    juce::Label  label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Dos selectores (tonalidad y escala) y lectura de la nota detectada.
class TuneExtras : public juce::Component
{
public:
    explicit TuneExtras (juce::AudioProcessorValueTreeState& apvts);
    void resized() override;
    void setReadout (const juce::String& s) { readout.setText (s, juce::dontSendNotification); }

private:
    juce::Label keyLabel, scaleLabel, readout;
    juce::ComboBox keyBox, scaleBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAttach, scaleAttach;
};

// Interruptor de alineación y lecturas (sidechain, desplazamiento).
class AlignExtras : public juce::Component
{
public:
    explicit AlignExtras (juce::AudioProcessorValueTreeState& apvts);
    void resized() override;
    void setReadout (const juce::String& line1, const juce::String& line2)
    {
        info1.setText (line1, juce::dontSendNotification);
        info2.setText (line2, juce::dontSendNotification);
    }

private:
    juce::ToggleButton toggle { "Align" };
    juce::Label info1, info2, caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attach;
};

// Selector de tiempo del delay + interruptor ping-pong.
class DelayExtras : public juce::Component
{
public:
    explicit DelayExtras (juce::AudioProcessorValueTreeState& apvts);
    void resized() override;

private:
    juce::Label  timeLabel;
    juce::ComboBox timeBox;
    juce::ToggleButton ping { "Ping-Pong" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> timeAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   pingAttach;
};

// Medidor vertical (nivel en dBFS, o reducción de ganancia en dB).
class Meter : public juce::Component
{
public:
    Meter (juce::String name, bool isGainReduction) : title (std::move (name)), gr (isGainReduction) {}
    void setValue (float v) { value = v; repaint(); }
    void paint (juce::Graphics&) override;

private:
    juce::String title;
    bool gr;
    float value = 0.0f;
};

//==============================================================================
class TrapVoxAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit TrapVoxAudioProcessorEditor (TrapVoxAudioProcessor&);
    ~TrapVoxAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct Section
    {
        explicit Section (juce::String t) : title (std::move (t)) {}

        juce::String title;
        juce::Rectangle<int> area;
        std::vector<juce::Component*> items;
    };

    void layoutRow (juce::Rectangle<int> row, std::vector<Section*> sections);

    TrapVoxAudioProcessor& proc;
    TrapVoxLookAndFeel laf;

    juce::ComboBox presetBox;
    juce::Label presetLabel;

    Knob hpf, deess, tuneSpeed, tuneAmt, comp, punch, smash, mud, body, presence, air, bright,
         drive, crisp, crispFreq, crispColor, doubler,
         dlyMix, dlyFb, rvbMix, rvbSize, rvbDamp, rvbPre, duck, outGain;
    TuneExtras  tuneExtras;
    AlignExtras alignExtras;
    DelayExtras delayExtras;
    juce::ToggleButton limiter { "Limiter" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limiterAttach;

    Meter meterIn  { "IN",  false };
    Meter meterGr  { "GR",  true  };
    Meter meterOut { "OUT", false };
    float dbIn = -60.0f, dbOut = -60.0f, grDb = 0.0f;

    Section secClean  { "CLEAN" },    secTune   { "TUNE" },     secDyn    { "DYNAMICS" },
            secTone   { "TONE" },     secExciter { "EXCITER" }, secVoices { "VOICES" },
            secDelay  { "DELAY" },    secReverb { "REVERB" },   secOut    { "OUTPUT" };

    juce::Rectangle<int> titleArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrapVoxAudioProcessorEditor)
};
