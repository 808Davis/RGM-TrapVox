#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
namespace
{
    using Attr = juce::AudioParameterFloatAttributes;

    juce::String fmtDb  (float v, int) { return juce::String (v, 1) + " dB"; }
    juce::String fmtPct (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
    juce::String fmtMs  (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; }
    juce::String fmtHz  (float v, int)
    {
        return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz"
                            : juce::String (juce::roundToInt (v)) + " Hz";
    }
    juce::String fmtColor (float v, int)
    {
        if (v < 0.2f) return "Tube";
        if (v > 0.8f) return "Transistor";
        return juce::String (juce::roundToInt (v * 100.0f)) + " %";
    }

    float parseNumber (const juce::String& s)
    {
        return s.retainCharacters ("-0123456789.").getFloatValue();
    }

    float parseHz (const juce::String& s)
    {
        const float v = parseNumber (s);
        return s.containsIgnoreCase ("k") ? v * 1000.0f : v;
    }

    std::unique_ptr<juce::AudioParameterFloat> makeFloat (const char* id, const char* name,
                                                          juce::NormalisableRange<float> range, float def,
                                                          juce::String (*fmt) (float, int),
                                                          float parseScale = 1.0f, bool hz = false)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, range, def,
            Attr().withStringFromValueFunction (fmt)
                  .withValueFromStringFunction ([parseScale, hz] (const juce::String& s)
                  {
                      if (s.equalsIgnoreCase ("tube")) return 0.0f;
                      if (s.equalsIgnoreCase ("transistor")) return 1.0f;
                      return hz ? parseHz (s) : parseNumber (s) * parseScale;
                  }));
    }

    void storeMax (std::atomic<float>& a, float v)
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }

    // Presets: lo que no se menciona vuelve al valor por defecto.
    struct Preset
    {
        const char* name;
        std::vector<std::pair<const char*, float>> values;
    };

    const std::vector<Preset>& presets()
    {
        static const std::vector<Preset> list =
        {
            { "Init", {} },

            { "Crispy Melodic",
              { { ids::hpf, 90 }, { ids::deess, 0.5f }, { ids::tuneKey, 9 }, { ids::tuneScale, 3 },
                { ids::tuneSpeed, 0.85f }, { ids::tuneAmt, 1.0f },
                { ids::comp, 0.6f }, { ids::punch, 0.45f }, { ids::smash, 0.4f },
                { ids::mud, 0.3f }, { ids::presence, 2.5f }, { ids::air, 3.0f }, { ids::bright, 0.45f },
                { ids::drive, 0.3f }, { ids::crisp, 0.6f }, { ids::crispFreq, 4500 }, { ids::crispColor, 0.4f },
                { ids::doubler, 0.35f }, { ids::dlyMix, 0.4f }, { ids::dlyDiv, 4 }, { ids::dlyFb, 0.38f },
                { ids::rvbMix, 0.4f }, { ids::rvbSize, 0.6f }, { ids::rvbDamp, 0.55f }, { ids::rvbPre, 35 },
                { ids::duck, 0.6f } } },

            { "Hard Trap Tuned",
              { { ids::hpf, 100 }, { ids::deess, 0.45f }, { ids::tuneKey, 0 }, { ids::tuneScale, 0 },
                { ids::tuneSpeed, 0.95f }, { ids::tuneAmt, 1.0f },
                { ids::comp, 0.75f }, { ids::punch, 0.6f }, { ids::smash, 0.6f },
                { ids::mud, 0.4f }, { ids::body, 1.0f }, { ids::presence, 2.0f }, { ids::air, 2.0f },
                { ids::bright, 0.3f }, { ids::drive, 0.45f }, { ids::crisp, 0.5f }, { ids::crispFreq, 3800 },
                { ids::crispColor, 0.6f }, { ids::dlyMix, 0.25f }, { ids::dlyDiv, 2 }, { ids::dlyFb, 0.25f },
                { ids::rvbMix, 0.25f }, { ids::rvbSize, 0.35f }, { ids::rvbDamp, 0.7f }, { ids::rvbPre, 15 },
                { ids::duck, 0.7f } } },

            { "Melodic Trap Lead",
              { { ids::hpf, 90 }, { ids::deess, 0.45f }, { ids::comp, 0.55f }, { ids::punch, 0.45f },
                { ids::smash, 0.25f }, { ids::mud, 0.25f }, { ids::presence, 2.5f }, { ids::air, 4.0f },
                { ids::bright, 0.3f }, { ids::drive, 0.25f }, { ids::crisp, 0.4f },
                { ids::doubler, 0.35f }, { ids::dlyMix, 0.45f }, { ids::dlyDiv, 4 }, { ids::dlyFb, 0.38f },
                { ids::rvbMix, 0.45f }, { ids::rvbSize, 0.6f }, { ids::rvbDamp, 0.55f }, { ids::rvbPre, 35 },
                { ids::duck, 0.6f } } },

            { "Dark Trap Verse",
              { { ids::hpf, 100 }, { ids::deess, 0.35f }, { ids::comp, 0.7f }, { ids::punch, 0.6f },
                { ids::smash, 0.35f }, { ids::mud, 0.4f }, { ids::body, 1.5f }, { ids::presence, 1.5f },
                { ids::air, 0.5f }, { ids::bright, 0.15f }, { ids::drive, 0.35f }, { ids::crisp, 0.25f },
                { ids::crispColor, 0.2f }, { ids::doubler, 0.1f }, { ids::dlyMix, 0.25f }, { ids::dlyDiv, 2 },
                { ids::dlyFb, 0.25f }, { ids::rvbMix, 0.25f }, { ids::rvbSize, 0.35f }, { ids::rvbDamp, 0.7f },
                { ids::rvbPre, 15 }, { ids::duck, 0.7f } } },

            { "Clean Rap Vocal",
              { { ids::hpf, 85 }, { ids::deess, 0.5f }, { ids::comp, 0.6f }, { ids::punch, 0.55f },
                { ids::smash, 0.2f }, { ids::mud, 0.3f }, { ids::presence, 3.0f }, { ids::air, 3.0f },
                { ids::bright, 0.25f }, { ids::drive, 0.1f }, { ids::crisp, 0.3f },
                { ids::dlyMix, 0.2f }, { ids::dlyDiv, 2 }, { ids::dlyFb, 0.2f }, { ids::rvbMix, 0.2f },
                { ids::rvbSize, 0.3f }, { ids::rvbDamp, 0.6f }, { ids::rvbPre, 20 }, { ids::duck, 0.6f } } },

            { "Ad-Libs Wide",
              { { ids::hpf, 150 }, { ids::deess, 0.4f }, { ids::comp, 0.5f }, { ids::punch, 0.3f },
                { ids::smash, 0.3f }, { ids::mud, 0.4f }, { ids::body, -2.0f }, { ids::presence, 3.5f },
                { ids::air, 5.0f }, { ids::bright, 0.4f }, { ids::drive, 0.4f }, { ids::crisp, 0.5f },
                { ids::doubler, 0.6f }, { ids::dlyMix, 0.6f }, { ids::dlyDiv, 3 }, { ids::dlyFb, 0.5f },
                { ids::rvbMix, 0.55f }, { ids::rvbSize, 0.7f }, { ids::rvbDamp, 0.5f }, { ids::rvbPre, 20 },
                { ids::duck, 0.5f } } },

            { "Lo-Fi Telephone",
              { { ids::hpf, 280 }, { ids::deess, 0.2f }, { ids::comp, 0.7f }, { ids::punch, 0.3f },
                { ids::mud, 0.0f }, { ids::body, -6.0f }, { ids::presence, 6.0f }, { ids::air, -6.0f },
                { ids::drive, 0.7f }, { ids::rvbMix, 0.15f }, { ids::rvbSize, 0.25f }, { ids::rvbDamp, 0.8f },
                { ids::rvbPre, 10 } } },
        };
        return list;
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout TrapVoxAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (makeFloat (ids::inGain,   "Input",         { -12.0f, 12.0f, 0.1f }, 0.0f, fmtDb));
    layout.add (makeFloat (ids::hpf,      "High-Pass",     { 20.0f, 300.0f, 1.0f, 0.5f }, 80.0f, fmtHz, 1.0f, true));
    layout.add (makeFloat (ids::deess,    "De-Ess",        { 0.0f, 1.0f, 0.001f }, 0.3f, fmtPct, 0.01f));

    // Afinación
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::tuneKey, 1 }, "Tune Key",
                    StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::tuneScale, 1 }, "Tune Scale",
                    StringArray { "Chromatic", "Major", "Minor", "Minor Pent.", "Major Pent.", "Harm. Minor" }, 0));
    layout.add (makeFloat (ids::tuneSpeed, "Tune Speed",   { 0.0f, 1.0f, 0.001f }, 0.7f, fmtPct, 0.01f));
    layout.add (makeFloat (ids::tuneAmt,   "Tune Amount",  { 0.0f, 1.0f, 0.001f }, 0.0f, fmtPct, 0.01f));

    layout.add (makeFloat (ids::comp,     "Compress",      { 0.0f, 1.0f, 0.001f }, 0.5f, fmtPct, 0.01f));
    layout.add (makeFloat (ids::punch,    "Punch",         { 0.0f, 1.0f, 0.001f }, 0.5f, fmtPct, 0.01f));
    layout.add (makeFloat (ids::smash,    "Smash",         { 0.0f, 1.0f, 0.001f }, 0.0f, fmtPct, 0.01f));

    layout.add (makeFloat (ids::mud,      "Mud Cut",       { 0.0f, 1.0f, 0.001f }, 0.2f, fmtPct, 0.01f));
    layout.add (makeFloat (ids::body,     "Body",          { -6.0f, 6.0f, 0.1f },  0.0f, fmtDb));
    layout.add (makeFloat (ids::presence, "Presence",      { -6.0f, 9.0f, 0.1f },  2.0f, fmtDb));
    layout.add (makeFloat (ids::air,      "Air",           { -6.0f, 9.0f, 0.1f },  2.0f, fmtDb));
    layout.add (makeFloat (ids::bright,   "Bright",        { 0.0f, 1.0f, 0.001f }, 0.0f, fmtPct, 0.01f));

    layout.add (makeFloat (ids::drive,    "Drive",         { 0.0f, 1.0f, 0.001f }, 0.2f, fmtPct, 0.01f));
    layout.add (makeFloat (ids::crisp,    "Crisp",         { 0.0f, 1.0f, 0.001f }, 0.0f, fmtPct, 0.01f));
    layout.add (makeFloat (ids::crispFreq, "Crisp Freq",   { 2000.0f, 10000.0f, 1.0f, 0.5f }, 4500.0f, fmtHz, 1.0f, true));
    layout.add (makeFloat (ids::crispColor, "Crisp Color", { 0.0f, 1.0f, 0.001f }, 0.5f, fmtColor, 0.01f));
    layout.add (makeFloat (ids::doubler,  "Double",        { 0.0f, 1.0f, 0.001f }, 0.0f, fmtPct, 0.01f));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::alignOn, 1 }, "Align", false));

    layout.add (makeFloat (ids::dlyMix,   "Delay Mix",     { 0.0f, 1.0f, 0.001f }, 0.0f, fmtPct, 0.01f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::dlyDiv, 1 }, "Delay Time",
                    StringArray { "1/16", "1/8T", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" }, 2));
    layout.add (makeFloat (ids::dlyFb,    "Delay Feedback", { 0.0f, 0.9f, 0.001f }, 0.35f, fmtPct, 0.01f));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::dlyPing, 1 }, "Ping-Pong", true));

    layout.add (makeFloat (ids::rvbMix,   "Reverb Mix",    { 0.0f, 1.0f, 0.001f }, 0.0f, fmtPct, 0.01f));
    layout.add (makeFloat (ids::rvbSize,  "Reverb Size",   { 0.0f, 1.0f, 0.001f }, 0.5f, fmtPct, 0.01f));
    layout.add (makeFloat (ids::rvbDamp,  "Reverb Damp",   { 0.0f, 1.0f, 0.001f }, 0.5f, fmtPct, 0.01f));
    layout.add (makeFloat (ids::rvbPre,   "Pre-Delay",     { 0.0f, 120.0f, 1.0f }, 30.0f, fmtMs));

    layout.add (makeFloat (ids::duck,     "FX Ducking",    { 0.0f, 1.0f, 0.001f }, 0.5f, fmtPct, 0.01f));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::limiter, 1 }, "Limiter", true));
    layout.add (makeFloat (ids::outGain,  "Output",        { -12.0f, 12.0f, 0.1f }, 0.0f, fmtDb));

    return layout;
}

//==============================================================================
TrapVoxAudioProcessor::TrapVoxAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    raw = { get (ids::inGain), get (ids::hpf), get (ids::deess), get (ids::comp), get (ids::punch),
            get (ids::smash), get (ids::mud), get (ids::body), get (ids::presence), get (ids::air),
            get (ids::bright), get (ids::drive), get (ids::crisp), get (ids::crispFreq),
            get (ids::crispColor), get (ids::doubler),
            get (ids::tuneKey), get (ids::tuneScale), get (ids::tuneSpeed), get (ids::tuneAmt),
            get (ids::alignOn),
            get (ids::dlyMix), get (ids::dlyDiv), get (ids::dlyFb), get (ids::dlyPing),
            get (ids::rvbMix), get (ids::rvbSize), get (ids::rvbDamp), get (ids::rvbPre), get (ids::duck),
            get (ids::limiter), get (ids::outGain) };
}

bool TrapVoxAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != out)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto& sc = layouts.inputBuses.getReference (1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void TrapVoxAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    chain.prepare (sampleRate);
    const int cap = juce::jmax (samplesPerBlock, 4096);
    scratchR.assign ((size_t) cap, 0.0f);
    guideBuf.assign ((size_t) cap, 0.0f);
    setLatencySamples (chain.getLatencySamples());
}

tv::VocalParams TrapVoxAudioProcessor::readParams() const
{
    tv::VocalParams p;
    p.inGainDb   = raw.inGain->load();
    p.hpfHz      = raw.hpf->load();
    p.deess      = raw.deess->load();
    p.tuneKey    = juce::jlimit (0, 11, juce::roundToInt (raw.tuneKey->load()));
    p.tuneScale  = juce::jlimit (0, 5,  juce::roundToInt (raw.tuneScale->load()));
    p.tuneSpeed  = raw.tuneSpeed->load();
    p.tuneAmount = raw.tuneAmt->load();
    p.alignOn    = raw.alignOn->load() > 0.5f;
    p.comp       = raw.comp->load();
    p.punch      = raw.punch->load();
    p.smash      = raw.smash->load();
    p.mudCut     = raw.mud->load();
    p.bodyDb     = raw.body->load();
    p.presenceDb = raw.presence->load();
    p.airDb      = raw.air->load();
    p.bright     = raw.bright->load();
    p.drive      = raw.drive->load();
    p.crisp      = raw.crisp->load();
    p.crispFreq  = raw.crispFreq->load();
    p.crispColor = raw.crispColor->load();
    p.doubler    = raw.doubler->load();
    p.dlyMix     = raw.dlyMix->load();
    p.dlyFeedback = raw.dlyFb->load();
    p.dlyPingPong = raw.dlyPing->load() > 0.5f;
    p.rvbMix     = raw.rvbMix->load();
    p.rvbSize    = raw.rvbSize->load();
    p.rvbDamp    = raw.rvbDamp->load();
    p.rvbPreMs   = raw.rvbPre->load();
    p.duck       = raw.duck->load();
    p.limiter    = raw.limiter->load() > 0.5f;
    p.outGainDb  = raw.outGain->load();

    // Tiempo del delay sincronizado al tempo del host (140 BPM si no hay información)
    double bpm = 140.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                if (*b > 20.0) bpm = *b;

    static const float beats[] = { 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
    const int div = juce::jlimit (0, 6, juce::roundToInt (raw.dlyDiv->load()));
    p.dlyTimeSec = juce::jlimit (0.02f, 3.9f, (float) (60.0 / bpm) * beats[div]);
    return p;
}

void TrapVoxAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numMain = getMainBusNumInputChannels();
    const int n       = buffer.getNumSamples();

    if (numMain < 1 || n == 0)
        return;

    // Sidechain (voz guía) si el host lo conecta
    const float* scL = nullptr;
    const float* scR = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        if (sc.getNumChannels() > 0)
        {
            scL = sc.getReadPointer (0);
            scR = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : scL;
        }
    }

    const auto vp = readParams();
    float* l = buffer.getWritePointer (0);
    float* r = numMain > 1 ? buffer.getWritePointer (1) : nullptr;
    tv::BlockMeters m;

    int pos = 0;
    const int cap = (int) scratchR.size();
    while (pos < n)
    {
        const int len = juce::jmin (n - pos, cap);

        const float* guide = nullptr;
        if (scL != nullptr)
        {
            for (int i = 0; i < len; ++i)
                guideBuf[(size_t) i] = 0.5f * (scL[pos + i] + scR[pos + i]);
            guide = guideBuf.data();
        }

        tv::BlockMeters bm;
        if (r != nullptr)
        {
            bm = chain.process (l + pos, r + pos, len, vp, guide);
        }
        else
        {
            // Pista mono: se procesa como estéreo interno (R = copia de L) y solo se escribe L.
            std::copy (l + pos, l + pos + len, scratchR.begin());
            bm = chain.process (l + pos, scratchR.data(), len, vp, guide);
        }

        m.inPeak    = juce::jmax (m.inPeak,  bm.inPeak);
        m.outPeak   = juce::jmax (m.outPeak, bm.outPeak);
        m.maxGrDb   = juce::jmax (m.maxGrDb, bm.maxGrDb);
        m.alignMs   = bm.alignMs;
        m.guideSeen = bm.guideSeen;
        m.detMidi   = bm.detMidi;
        m.tgtMidi   = bm.tgtMidi;
        pos += len;
    }

    storeMax (meterIn,  m.inPeak);
    storeMax (meterOut, m.outPeak);
    storeMax (meterGr,  m.maxGrDb);
    infoAlignMs.store (m.alignMs, std::memory_order_relaxed);
    infoDetMidi.store (m.detMidi, std::memory_order_relaxed);
    infoTgtMidi.store (m.tgtMidi, std::memory_order_relaxed);
    infoGuide.store (m.guideSeen, std::memory_order_relaxed);
}

//==============================================================================
juce::AudioProcessorEditor* TrapVoxAudioProcessor::createEditor()
{
    return new TrapVoxAudioProcessorEditor (*this);
}

int TrapVoxAudioProcessor::getNumPrograms() { return (int) presets().size(); }

const juce::String TrapVoxAudioProcessor::getProgramName (int index)
{
    const auto& list = presets();
    return juce::isPositiveAndBelow (index, (int) list.size()) ? juce::String (list[(size_t) index].name)
                                                               : juce::String();
}

void TrapVoxAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, getNumPrograms() - 1, index);
    currentProgram = index;
    applyPreset (index);
}

void TrapVoxAudioProcessor::applyPreset (int index)
{
    // 1) todo a valores por defecto
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());

    // 2) valores del preset (el sidechain/alineación se deja como estaba: depende del enrutado)
    for (const auto& kv : presets()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (kv.first))
            rp->setValueNotifyingHost (rp->convertTo0to1 (kv.second));
}

//==============================================================================
void TrapVoxAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("program", currentProgram);
        copyXmlToBinary (*xml, destData);
    }
}

void TrapVoxAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            currentProgram = juce::jlimit (0, getNumPrograms() - 1, xml->getIntAttribute ("program", 0));
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
        }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TrapVoxAudioProcessor();
}
