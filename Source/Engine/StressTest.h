#pragma once

#include "AudioEngine.h"

namespace valley
{
    class VirtualAudioDriver;
    namespace grillo { class Grillo; }

    /**
        Prueba de estrés: mientras el proyecto suena, hace cambios al azar sin parar —añadir y
        borrar pistas, efectos y clips, mover parámetros, automatizar, cambiar el tempo y el warp,
        enrutar, deshacer y rehacer, grabar, rebotar, guardar y abrir— como alguien trabajando muy
        deprisa. Comprueba que nada se cuelga, que no se cierra y que no salen valores no válidos.

        «Valley S --stress <segundos> [--virtual] [--seed N] [--sin-ventana]»
        Cada cambio se escribe en la salida: si algo falla, el último es el sospechoso, y con la
        misma semilla se repite la misma secuencia.
    */
    class StressTest  : private juce::Timer
    {
    public:
        StressTest (AudioEngine&, VirtualAudioDriver*);
        ~StressTest() override;

        struct Options
        {
            double seconds = 60.0;
            juce::int64 seed = 0;      // 0: al azar (se escribe para poder repetirlo)
            int intervalMs = 20;       // un cambio cada tanto
            int maxTracks = 40;
        };

        void start (const Options&);

        /** ok: sin cuelgues ni valores no válidos. */
        std::function<void (bool ok, const juce::String& report)> onFinished;

    private:
        class Watchdog;

        void timerCallback() override;
        void step();
        void finish();
        void note (const juce::String& what);

        te::AudioTrack* randomTrack();
        te::AudioTrack* randomTrackWithClips();
        te::Clip* randomClip();
        te::Plugin* randomEffect (te::AudioTrack* in = nullptr);
        te::AutomatableParameter* randomParameter();
        void addMidiClip (te::AudioTrack&);
        void addAudioClips (te::AudioTrack&, int count);
        void changeGrillo (grillo::Grillo&);

        AudioEngine& audio;
        VirtualAudioDriver* driver = nullptr;
        Options options;
        juce::Random rnd;
        juce::int64 seed = 0;
        double startTime = 0, recordStopAt = 0, nextReopenAt = 0;
        int steps = 0;
        std::map<juce::String, int> counts;
        juce::String lastNote;
        juce::StringArray slowSteps, problems;   // problems: comprobaciones que han fallado
        juce::int64 lastOverruns = 0;
        double lastMaxLoad = 0;
        double memoryStart = 0;
        juce::File toneFile, projectFile;
        juce::PluginDescription tester;          // el VST3 de prueba (VALLEY_TEST_VST3), si lo hay
        std::unique_ptr<Watchdog> watchdog;
    };
}
