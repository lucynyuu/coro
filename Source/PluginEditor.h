/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
/**
*/

class CoroWebBrowser : public juce::WebBrowserComponent
{
public:
    std::function<void(const juce::String&, const juce::var&)> messageHandler;
    std::function<void()> onPageLoaded;
    bool pageAboutToLoad (const juce::String& url) override
    {
        //juce::File log = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                                //.getChildFile("browser_log.txt");
            //log.appendText("pageAboutToLoad: " + url + "\n");
        
        if (url.startsWithIgnoreCase ("juce://msg/"))
        {
            auto encoded = juce::URL(url).getSubPath();
            auto jsonText = juce::URL::removeEscapeChars(encoded);

            auto result = juce::JSON::parse(jsonText);
            if (result.isObject() && messageHandler != nullptr)
            {
                juce::String type = result["type"].toString();
                juce::var data    = result["data"];
                messageHandler(type, data);
            }

            return false;
        }

        return true;
    }
    void pageFinishedLoading (const juce::String& url) override
    {
        std::cout << "Loaded " << url << std::endl;
        if (onPageLoaded)
            onPageLoaded();
    }
};


class CoroAudioProcessorEditor  : public juce::AudioProcessorEditor
{
public:
    CoroAudioProcessorEditor (CoroAudioProcessor&);
    ~CoroAudioProcessorEditor() override;

    //==============================================================================
    void resized() override;
    void sendIRListToWebview();
    void openIRFileChooser();
    void handleSelectedIRFile(const juce::File& file);
    void sendIRToVisualizer(const juce::AudioBuffer<float>& ir, double sr);
    void handleWebMessage (const juce::String& type, const juce::var& data);

private:
    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    CoroWebBrowser browser;
    CoroAudioProcessor& audioProcessor;
    std::unique_ptr<juce::FileChooser> myChooser;
    
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CoroAudioProcessorEditor)
};
