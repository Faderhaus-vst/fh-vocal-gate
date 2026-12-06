#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PbFrame.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout NoiseGateProcessor::createParameters()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    const auto db = [] (float v, int) { return String (v, 1) + " dB"; };
    const auto ms = [] (float v, int) { return v < 10.0f ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms"; };

    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "threshold", 1 }, "param.threshold", NormalisableRange<float> (-80.0f, 0.0f, 0.1f), -45.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db)));

    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "hysteresis", 1 }, "param.hysteresis", NormalisableRange<float> (0.0f, 12.0f, 0.5f), 4.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db)));

    NormalisableRange<float> attackRange (0.1f, 50.0f, 0.1f);
    attackRange.setSkewForCentre (3.0f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "attack", 1 }, "param.attack", attackRange, 1.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (ms)));

    NormalisableRange<float> holdRange (NoiseGate::minHoldMs, 500.0f, 1.0f);
    holdRange.setSkewForCentre (60.0f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "hold", 1 }, "param.hold", holdRange, 50.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (ms)));

    NormalisableRange<float> releaseRange (5.0f, 2000.0f, 1.0f);
    releaseRange.setSkewForCentre (150.0f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "release", 1 }, "param.release", releaseRange, 150.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (ms)));

    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "range", 1 }, "param.range", NormalisableRange<float> (NoiseGate::minRangeDb, 0.0f, 0.5f), -40.0f,
        AudioParameterFloatAttributes().withLabel ("dB")
                                       .withStringFromValueFunction ([] (float v, int)
                                       {
                                           return v <= NoiseGate::minRangeDb ? String::fromUTF8 ("−∞ dB") : String (v, 1) + " dB";
                                       })));

    // Erkennung und Modus: Sidechain-Filter wirken nur auf die Erkennung, Vorlauf verzögert den Klang (= Latenz)
    const auto hz = [] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
    NormalisableRange<float> hpRange (NoiseGate::minScHpHz, NoiseGate::maxScHpHz, 1.0f);
    hpRange.setSkewForCentre (80.0f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "schp", 1 }, "param.schp", hpRange, 80.0f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([hz] (float v, int n)
        {
            return v <= NoiseGate::minScHpHz ? pb::tr ("kit.off") : hz (v, n);
        })));

    NormalisableRange<float> lpRange (NoiseGate::minScLpHz, NoiseGate::maxScLpHz, 10.0f);
    lpRange.setSkewForCentre (6000.0f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "sclp", 1 }, "param.sclp", lpRange, NoiseGate::maxScLpHz,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([hz] (float v, int n)
        {
            return v >= NoiseGate::maxScLpHz ? pb::tr ("kit.off") : hz (v, n);
        })));

    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "lookahead", 1 }, "param.lookahead", NormalisableRange<float> (0.0f, NoiseGate::maxLookaheadMs, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
        {
            return v <= 0.0f ? pb::tr ("kit.off") : String (v, 1) + " ms";
        })));

    layout.add (std::make_unique<pb::Translated<AudioParameterBool>> (ParameterID { "expander", 1 }, "param.expander", false, pb::translatedOnOff()));

    NormalisableRange<float> ratioRange (NoiseGate::minExpanderRatio, NoiseGate::maxExpanderRatio, 0.1f);
    ratioRange.setSkewForCentre (2.5f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "expratio", 1 }, "param.expratio", ratioRange, 2.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return "1:" + String (v, 1); })));

    return layout;
}

NoiseGateProcessor::NoiseGateProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "NoiseGate", createParameters()),
      hostLanguage (*this)
{
    thresholdParam  = params.getRawParameterValue ("threshold");
    hysteresisParam = params.getRawParameterValue ("hysteresis");
    attackParam     = params.getRawParameterValue ("attack");
    holdParam       = params.getRawParameterValue ("hold");
    releaseParam    = params.getRawParameterValue ("release");
    rangeParam      = params.getRawParameterValue ("range");
    scHpParam       = params.getRawParameterValue ("schp");
    scLpParam       = params.getRawParameterValue ("sclp");
    lookaheadParam  = params.getRawParameterValue ("lookahead");
    expanderParam   = params.getRawParameterValue ("expander");
    expRatioParam   = params.getRawParameterValue ("expratio");

    // Vorlauf = Latenz: bei Änderung vom Message-Thread aus (Preset, Oberfläche) sofort melden, sonst asynchron
    params.addParameterListener ("lookahead", this);
}

bool NoiseGateProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto in = layout.getMainInputChannelSet();
    const auto out = layout.getMainOutputChannelSet();
    return in == out && (in == AudioChannelSet::mono() || in == AudioChannelSet::stereo());
}

void NoiseGateProcessor::prepareToPlay (double sampleRate, int)
{
    gate.prepare (sampleRate);
    currentSampleRate = sampleRate;
    setLatencySamples (NoiseGate::lookaheadSamples (lookaheadParam->load(), sampleRate));
}

NoiseGate::Settings NoiseGateProcessor::currentSettings() const noexcept
{
    NoiseGate::Settings s;
    s.thresholdDb  = thresholdParam->load();
    s.hysteresisDb = hysteresisParam->load();
    s.attackMs     = attackParam->load();
    s.holdMs       = holdParam->load();
    s.releaseMs    = releaseParam->load();
    s.rangeDb      = rangeParam->load();
    s.scHpHz        = scHpParam->load();
    s.scLpHz        = scLpParam->load();
    s.lookaheadMs   = lookaheadParam->load();
    s.expander      = expanderParam->load() > 0.5f;
    s.expanderRatio = expRatioParam->load();
    return s;
}

void NoiseGateProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    // Vorlauf geändert: neue Latenz dem Host melden (nicht vom Audio-Thread aus)
    if (currentSampleRate > 0.0 && NoiseGate::lookaheadSamples (lookaheadParam->load(), currentSampleRate) != getLatencySamples())
        triggerAsyncUpdate();

    gate.process (buffer.getArrayOfWritePointers(), jmin (2, buffer.getNumChannels()), buffer.getNumSamples(),
                  currentSettings());
}

NoiseGateProcessor::~NoiseGateProcessor()
{
    params.removeParameterListener ("lookahead", this);
}

void NoiseGateProcessor::parameterChanged (const String&, float)
{
    if (MessageManager::getInstanceWithoutCreating() != nullptr && MessageManager::getInstance()->isThisTheMessageThread())
        handleAsyncUpdate();
    else
        triggerAsyncUpdate();
}

void NoiseGateProcessor::handleAsyncUpdate()
{
    if (currentSampleRate > 0.0)
        setLatencySamples (NoiseGate::lookaheadSamples (lookaheadParam->load(), currentSampleRate));
}

void NoiseGateProcessor::getStateInformation (MemoryBlock& destData)
{
    if (presetManager != nullptr)
        presetManager->writeModifiedFlag();   // "*" nach dem Neuladen erhalten
    if (auto xml = params.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void NoiseGateProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName (params.state.getType()))
    {
        params.replaceState (ValueTree::fromXml (*xml));
        presets().stateRestored();
    }
}

//--- Presets / Programme (wie kit/PbPlugin.cpp) ----------------------------------
pb::PresetManager& NoiseGateProcessor::presets()
{
    if (presetManager == nullptr)
        presetManager = std::make_unique<pb::PresetManager> (params, getFactoryPresets(), String (JucePlugin_Name));
    return *presetManager;
}

int NoiseGateProcessor::getNumPrograms()
{
    return 1 + (int) presets().getFactoryPresets().size();
}

int NoiseGateProcessor::getCurrentProgram()
{
    auto& p = presets();
    if (p.currentIsUser())
        return 0;
    const auto& list = p.getFactoryPresets();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].name == p.getCurrentName() && list[i].category == p.getCurrentCategory())
            return (int) i + 1;
    return 0;
}

void NoiseGateProcessor::setCurrentProgram (int index)
{
    // Gleiches Programm nicht neu laden: manche Hosts melden das Programm nach dem Laden eines Projekts
    // noch einmal - das würde verstellte Werte auf das Preset zurücksetzen.
    if (index == getCurrentProgram() && ! presets().currentIsUser())
        return;
    if (index <= 0) presets().loadDefault();
    else            presets().loadFactory (index - 1);
}

const String NoiseGateProcessor::getProgramName (int index)
{
    if (index <= 0)
        return pb::tr ("Standard");
    const auto& list = presets().getFactoryPresets();
    if (! isPositiveAndBelow (index - 1, (int) list.size()))
        return {};
    const auto& p = list[(size_t) index - 1];
    return pb::programName (p.category, p.name);
}

AudioProcessorEditor* NoiseGateProcessor::createEditor()
{
    return new pb::frame::Framed<NoiseGateEditor> (*this, pb::frame::Kind::gold);   // Goldrahmen (Vocal-Reihe)
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NoiseGateProcessor();
}
