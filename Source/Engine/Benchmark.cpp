#include "Benchmark.h"

namespace valley
{
double getProcessCpuSeconds()
{
    return nativeProcessCpuSeconds();   // NativeWindows.cpp (sin cabeceras de JUCE)
}

juce::File Benchmark::getLogFile()
{
    return juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("Valley S - prueba.log");
}

void Benchmark::log (const juce::String& line)
{
    getLogFile().appendText (juce::Time::getCurrentTime().toString (false, true, true, true) + "  " + line + "\n");
}

Benchmark::Benchmark (AudioEngine& a)  : audio (a)
{
    // Sonido de prueba fijo (siempre el mismo, para que las medidas se puedan comparar)
    toneFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("valley_benchmark_tone.wav");

    if (! toneFile.existsAsFile())
    {
        const double sr = 48000.0;
        juce::AudioBuffer<float> buf (2, (int) (sr * 2.0));
        juce::Random rnd (42);

        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const float t = (float) i / (float) sr;
            float v = 0.25f * std::sin (juce::MathConstants<float>::twoPi * 110.0f * t)
                    + 0.15f * std::sin (juce::MathConstants<float>::twoPi * 330.0f * t);

            if (i % 12000 < 600)   // golpes
                v += (rnd.nextFloat() * 2.0f - 1.0f) * 0.4f * (1.0f - (float) (i % 12000) / 600.0f);

            buf.setSample (0, i, v);
            buf.setSample (1, i, v * 0.9f);
        }

        juce::WavAudioFormat wav;

        if (auto out = toneFile.createOutputStream())
            if (auto writer = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (out.get(), sr, 2, 24, {}, 0)))
            {
                out.release();
                writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
            }
    }
}

Benchmark::~Benchmark()
{
    stopTimer();
}

void Benchmark::start (std::vector<int> trackCounts, double secondsPerStage)
{
    getLogFile().replaceWithText ({});
    log ("Inicio de la prueba");
    counts = std::move (trackCounts);
    stageSeconds = secondsPerStage;
    results.clear();
    stage = 0;
    stoppedEarly = false;
    measuring = false;
    startTimer (50);
}

void Benchmark::buildProject (int tracks)
{
    audio.newProject();
    audio.setBpm (124.0);

    for (auto* t : audio.getTracks())
        audio.deleteTrack (t);

    auto& tempo = audio.getEdit().tempoSequence;
    const double bars = 8.0;

    for (int i = 0; i < tracks; ++i)
    {
        // Mitad instrumentos (sinte propio con acordes) y mitad audio, todos con una cadena típica de mezcla
        te::AudioTrack* t = (i % 2 == 0) ? audio.addInstrumentTrack() : audio.addAudioTrack();

        if (t == nullptr)
            continue;

        if (i % 2 == 0)
        {
            if (auto clip = t->insertMIDIClip ("prueba", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (bars * 4.0))), nullptr))
                for (int beat = 0; beat < (int) bars * 4; beat += 2)
                    for (int n : { 48, 55, 60, 64 })
                        clip->getSequence().addNote (n + (i % 5), te::BeatPosition::fromBeats (beat), te::BeatDuration::fromBeats (1.5), 90, 0, nullptr);
        }
        else
        {
            for (int k = 0; k < (int) bars; ++k)
                audio.importAudio (toneFile, *t, te::BeatPosition::fromBeats (k * 4.0));
        }

        audio.addEffect (t->pluginList, "valleyEqEight");
        audio.addEffect (t->pluginList, "valleyCompressor");
        audio.addEffect (t->pluginList, "valleySaturator");

        if (i % 4 == 3)
            audio.addEffect (t->pluginList, "valleyDelay");
    }

    audio.setCycleRange (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (bars * 4.0)));
    audio.setCycleOn (true);
}

double Benchmark::renderOffline (double seconds)
{
    // Render sin tarjeta: cuántos segundos de audio salen por segundo de reloj
    auto& edit = audio.getEdit();
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("valley_benchmark_render.wav");
    juce::BigInteger tracksToDo;

    for (int i = 0; i < te::getAllTracks (edit).size(); ++i)
        tracksToDo.setBit (i);

    te::Renderer::Parameters p (edit);
    p.destFile = file;
    p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = 24;
    p.sampleRateForAudio = 48000.0;
    p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
    p.tracksToDo = tracksToDo;
    p.usePlugins = true;
    p.useMasterPlugins = true;
    p.realTimeRender = false;

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    te::Renderer::renderToFile ("benchmark", p);
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    file.deleteFile();
    return ms > 0.0 ? seconds / (ms * 0.001) : 0.0;
}

void Benchmark::timerCallback()
{
    if (stage >= counts.size())
    {
        stopTimer();
        log ("Fin de la prueba");

        if (onFinished)
            onFinished (makeReport());

        return;
    }

    auto& dm = audio.getEngine().getDeviceManager();
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;

    if (! measuring)
    {
        const int tracks = counts[stage];

        if (onProgress)
            onProgress (txt ("Montando ") + juce::String (tracks) + txt (" pistas…"));

        log ("Montando " + juce::String (tracks) + " pistas");
        buildProject (tracks);
        log ("Montado; empieza a sonar");
        audio.getTransport().setPosition (te::TimePosition());
        audio.getTransport().play (false);

        measuring = true;
        stageStart = now + 1.0;   // 1 s para que se asiente
        samples = 0;
        loadSum = loadMax = 0.0;
        overloads = 0;
        cpuStart = -1.0;
        xrunStart = -1;
        return;
    }

    if (now < stageStart)
        return;

    if (cpuStart < 0.0)
    {
        cpuStart = getProcessCpuSeconds();
        stageStart = now;

        if (auto* d = audio.getDeviceManager().getCurrentAudioDevice())
            xrunStart = d->getXRunCount();

        if (onProgress)
            onProgress (txt ("Midiendo ") + juce::String (counts[stage]) + txt (" pistas…"));

        log ("Midiendo " + juce::String (counts[stage]) + " pistas");

        return;
    }

    const double load = dm.getCpuUsage();
    loadSum += load;
    loadMax = std::max (loadMax, load);
    ++samples;

    if (load > 0.98)
        ++overloads;

    if (now - stageStart >= stageSeconds)
        finishStage();
}

void Benchmark::finishStage()
{
    const double wall = juce::Time::getMillisecondCounterHiRes() * 0.001 - stageStart;
    Result r;
    r.tracks = counts[stage];
    r.avgLoad = samples > 0 ? loadSum / samples : 0.0;
    r.maxLoad = loadMax;
    r.overloads = overloads;
    r.coresUsed = wall > 0.0 ? (getProcessCpuSeconds() - cpuStart) / wall : 0.0;

    if (auto* d = audio.getDeviceManager().getCurrentAudioDevice())
        if (xrunStart >= 0 && d->getXRunCount() >= 0)
            r.xruns = d->getXRunCount() - xrunStart;

    audio.getTransport().stop (false, false);
    log ("Parado. Carga media " + juce::String (r.avgLoad * 100.0, 1) + " %, max " + juce::String (r.maxLoad * 100.0, 1)
         + " %, cortes " + juce::String (r.xruns) + ", nucleos " + juce::String (r.coresUsed, 2));

    if (measureOfflineRender)
    {
        if (onProgress)
            onProgress (txt ("Render offline de ") + juce::String (r.tracks) + txt (" pistas…"));

        log ("Render offline");
        r.offlineRealtimeFactor = renderOffline (8.0);
        log ("Render offline hecho");
    }
    results.push_back (r);

    if (onProgress)
        onProgress (juce::String::formatted ("%d pistas: carga media %.0f %%, máxima %.0f %%", r.tracks, r.avgLoad * 100.0, r.maxLoad * 100.0));

    ++stage;
    measuring = false;

    // Si esta etapa ya no va bien, las siguientes (más pistas) solo darían audio roto: se para aquí
    if (r.avgLoad > 0.9 || r.overloads > 0 || r.xruns > 20)
    {
        stoppedEarly = stage < counts.size();
        stage = counts.size();
    }
}

juce::String Benchmark::makeReport() const
{
    juce::String s;
    s << "Valley S. · Prueba de rendimiento\n";
    s << juce::Time::getCurrentTime().toString (true, true) << "\n";
    s << "Sistema: " << juce::SystemStats::getOperatingSystemName() << " · " << juce::SystemStats::getCpuModel()
      << " · " << juce::SystemStats::getNumCpus() << " hilos (" << juce::SystemStats::getNumPhysicalCpus() << " núcleos)\n";

    if (auto* d = const_cast<AudioEngine&> (audio).getDeviceManager().getCurrentAudioDevice())
        s << "Audio: " << d->getTypeName() << " · " << d->getName() << " · " << d->getCurrentSampleRate() << " Hz · búfer "
          << d->getCurrentBufferSizeSamples() << " (" << juce::String (d->getCurrentBufferSizeSamples() * 1000.0 / juce::jmax (1.0, d->getCurrentSampleRate()), 1) << " ms)\n";
    else
        s << "Audio: sin dispositivo\n";

    s << "Cada pista: EQ Eight + Compressor + Saturator (+ Delay 1 de cada 4); mitad sinte con acordes, mitad audio.\n\n";
    s << "Pistas | Carga media | Carga máx. | Cortes (disp.) | Bloques >98 % | Núcleos usados | Render offline\n";

    for (auto& r : results)
        s << juce::String (r.tracks).paddedLeft (' ', 6) << " | "
          << juce::String (r.avgLoad * 100.0, 1).paddedLeft (' ', 9) << " % | "
          << juce::String (r.maxLoad * 100.0, 1).paddedLeft (' ', 8) << " % | "
          << (r.xruns < 0 ? juce::String ("n/d") : juce::String (r.xruns)).paddedLeft (' ', 14) << " | "
          << juce::String (r.overloads).paddedLeft (' ', 13) << " | "
          << juce::String (r.coresUsed, 2).paddedLeft (' ', 14) << " | "
          << (r.offlineRealtimeFactor > 0.0 ? juce::String (r.offlineRealtimeFactor, 1) + "x tiempo real" : juce::String ("-")) << "\n";

    if (stoppedEarly)
        s << "(Se paró antes de llegar al final: la última etapa ya no iba bien.)\n";

    s << "\nCarga: parte del tiempo de cada búfer que tarda el audio (100 % = corte). "
         "Núcleos usados: tiempo de CPU del proceso entre tiempo real (1,0 = un núcleo entero).\n";
    return s;
}
}
