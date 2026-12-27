#pragma once

#include "Engine/ClipAudio.h"
#include "Engine/Effects/Effects.h"
#include "Engine/Kick/Kickopotamus.h"
#include "GraniteEngine.h"

/*
    Granite: un instrumento granular con los parámetros de Granulator III, su propio motor (GraniteEngine.h) y su propia
    cara (UI/Faces/GraniteFace.cpp). La muestra va con el proyecto, como las de Kickopotamus y Grillo.

    CAPTURAR: mientras hay una fuente elegida (otra pista, o el propio Granite) se graba sin parar en un anillo; al
    capturar, los últimos segundos pasan a ser la muestra. No se quedan en el proyecto hasta GUARDAR.
*/
namespace valley::granite
{
    std::vector<fx::ParamSpec> makeSpecs();

    class Granite final  : public fx::Effect,
                           public kick::SampleUser
    {
    public:
        static constexpr const char* xmlTypeName = "valleyGranulator";
        static constexpr double maxSeconds = 60.0;
        static const char* getPluginName()                      { return "Granite"; }

        explicit Granite (te::PluginCreationInfo);
        ~Granite() override;

        juce::String getName() const override                   { return "Granite"; }
        juce::String getPluginType() override                   { return xmlTypeName; }
        juce::String getShortName (int) override                { return "Granite"; }
        bool isSynth() override                                 { return true; }
        bool takesMidiInput() override                          { return true; }
        bool takesAudioInput() override                         { return false; }
        bool producesAudioWhenNoAudioInput() override           { return true; }
        bool noTail() override                                  { return false; }
        double getTailLength() const override;
        bool canSleep() const override                          { return false; }
        bool wantsSidechain() const override                    { return true; }
        void midiPanic() override                               { panic.store (true); }
        void applyToBuffer (const te::PluginRenderContext&) override;
        void restorePluginStateFromValueTree (const juce::ValueTree&) override;
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

        //==============================================================================
        // La muestra (hilo de la interfaz)
        bool setSample (const AudioPiece&, juce::String& error);
        /** Vuelve a la de fábrica. */
        void clearSample();
        std::shared_ptr<const Sound> getSound() const           { return shown; }
        juce::String getSampleName() const                      { return label; }
        bool isMissing() const                                  { return missing; }
        juce::StringArray getSampleIds() const override;

        // Capturar
        enum class Capture { idle, taken };
        static constexpr int longestCapture = 8;
        bool isListening() const                                { return ownOutput.load() || getSidechainSourceID().isValid(); }
        void setOwnOutput (bool);                               // grabarse a sí mismo (remuestrear)
        bool usesOwnOutput() const                              { return ownOutput.load(); }
        int getCaptureSeconds() const;
        void setCaptureSeconds (int);
        /** Los últimos segundos pasan a ser la muestra. Falso si no se ha oído nada. */
        bool capture (juce::String& error);
        bool saveCapture (juce::String& error);
        void cancelCapture();
        Capture getCaptureState() const                         { return taken.isEmpty() ? Capture::idle : Capture::taken; }
        float getInputLevel() const                             { return inputLevel.load (std::memory_order_relaxed); }

        const Display& getView() const                          { return view; }
        /** Sube cuando cambia la muestra. */
        unsigned getRevision() const                            { return revision; }

    private:
        void prepare (double, int) override;
        void clear() override                                   { panic.store (true); }
        void process (float*, float*, int, const fx::BlockInfo&) override;

        void refresh();
        void publish (std::shared_ptr<const Sound>);
        const Sound* claim();                                   // hilo de audio
        void record (const float*, const float*, int);
        void makeRing (double sampleRate);

        Engine engine;
        Display view;
        std::array<float, numParams> now {};
        std::atomic<bool> panic { false };
        std::array<Midi, 1024> events;
        int numEvents = 0, nextEvent = 0, blockPosition = 0;

        // La muestra que se quiere y las que el audio puede estar usando
        std::atomic<const Sound*> wanted { nullptr }, using_ { nullptr }, taking { nullptr };
        std::vector<std::shared_ptr<const Sound>> kept;         // hilo de la interfaz
        std::shared_ptr<const Sound> shown;
        float swapGain = 1.0f;

        struct Ring
        {
            std::vector<std::atomic<float>> left, right;
            double rate = 0;
            std::atomic<juce::int64> written { 0 };
        };
        std::vector<std::unique_ptr<Ring>> rings;
        std::atomic<Ring*> ring { nullptr };
        std::atomic<bool> ownOutput { false };
        std::atomic<float> inputLevel { 0 };

        juce::String sourceId, label;
        AudioPiece taken;
        bool missing = false, loaded = false;
        unsigned revision = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Granite)
    };

    void registerGranite (te::Engine&);
}
