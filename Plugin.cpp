#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "BinaryData.h"

static const char* ids[3] = { "low", "mid", "high" };
static constexpr float lowCut = 150.0f, highCut = 1500.0f;   // Frequenzgrenzen in Hz

class YolaProcessor : public juce::AudioProcessor
{
public:
    juce::AudioProcessorValueTreeState params { *this, nullptr, "PARAMS", layout() };

    YolaProcessor() : AudioProcessor (BusesProperties()
        .withInput ("In", juce::AudioChannelSet::stereo())
        .withOutput ("Out", juce::AudioChannelSet::stereo())) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout layout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        for (auto* id : ids)
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 },
                   juce::String (id).toUpperCase(), 0.0f, 1.0f, 0.0f));
        return l;
    }

    void prepareToPlay (double rate, int block) override
    {
        juce::dsp::ProcessSpec spec { rate, (juce::uint32) block, 2 };
        for (auto* f : { &split1, &split2, &allpass }) { f->prepare (spec); f->reset(); }
        split1.setCutoffFrequency (lowCut);
        split2.setCutoffFrequency (highCut);
        allpass.setCutoffFrequency (highCut);
        allpass.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        release = (float) std::exp (-1.0 / (0.15 * rate));
        for (auto& ch : env) for (auto& e : ch) e = 0.0f;
        for (int b = 0; b < 3; ++b)
        {
            drive[b].reset (rate, 0.03);
            drive[b].setCurrentAndTargetValue (*params.getRawParameterValue (ids[b]));
        }
    }
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        auto out = l.getMainOutputChannelSet();
        return out == l.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        for (int b = 0; b < 3; ++b) drive[b].setTargetValue (*params.getRawParameterValue (ids[b]));
        const int channels = juce::jmin (2, buffer.getNumChannels());

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            float d[3];
            for (int b = 0; b < 3; ++b) d[b] = 0.001f + 9.0f * drive[b].getNextValue();

            for (int c = 0; c < channels; ++c)
            {
                float band[3], rest;
                split1.processSample (c, buffer.getSample (c, i), band[0], rest);
                split2.processSample (c, rest, band[1], band[2]);
                band[0] = allpass.processSample (c, band[0]);

                float out = 0.0f;
                for (int b = 0; b < 3; ++b)
                {
                    // Pegel pro Band verfolgen, damit leise Bänder gleich stark verzerren
                    auto& e = env[c][b];
                    e = juce::jmax (std::abs (band[b]), e * release);
                    out += e > 1.0e-6f ? e * std::tanh (d[b] * band[b] / e) / std::tanh (d[b]) : band[b];
                }
                buffer.setSample (c, i, out);
            }
        }
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Yola Clipper"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& data) override
    {
        if (auto xml = params.copyState().createXml()) copyXmlToBinary (*xml, data);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size)) params.replaceState (juce::ValueTree::fromXml (*xml));
    }

private:
    juce::dsp::LinkwitzRileyFilter<float> split1, split2, allpass;
    juce::SmoothedValue<float> drive[3];
    float env[2][3] {}, release = 0.0f;
};

struct KnobLook : juce::LookAndFeel_V4
{
    juce::Image knob = juce::ImageCache::getFromMemory (BinaryData::knob_png, BinaryData::knob_pngSize);

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider&) override
    {
        auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (knob, r);
        const float radius = r.getWidth() * 0.5f;
        juce::Path pointer;
        pointer.addRectangle (-radius * 0.055f, -radius * 1.0f, radius * 0.11f, radius * 0.45f);
        g.setColour (juce::Colour (0xffeeeeee));
        g.fillPath (pointer, juce::AffineTransform::rotation (start + pos * (end - start))
                                 .translated (r.getCentreX(), r.getCentreY()));
    }
};

class YolaEditor : public juce::AudioProcessorEditor
{
public:
    explicit YolaEditor (YolaProcessor& p) : AudioProcessorEditor (p)
    {
        for (int b = 0; b < 3; ++b)
        {
            auto& s = knobs[b];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s.setRotaryParameters (juce::MathConstants<float>::pi * 7.0f / 6.0f,
                                   juce::MathConstants<float>::pi * 17.0f / 6.0f, true);
            s.setLookAndFeel (&look);
            addAndMakeVisible (s);
            attach[b] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.params, ids[b], s);
            s.setDoubleClickReturnValue (true, 0.0);
        }
        setSize (724, 473);
    }
    ~YolaEditor() override { for (auto& s : knobs) s.setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (background, getLocalBounds().toFloat());
    }
    void resized() override
    {
        // Positionen aus deinem Entwurf (auf 1/3 verkleinert)
        const int x[3] = { 275, 422, 570 };
        for (int b = 0; b < 3; ++b) knobs[b].setBounds (x[b], 301, 102, 102);
    }

private:
    juce::Image background = juce::ImageCache::getFromMemory (BinaryData::bg_png, BinaryData::bg_pngSize);
    KnobLook look;
    juce::Slider knobs[3];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach[3];
};

juce::AudioProcessorEditor* YolaProcessor::createEditor() { return new YolaEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new YolaProcessor(); }
