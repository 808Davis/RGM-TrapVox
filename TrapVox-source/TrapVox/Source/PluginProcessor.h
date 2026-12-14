#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>

#include "DSP/VocalChain.h"
#include "Parameters.h"

class TrapVoxAudioProcessor : public juce::AudioProcessor
{
public:
    TrapVoxAudioProcessor();
    ~TrapVoxAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TrapVox"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // Medidores (el editor los lee con exchange(0): "máximo desde la última lectura")
    std::atomic<float> meterIn  { 0.0f };
    std::atomic<float> meterOut { 0.0f };
    std::atomic<float> meterGr  { 0.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    tv::VocalParams readParams() const;
    void applyPreset (int index);

    struct Raw
    {
        std::atomic<float> *inGain, *hpf, *deess, *comp, *punch, *mud, *body, *presence, *air,
                           *drive, *doubler, *dlyMix, *dlyDiv, *dlyFb, *dlyPing,
                           *rvbMix, *rvbSize, *rvbDamp, *rvbPre, *duck, *limiter, *outGain;
    } raw {};

    tv::VocalChain chain;
    std::vector<float> scratchR;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrapVoxAudioProcessor)
};
