// Plugin VST3 mínimo para la autoprueba de Valley S.: ganancia con 10 ms de latencia.
// Sirve para comprobar que Valley S. busca, carga, guarda y compensa la latencia de plugins externos.
// Con «Crash» encendido falla a propósito al procesar (acceso a memoria no válida): así se comprueba
// que Valley S. lo desactiva y sigue en pie.
#include <juce_audio_processors/juce_audio_processors.h>

class ValleyTestGain  : public juce::AudioProcessor
{
public:
    ValleyTestGain()
        : AudioProcessor (BusesProperties().withInput  ("In",  juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Out", juce::AudioChannelSet::stereo(), true))
    {
        addParameter (gain = new juce::AudioParameterFloat (juce::ParameterID { "gain", 1 }, "Gain", 0.0f, 1.0f, 0.5f));
        addParameter (crash = new juce::AudioParameterBool (juce::ParameterID { "crash", 1 }, "Crash", false));
    }

    const juce::String getName() const override        { return "Valley Test Gain"; }
    bool acceptsMidi() const override                  { return false; }
    bool producesMidi() const override                 { return false; }
    double getTailLengthSeconds() const override       { return 0.0; }
    int getNumPrograms() override                      { return 1; }
    int getCurrentProgram() override                   { return 0; }
    void setCurrentProgram (int) override              {}
    const juce::String getProgramName (int) override   { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    bool hasEditor() const override                    { return true; }
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainInputChannelSet() == l.getMainOutputChannelSet() && ! l.getMainOutputChannelSet().isDisabled();
    }

    void prepareToPlay (double sampleRate, int) override
    {
        latency = juce::roundToInt (sampleRate * 0.01);
        setLatencySamples (latency);
        delay.setSize (2, latency + 1);
        delay.clear();
        pos = 0;
    }

    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        if (crash->get())
        {
            volatile int* volatile nowhere = nullptr;
            *nowhere = 42;   // fallo a propósito
        }

        const float g = gain->get();
        const int chans = juce::jmin (2, buffer.getNumChannels());

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            for (int c = 0; c < chans; ++c)
            {
                auto* d = buffer.getWritePointer (c);
                const float in = d[i];
                d[i] = delay.getSample (c, pos) * g;
                delay.setSample (c, pos, in);
            }

            if (++pos >= latency)
                pos = 0;
        }
    }

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        juce::MemoryOutputStream (dest, false).writeFloat (gain->get());
    }

    void setStateInformation (const void* data, int size) override
    {
        if (size >= 4)
            *gain = juce::MemoryInputStream (data, (size_t) size, false).readFloat();
    }

private:
    juce::AudioParameterFloat* gain = nullptr;
    juce::AudioParameterBool* crash = nullptr;
    juce::AudioBuffer<float> delay;
    int latency = 480, pos = 0;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()   { return new ValleyTestGain(); }
