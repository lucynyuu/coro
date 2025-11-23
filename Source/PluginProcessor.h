/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Chorus.h"

//==============================================================================
/**
*/
class CoroAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    CoroAudioProcessor();
    ~CoroAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    
    void updateFX();
    void updateParameters ();
    void scanImpulseResponses();
    void generateSyntheticIR(float lengthSec);
    void updateSyntheticIR(float lengthSec);
    //void loadImpulseResponse(const juce::File& f);
    void loadIR(const juce::String& name);
    void loadCustomIR(const juce::File& file);
    juce::AudioProcessorValueTreeState apvts;
    juce::AudioBuffer<float> syntheticIR;
    juce::StringArray irFiles;
    float previousIRLength = 2.0f;
    void saveIRToWav();
    
    const juce::AudioBuffer<float>& getCurrentIR() const { return customIRbuffer; }
    double getCurrentIRSampleRate() const { return customIRSampleRate; }

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    
    enum { convolutionIndex, chorusIndex, reverbIndex, };
    juce::dsp::ProcessorChain<juce::dsp::Convolution, Chorus<float>, juce::dsp::Reverb> fxChain;
    
    juce::AudioBuffer<float> customIRbuffer;
    double customIRSampleRate = 44100.0;
    
    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CoroAudioProcessor)
};
