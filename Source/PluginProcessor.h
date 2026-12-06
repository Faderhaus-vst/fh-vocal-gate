#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PbPresets.h"
#include "PbI18nParams.h"
#include "NoiseGate.h"

class NoiseGateProcessor : public juce::AudioProcessor,
                           private juce::AsyncUpdater,
                           private juce::AudioProcessorValueTreeState::Listener
{
public:
    NoiseGateProcessor();
    ~NoiseGateProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }

    const juce::String getName() const override         { return JucePlugin_Name; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    bool isMidiEffect() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.0; }

    // Programme = Standard + Werks-Presets (für den Preset-Browser des Hosts), wie im FH Kit
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState params;

    /** Presets laden/speichern (Message-Thread). Werks-Presets in Presets.cpp. */
    pb::PresetManager& presets();
    static std::vector<pb::Preset> getFactoryPresets();

    NoiseGate& getGate() noexcept                      { return gate; }
    NoiseGate::Settings currentSettings() const noexcept;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();

    NoiseGate gate;
    std::atomic<float>* thresholdParam = nullptr;
    std::atomic<float>* hysteresisParam = nullptr;
    std::atomic<float>* attackParam = nullptr;
    std::atomic<float>* holdParam = nullptr;
    std::atomic<float>* releaseParam = nullptr;
    std::atomic<float>* rangeParam = nullptr;
    std::atomic<float>* scHpParam = nullptr;
    std::atomic<float>* scLpParam = nullptr;
    std::atomic<float>* lookaheadParam = nullptr;
    std::atomic<float>* expanderParam = nullptr;
    std::atomic<float>* expRatioParam = nullptr;
    double currentSampleRate = 0.0;

    void handleAsyncUpdate() override;
    void parameterChanged (const juce::String&, float) override;

    std::unique_ptr<pb::PresetManager> presetManager;
    pb::HostLanguageUpdate hostLanguage;   // nach params: neue Namen an den Host nach einem Sprachwechsel

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoiseGateProcessor)
};
