//
//  Chorus.h
//  Coro
//
//  Created by Lucy Nyuu on 2025-11-16.
//  Copyright © 2025 Nyuu. All rights reserved.
//

#pragma once

#include <JuceHeader.h>
#include "DSPDelayLineTutorial_02.h"

template <typename Type>
class Chorus
{
public:
    struct Parameters
    {
        float rateHz = 1.0f;
        float depth = 0.5f;
        float centreDelayMs = 10.0f;
        float feedback = 0.0f;
        float mix = 0.5f;
        float stereoPhaseOffset = 0.0f;
    };
    
    const Parameters& getParameters() const noexcept {
        return parameters;
    }
    
    void setParameters (const Parameters& newParams) {
        parameters = newParams;
    }
    
    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = (float)spec.sampleRate;

        size_t delaySize = (size_t)(maxDelayMs * 0.001f * sampleRate);
        delayLines.resize(spec.numChannels);
        lfoPhases.resize(spec.numChannels, 0.0f);

        for (auto& dl : delayLines)
            dl.resize(delaySize);
    }

    void reset()
    {
        for (auto& dl : delayLines)
            for (size_t i = 0; i < dl.size(); ++i)
                dl.set(i, 0.0f);

        for (auto& p : lfoPhases)
            p = 0.0f;
    }

    void setBypassed(bool b) {
        bypassed = b;
    }

    void setRate(float r) {
        parameters.rateHz = r;
    }
    void setDepth(float d) {
        parameters.depth = d;
    }
    void setCentreDelay(float c) {
        parameters.centreDelayMs = c;
    }
    void setFeedback(float f) {
        parameters.feedback = f;
    }
    void setStereoPhaseOffset(float s) {
        parameters.stereoPhaseOffset = s;
    }
    void setMix(float m) {
        parameters.mix = m;
    }

    template <typename Context>
    void process(const Context& ctx)
    {
        auto& in  = ctx.getInputBlock();
        auto& out = ctx.getOutputBlock();

        if (bypassed)
        {
            out.copyFrom(in);
            return;
        }

        size_t numCh = out.getNumChannels();
        size_t numSamples = out.getNumSamples();
        float delta = parameters.rateHz / sampleRate;

        for (size_t ch = 0; ch < numCh; ++ch)
        {
            auto* input  = in.getChannelPointer(ch);
            auto* output = out.getChannelPointer(ch);

            auto& delay = delayLines[ch];
            float& phase = lfoPhases[ch];

            for (size_t i = 0; i < numSamples; ++i)
            {
                float channelPhase = phase;
                if (ch == 1)
                    channelPhase += parameters.stereoPhaseOffset;
                float lfo = 0.5f * (1.0f + std::sin(channelPhase * juce::MathConstants<float>::twoPi));

                
                phase += delta;
                if (phase >= 1.0f) phase -= 1.0f;

                float delayMs = parameters.centreDelayMs * (1.0f + parameters.depth * lfo);
                float delaySamples = delayMs * sampleRate * 0.001f;

                delaySamples = juce::jlimit(1.0f, (float)delay.size() - 2.0f, delaySamples);

                size_t idx1 = (size_t)delaySamples;
                size_t idx2 = idx1 + 1;
                float frac = delaySamples - (float)idx1;

                float delayed =
                    delay.get(idx1) * (1.0f - frac) +
                    delay.get(idx2) * frac;

                float inSample = input[i];
                float dlineIn = inSample + delayed * parameters.feedback;

                delay.push(dlineIn);

                output[i] = inSample * (1.0f - parameters.mix) + delayed * parameters.mix;
            }
        }
    }

private:
    std::vector<DelayLine<Type>> delayLines;
    std::vector<float> lfoPhases;
    
    Parameters parameters;
    
    bool bypassed = false;

    float sampleRate = 44100.0f;

    const float maxDelayMs = 30.0f;
};
