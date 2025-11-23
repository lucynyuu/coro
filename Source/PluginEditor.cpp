/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
CoroAudioProcessorEditor::CoroAudioProcessorEditor (CoroAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    addAndMakeVisible(browser);
    
    juce::URL url (juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                   .getParentDirectory()
                   .getParentDirectory()
                   .getChildFile("Resources/gui.html"));

    browser.goToURL(url.toString(false));
    
    setSize(600, 400);

    browser.messageHandler = [this](const juce::String& type, const juce::var& data)
    {
        handleWebMessage(type, data);
    };
    
    
    browser.onPageLoaded = [this]()
    {
        browser.evaluateJavascript("console.log('Editor says hi');");
        
        sendIRListToWebview();

        //syncAllParamsToWebUI();
    };
}

CoroAudioProcessorEditor::~CoroAudioProcessorEditor()
{
}

void CoroAudioProcessorEditor::resized()
{
    browser.setBounds(getLocalBounds());
}

void CoroAudioProcessorEditor::handleWebMessage(const juce::String& type, const juce::var& data)
{
    if (type == "slider") {
        auto id = data["id"].toString();
        double value = (double) data["value"];

        if (auto* param = audioProcessor.apvts.getParameter(id))
        {
            float normalized = param->convertTo0to1(value);
            param->beginChangeGesture();
            param->setValueNotifyingHost(normalized);
            param->endChangeGesture();
        }
    } else if (type == "toggle") {
        auto id = data["id"].toString();
        bool isOn = ((double) data["value"]) > 0.5;

        if (auto* param = audioProcessor.apvts.getParameter(id))
        {
            float normalized = isOn ? 1.0f : 0.0f;
            param->beginChangeGesture();
            param->setValueNotifyingHost(normalized);
            param->endChangeGesture();
        }
    } else if (type == "selectIR") {
        juce::String name = data["name"].toString();
        audioProcessor.loadIR(name);
        const auto& ir = audioProcessor.getCurrentIR();
        const double sr = audioProcessor.getCurrentIRSampleRate();
        sendIRToVisualizer(ir, sr);
    } else if (type == "open-ir-dialog") {
        openIRFileChooser();
    }
}

void CoroAudioProcessorEditor::sendIRListToWebview()
{
    juce::DynamicObject::Ptr root = new juce::DynamicObject();

    juce::Array<juce::var> arr;
    for (auto& name : audioProcessor.irFiles)
        arr.add(juce::var(name));

    root->setProperty("files", juce::var(arr));

    juce::var rootVar (root.get());
    juce::String json = juce::JSON::toString(rootVar);

    browser.evaluateJavascript(
        "receiveIRList(" + json + ");"
    );
}

void CoroAudioProcessorEditor::openIRFileChooser()
{
    myChooser = std::make_unique<juce::FileChooser> ("Select an Impulse Response", juce::File::getSpecialLocation(juce::File::userDesktopDirectory), "*.wav");
    auto folderChooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    myChooser->launchAsync (folderChooserFlags, [this] (const juce::FileChooser& chooser) {
        juce::File chosen (chooser.getResult());
        if (chosen.existsAsFile())
            handleSelectedIRFile(chosen);
    });
}

void CoroAudioProcessorEditor::handleSelectedIRFile(const juce::File& file)
{
    audioProcessor.loadCustomIR(file);

    juce::String name = file.getFileName();
    browser.evaluateJavascript(
        "setIRFilename('" + name + "');"
    );
    const auto& ir = audioProcessor.getCurrentIR();
    const double sr = audioProcessor.getCurrentIRSampleRate();
    sendIRToVisualizer(ir, sr);
}
void CoroAudioProcessorEditor::sendIRToVisualizer(const juce::AudioBuffer<float>& ir, double sr)
{
    int n = ir.getNumSamples();
    
    // ==== SAFETY CHECK: Stops Large IR and or Audiofiles ====
    const int maxAllowedSamples = 100000;

    if (n > maxAllowedSamples)
    {
        DBG("Visualizer skipped: IR too large (" << n << " samples).");
        browser.evaluateJavascript("noticeIR();");
        return;
    }
    // ========================================================================
    
    const float* data = ir.getReadPointer(0);

    juce::String jsArray = "[";
    for (int i = 0; i < n; ++i)
    {
        jsArray += juce::String(data[i]);
        if (i < n - 1) jsArray += ",";
    }
    jsArray += "]";

    juce::String script =
        "visualizeIRFromJuce(" +
            jsArray + "," +juce::String(sr) +
        ");";

    browser.evaluateJavascript(script);
}
