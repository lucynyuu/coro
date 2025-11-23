/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
CoroAudioProcessor::CoroAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       ), apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
#endif
{
}

CoroAudioProcessor::~CoroAudioProcessor()
{
}

//==============================================================================
const juce::String CoroAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool CoroAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool CoroAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool CoroAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double CoroAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int CoroAudioProcessor::getNumPrograms()
{
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
                // so this should be at least 1, even if you're not really implementing programs.
}

int CoroAudioProcessor::getCurrentProgram()
{
    return 0;
}

void CoroAudioProcessor::setCurrentProgram (int index)
{
}

const juce::String CoroAudioProcessor::getProgramName (int index)
{
    return {};
}

void CoroAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================
void CoroAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = samplesPerBlock;
    spec.numChannels = getMainBusNumOutputChannels();
    
    scanImpulseResponses();
    
    fxChain.reset();
    fxChain.prepare(spec);

    auto& chorus = fxChain.get<chorusIndex>();
    chorus.prepare(spec);
    
    updateFX();
}

void CoroAudioProcessor::scanImpulseResponses()
{
    juce::File resources = juce::File::getSpecialLocation(
        juce::File::userDesktopDirectory
    ).getChildFile("Resources");

    if (!resources.exists() || !resources.isDirectory())
        return;

    juce::Array<juce::File> files = resources.findChildFiles(
        juce::File::findFiles,
        false,
        "*.wav"
    );

    for (auto& f : files) {
        irFiles.add(f.getFileName());
        //irFileObjects.add(f);
    }
}

/*void CoroAudioProcessor::loadImpulseResponse(const juce::File& f)
{
    auto& conv = fxChain.get<convolutionIndex>();
    conv.loadImpulseResponse(
        f,
        juce::dsp::Convolution::Stereo::yes,
        juce::dsp::Convolution::Trim::no,
        0
    );
}*/

double exponentialDecay(double initialValue, double decayRate, int iteration) {
    return initialValue * exp(-decayRate * iteration);
}

void CoroAudioProcessor::generateSyntheticIR(float lengthSec)
{
    /*double sr = getSampleRate();
    syntheticIR.setSize(1, sr);
    auto* s = syntheticIR.getWritePointer(0);
    for (int i = 0; i < sr; ++i)
        s[i] = (i == 0 ? 1.0f : 0.0f);*/
    
    if (lengthSec <= 0.0f)
        lengthSec = 0.001f;

    double sr = getSampleRate();
    int numSamples = (int)(lengthSec * sr);

    if (numSamples < 2)
        numSamples = 2;

    syntheticIR.setSize(1, numSamples);
    auto* samples = syntheticIR.getWritePointer(0);

    float decayRate = 40.0f / lengthSec;

    juce::Random rng;

    for (int i = 0; i < numSamples; ++i)
    {
        float t = (float)i / (float)numSamples;
        float env = std::exp(-t * decayRate);
        float rand = 0.3f + rng.nextFloat() * 0.5f;

        samples[i] = env * rand * 0.03;
    }
}

// I used this to test my Impulse Responses. I could not figure out what I was making so I saved the files and messged with them till they sounded right
void CoroAudioProcessor::saveIRToWav()
{
    juce::File file = juce::File::getSpecialLocation(
        juce::File::userDesktopDirectory
    ).getChildFile("syntheticIR.wav");

    juce::WavAudioFormat wavFormat;

    std::unique_ptr<juce::FileOutputStream> outStream(file.createOutputStream());

    if (outStream == nullptr)
    {
        DBG("Failed to create output stream!");
        return;
    }

    std::unique_ptr<juce::AudioFormatWriter> writer(
        wavFormat.createWriterFor(outStream.get(),
                                  getSampleRate(),
                                  1,
                                  16,
                                  {},
                                  0)
    );

    if (writer.get() == nullptr)
    {
        DBG("Failed to create WAV writer!");
        return;
    }

    outStream.release();

    writer->writeFromAudioSampleBuffer(syntheticIR, 0, syntheticIR.getNumSamples());

    DBG("IR saved to: " << file.getFullPathName());
}

void CoroAudioProcessor::updateSyntheticIR(float lengthSec)
{
    generateSyntheticIR(lengthSec);
    // saveIRToWav();

    auto& conv = fxChain.get<convolutionIndex>();
    conv.reset();
    conv.loadImpulseResponse(std::move(syntheticIR), getSampleRate(), juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, juce::dsp::Convolution::Normalise::no);
}

void CoroAudioProcessor::loadIR(const juce::String &name) {
    auto& conv = fxChain.get<convolutionIndex>();
    conv.reset();
    
    juce::File irFolder = juce::File::getSpecialLocation(
        juce::File::userDesktopDirectory
    ).getChildFile("Resources");

    juce::File irFile = irFolder.getChildFile(name);

    if (!irFile.existsAsFile())
        return;

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(irFile));
    
    if (reader.get() != nullptr)
    {
        customIRSampleRate = reader->sampleRate;
        customIRbuffer.setSize((int)reader->numChannels, (int)reader->lengthInSamples);
        reader->read(&customIRbuffer, 0, (int)reader->lengthInSamples, 0, true, true);
        
        conv.loadImpulseResponse(irFile, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::yes, 0, juce::dsp::Convolution::Normalise::yes);
    }
}

void CoroAudioProcessor::loadCustomIR(const juce::File& file)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));

    if (reader.get() != nullptr)
    {
        customIRSampleRate = reader->sampleRate;
        customIRbuffer.setSize((int)reader->numChannels, (int)reader->lengthInSamples);
        reader->read(&customIRbuffer, 0, (int)reader->lengthInSamples, 0, true, true);
        
        auto& conv = fxChain.get<convolutionIndex>();
        
        conv.loadImpulseResponse(file, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0, juce::dsp::Convolution::Normalise::yes);
    }
}


void CoroAudioProcessor::updateFX()
{
    bool reverbOn  = *apvts.getRawParameterValue("REV_ON");
    bool irOn      = *apvts.getRawParameterValue("IR_ON");
    bool chrOn     = *apvts.getRawParameterValue("CHR_ON");
    
    // -- Impulse Response --
    fxChain.setBypassed<convolutionIndex>(!(reverbOn && irOn));
    float newLength = *apvts.getRawParameterValue("IR_LEN");
    if (newLength != previousIRLength)
    {
        previousIRLength = newLength;
        updateSyntheticIR(newLength);
    }
    
    // ---- Reverb ---
    fxChain.setBypassed<reverbIndex>(!(reverbOn && !irOn));
    
    float roomSize   = *apvts.getRawParameterValue("REV_ROOM");
    float damping    = *apvts.getRawParameterValue("REV_DAMP");
    float width      = *apvts.getRawParameterValue("REV_WIDTH");
    float wetLevel   = *apvts.getRawParameterValue("REV_WET")/100;
    float dryLevel   = *apvts.getRawParameterValue("REV_DRY")/100;
    bool  freezeMode = *apvts.getRawParameterValue("REV_FREEZE");

    auto& rev = fxChain.template get<reverbIndex>();
    auto p = rev.getParameters();

    p.roomSize   = roomSize;
    p.damping    = damping;
    p.width      = width;
    p.wetLevel   = wetLevel;
    p.dryLevel   = dryLevel;
    p.freezeMode = freezeMode;

    rev.setParameters(p);
    
    // ---- Chorus ---
    auto& ch = fxChain.get<chorusIndex>();
    ch.setBypassed(!chrOn);

    float rate   = *apvts.getRawParameterValue("CHR_RATE");
    float depth  = *apvts.getRawParameterValue("CHR_DEPTH");
    float centre = *apvts.getRawParameterValue("CHR_CENDLAY");
    float fb     = *apvts.getRawParameterValue("CHR_FEEDBACK");
    float spo    = *apvts.getRawParameterValue("CHR_STEREO")/360;
    float mix    = *apvts.getRawParameterValue("CHR_MIX");

    auto& chorus = fxChain.get<chorusIndex>();
    auto cpram = chorus.getParameters();
    cpram.rateHz            = rate;
    cpram.depth             = depth;
    cpram.centreDelayMs     = centre;
    cpram.feedback          = fb;
    cpram.stereoPhaseOffset = spo;
    cpram.mix               = mix;
    
    chorus.setParameters(cpram);
}

void CoroAudioProcessor::releaseResources()
{
    // When playback stops, you can use this as an opportunity to free up any
    // spare memory, etc.
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool CoroAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    // This is the place where you check if the layout is supported.
    // In this template code we only support mono or stereo.
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    // This checks if the input layout matches the output layout
   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif

    return true;
  #endif
}
#endif

void CoroAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();
    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    updateFX();
    juce::dsp::AudioBlock<float> block (buffer);
    fxChain.process (juce::dsp::ProcessContextReplacing<float> (block));
}

//==============================================================================
bool CoroAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* CoroAudioProcessor::createEditor()
{
    return new CoroAudioProcessorEditor (*this);
}

//==============================================================================
void CoroAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // You should use this method to store your parameters in the memory block.
    // You could do that either as raw data, or use the XML or ValueTree classes
    // as intermediaries to make it easy to save and load complex data.
}

void CoroAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // You should use this method to restore your parameters from this memory block,
    // whose contents will have been created by the getStateInformation() call.
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CoroAudioProcessor();
}

juce::AudioProcessorValueTreeState::ParameterLayout CoroAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    
    // Reverb
    layout.add (std::make_unique<juce::AudioParameterBool>  ("REV_ON", "Reverb On", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("REV_ROOM", "Room Size", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("REV_DAMP", "Damping", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("REV_WET", "Wet", 0.0f, 100.0f, 33.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("REV_DRY", "Dry", 0.0f, 100.0f, 40.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("REV_WIDTH", "Width", 0.0f, 1.0f, 1.0f));
    layout.add (std::make_unique<juce::AudioParameterBool>  ("REV_FREEZE", "Freeze Mode", false));
    
    // Impulse Response
    layout.add (std::make_unique<juce::AudioParameterBool>  ("IR_ON", "Impulse Response On", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>  ("IR_LEN", "IR Length", 0.0f, 6.0f, 2.0f));
    
    // Chorus
    layout.add (std::make_unique<juce::AudioParameterBool>  ("CHR_ON", "Chorus On", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("CHR_RATE", "Rate", 0.01f, 15.0f, 1.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("CHR_DEPTH", "Depth", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("CHR_CENDLAY", "Centre Delay", 0.0f, 30.0f, 5.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("CHR_FEEDBACK", "Feedback", -1.0f, 1.0f, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("CHR_STEREO", "Stereo Phase Offset", 0.0f, 180.0f, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("CHR_MIX", "Mix", 0.0f, 1.0f, 0.5f));
    
    layout.add (std::make_unique<juce::AudioParameterFloat> ("FUCKENVAL1", "Decay", 0.0f, 5.0f, 0.5f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("FUCKENVAL2", "Mul", 0.0f, 3.0f, 0.5f));
    
    return layout;
}
