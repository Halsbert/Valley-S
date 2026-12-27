#include "Benchmark.h"
#include "VirtualDevice.h"

namespace valley
{
double getProcessCpuSeconds()
{
    return nativeProcessCpuSeconds();   // NativeWindows.cpp (sin cabeceras de JUCE)
}

namespace
{
    double nowSeconds()     { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

    constexpr double toneSampleRate = 48000.0;
    constexpr int toneLength = 96000;   // 2 s
}

juce::File getTestToneFile()
{
    // Sonido de prueba fijo (siempre el mismo, para que las medidas se puedan comparar).
    // Si falta o está a medias (p. ej. una prueba anterior se cortó al escribirlo), se vuelve a hacer.
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("valley_benchmark_tone.wav");

    if (file.existsAsFile() && file.getSize() > (juce::int64) toneLength * 2 * 3)
        return file;

    juce::AudioBuffer<float> buf (2, toneLength);
    juce::Random rnd (42);

    for (int i = 0; i < buf.getNumSamples(); ++i)
    {
        const float t = (float) i / (float) toneSampleRate;
        float v = 0.25f * std::sin (juce::MathConstants<float>::twoPi * 110.0f * t)
                + 0.15f * std::sin (juce::MathConstants<float>::twoPi * 330.0f * t);

        if (i % 12000 < 600)   // golpes
            v += (rnd.nextFloat() * 2.0f - 1.0f) * 0.4f * (1.0f - (float) (i % 12000) / 600.0f);

        buf.setSample (0, i, v);
        buf.setSample (1, i, v * 0.9f);
    }

    auto temp = file.getSiblingFile ("valley_benchmark_tone_tmp.wav");
    temp.deleteFile();

    {
        juce::WavAudioFormat wav;

        if (auto out = temp.createOutputStream())
            if (auto writer = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (out.get(), toneSampleRate, 2, 24, {}, 0)))
            {
                out.release();
                writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
            }
    }

    temp.moveFileTo (file);
    return file;
}

juce::File Benchmark::getLogFile()
{
    return juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("Valley S - prueba.log");
}

void Benchmark::log (const juce::String& line)
{
    getLogFile().appendText (juce::Time::getCurrentTime().toString (false, true, true, true) + "  " + line + "\n");
}

Benchmark::Benchmark (AudioEngine& a, VirtualAudioDriver* d)  : audio (a), driver (d)
{
    toneFile = getTestToneFile();
}

Benchmark::~Benchmark()
{
    stopTimer();
}

void Benchmark::start (const Options& o)
{
    getLogFile().replaceWithText ({});
    log ("Inicio of la prueba" + juce::String (driver != nullptr ? " (tarjeta virtual)" : ""));
    options = o;
    results.clear();
    stage = 0;
    phase = Phase::stages;
    stoppedEarly = cancelled = false;
    measuring = false;
    tuningSummary = {};
    previousTuning = audio.getEngineTuning();
    startTimer (50);
}

void Benchmark::cancel()
{
    if (! isTimerRunning())
        return;

    log ("Cancelada");
    cancelled = true;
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
            // Audio sin warp: así se mide la mezcla, los efectos y el sinte (el warp tiene su propia prueba)
            for (int k = 0; k < (int) bars; ++k)
                if (auto* c = audio.importAudio (toneFile, *t, te::BeatPosition::fromBeats (k * 4.0)))
                    c->setAutoTempo (false);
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

//==============================================================================
void Benchmark::beginMeasure()
{
    measuring = true;
    stageStart = nowSeconds() + 1.0;   // 1 s para que se asiente
    samples = 0;
    loadSum = loadMax = 0.0;
    overloads = 0;
    cpuStart = -1.0;
    xrunStart = -1;
}

/** true cuando ya se está midiendo (antes hay un segundo para que se asiente). */
bool Benchmark::measureReady (double now)
{
    if (now < stageStart)
        return false;

    if (cpuStart < 0.0)
    {
        cpuStart = getProcessCpuSeconds();
        stageStart = now;

        if (driver != nullptr)
            driver->getStats (true);
        else if (auto* d = audio.getDeviceManager().getCurrentAudioDevice())
            xrunStart = d->getXRunCount();

        return false;
    }

    return true;
}

void Benchmark::measureSample()
{
    if (driver != nullptr)
        return;   // la tarjeta virtual cronometra cada bloque

    const double load = audio.getEngine().getDeviceManager().getCpuUsage();
    loadSum += load;
    loadMax = std::max (loadMax, load);
    ++samples;

    if (load > 0.98)
        ++overloads;
}

Benchmark::Result Benchmark::endMeasure (int tracks)
{
    const double wall = nowSeconds() - stageStart;
    Result r;
    r.tracks = tracks;
    r.coresUsed = wall > 0.0 ? (getProcessCpuSeconds() - cpuStart) / wall : 0.0;
    r.memoryMB = nativeProcessMemoryMB();

    if (driver != nullptr)
    {
        const auto st = driver->getStats (true);
        r.avgLoad = st.averageLoad();
        r.maxLoad = st.maxLoad;
        r.xruns = (int) st.overruns;
        r.overloads = (int) st.overloads;
    }
    else
    {
        r.avgLoad = samples > 0 ? loadSum / samples : 0.0;
        r.maxLoad = loadMax;
        r.overloads = overloads;

        if (auto* d = audio.getDeviceManager().getCurrentAudioDevice())
            if (xrunStart >= 0 && d->getXRunCount() >= 0)
                r.xruns = d->getXRunCount() - xrunStart;
    }

    measuring = false;
    return r;
}

//==============================================================================
void Benchmark::timerCallback()
{
    if (cancelled && phase != Phase::done)
    {
        audio.getTransport().stop (false, false);
        finish();
        return;
    }

    const double now = nowSeconds();

    if (phase == Phase::tuning)
    {
        tuningTick (now);
        return;
    }

    if (phase == Phase::done)
        return;

    if (stage >= options.trackCounts.size())
    {
        if (options.autoTune && ! results.empty())
            startTuning();
        else
            finish();

        return;
    }

    if (! measuring)
    {
        const int tracks = options.trackCounts[stage];

        if (onProgress)
            onProgress (txt ("Building ") + juce::String (tracks) + txt (" tracks…"));

        log ("Building " + juce::String (tracks) + " tracks (memory " + juce::String (juce::roundToInt (nativeProcessMemoryMB())) + " MB)");
        buildProject (tracks);
        log ("Ready to play");
        audio.getTransport().setPosition (te::TimePosition());
        audio.getTransport().play (false);
        beginMeasure();
        return;
    }

    const bool wasSettling = cpuStart < 0.0;

    if (! measureReady (now))
    {
        if (wasSettling && cpuStart >= 0.0)
        {
            if (onProgress)
                onProgress (txt ("Measuring ") + juce::String (options.trackCounts[stage]) + txt (" tracks…"));

            log ("Measuring " + juce::String (options.trackCounts[stage]) + " tracks");
        }

        return;
    }

    measureSample();

    if (now - stageStart >= options.secondsPerStage)
        finishStage();
}

void Benchmark::finishStage()
{
    auto r = endMeasure (options.trackCounts[stage]);
    audio.getTransport().stop (false, false);
    log ("Stopped. Average load " + juce::String (r.avgLoad * 100.0, 1) + " %, worst block " + juce::String (r.maxLoad * 100.0, 1)
         + " %, dropouts " + juce::String (r.xruns) + txt (", cores ") + juce::String (r.coresUsed, 2) + ", memory " + juce::String (juce::roundToInt (r.memoryMB)) + " MB");

    if (options.offlineRender)
    {
        if (onProgress)
            onProgress (txt ("Offline render for ") + juce::String (r.tracks) + txt (" tracks…"));

        log ("Offline render");
        r.offlineRealtimeFactor = renderOffline (8.0);
        log ("Offline render complete");
    }

    results.push_back (r);

    if (onProgress)
        onProgress (juce::String::formatted ("%d tracks: average load %.0f %%, worst block %.0f %%", r.tracks, r.avgLoad * 100.0, r.maxLoad * 100.0));

    ++stage;

    // Si esta etapa ya no va bien, las siguientes (más pistas) solo darían audio roto: se para aquí.
    // Un bloque lento suelto puede ser el sistema (otra tarea, la pantalla): hace falta más de uno.
    if (r.avgLoad > 0.85 || r.overloads + juce::jmax (0, r.xruns) > 3)
    {
        stoppedEarly = stage < options.trackCounts.size();
        stage = options.trackCounts.size();
    }
}

//==============================================================================
// Autoajuste: con un proyecto que cargue bastante el equipo, se prueban varias formas de repartir
// el trabajo entre los hilos y se elige la de menos carga.
void Benchmark::startTuning()
{
    // El proyecto: el de más pistas que todavía iba bien (carga media por debajo del 75 %)
    tuneTracks = results.front().tracks;

    for (auto& r : results)
        if (r.avgLoad < 0.75 && r.overloads == 0 && r.xruns <= 0)
            tuneTracks = r.tracks;

    candidates.clear();

    const int logical = juce::jmax (1, juce::SystemStats::getNumCpus());
    const int physical = juce::jlimit (1, logical, juce::SystemStats::getNumPhysicalCpus());

    // Estrategias de Tracktion: 5 = semáforo ligero híbrido (por defecto), 2 = híbrida, 1 = tiempo real,
    // 4 = semáforo ligero, 0 = variable de condición, 3 = semáforo
    for (int strategy : { 5, 2, 1, 4, 0, 3 })
    {
        TuneCandidate c;
        c.tuning.threadStrategy = strategy;
        candidates.push_back (c);

        if (physical < logical)   // con hyper-threading: probar también solo con los núcleos físicos
        {
            c.tuning.cpus = physical;
            candidates.push_back (c);
        }
    }

    candidateIndex = 0;
    phase = Phase::tuning;
    log ("Auto-tune with " + juce::String (tuneTracks) + " tracks");

    if (onProgress)
        onProgress (txt ("Auto-tune: preparing ") + juce::String (tuneTracks) + txt (" tracks…"));

    buildProject (tuneTracks);
    audio.setEngineTuning (candidates[0].tuning, false);
    audio.getTransport().setPosition (te::TimePosition());
    audio.getTransport().play (false);
    beginMeasure();
}

void Benchmark::tuningTick (double now)
{
    if (! measureReady (now))
        return;

    measureSample();

    if (now - stageStart < 3.0)
        return;

    auto& c = candidates[candidateIndex];
    const auto r = endMeasure (tuneTracks);
    c.avgLoad = r.avgLoad;
    c.maxLoad = r.maxLoad;
    // Solo lo que depende del motor (bloques que no llegaron a tiempo); los cortes del controlador
    // (DirectSound, sonido integrado...) son aleatorios y no dicen qué reparto es mejor
    c.overruns = r.overloads;
    log ("Auto-tune " + describe (c.tuning) + ": average load " + juce::String (c.avgLoad * 100.0, 1) + " %, worst block "
         + juce::String (c.maxLoad * 100.0, 1) + " %");

    if (++candidateIndex < candidates.size())
    {
        if (onProgress)
            onProgress (txt ("Auto-tune: testing ") + juce::String ((int) candidateIndex + 1) + txt (" of ")
                        + juce::String ((int) candidates.size()) + txt ("…"));

        audio.setEngineTuning (candidates[candidateIndex].tuning, false);
        audio.getTransport().play (false);
        beginMeasure();
        return;
    }

    audio.getTransport().stop (false, false);

    // La mejor: menos carga media (los cortes cuentan mucho); el peor bloque desempata
    auto score = [] (const TuneCandidate& t)  { return t.avgLoad + 0.25 * t.maxLoad + 0.5 * t.overruns; };
    const auto& def = candidates.front();
    const TuneCandidate* best = &def;

    for (auto& t : candidates)
        if (t.avgLoad >= 0.0 && score (t) < score (*best))
            best = &t;

    // Solo se cambia si mejora de verdad (más de un 5 %): por debajo, es ruido de la medida
    // y además no gasta más de media (si no, la «mejora» sería solo suerte en el peor bloque)
    const bool better = best != &def && score (*best) < score (def) * 0.95 && best->avgLoad <= def.avgLoad;
    const auto chosen = better ? best->tuning : AudioEngine::EngineTuning();

    tuningSummary = "Auto-tune (" + juce::String (tuneTracks) + " tracks): default " + juce::String (def.avgLoad * 100.0, 1)
                  + " % average load; ";

    if (better)
        tuningSummary << "best " << describe (best->tuning) << " with " << juce::String (best->avgLoad * 100.0, 1)
                      << txt (" % (") << juce::String (juce::roundToInt ((1.0 - best->avgLoad / juce::jmax (1.0e-6, def.avgLoad)) * 100.0))
                      << txt (" % lower load). ") << (options.saveTuning ? txt ("Saved for this computer.") : juce::String());
    else
        tuningSummary << txt ("No strategy improved performance by more than 5%. Keeping the default.");

    audio.setEngineTuning (chosen, options.saveTuning);
    previousTuning = chosen;
    finish();
}

void Benchmark::finish()
{
    stopTimer();
    phase = Phase::done;

    if (cancelled)
        audio.setEngineTuning (previousTuning, false);

    log ("Test complete");

    if (onFinished)
        onFinished (makeReport());
}

juce::String Benchmark::describe (const AudioEngine::EngineTuning& t)
{
    static const char* names[] = { "condition variable", "real time", "hybrid", "semaphore", "lightweight semaphore", "hybrid lightweight semaphore" };
    const int s = t.threadStrategy < 0 ? 5 : juce::jlimit (0, 5, t.threadStrategy);
    return txt ("strategy «") + txt (names[s]) + txt ("»")
         + (t.cpus > 0 ? ", " + juce::String (t.cpus) + " threads" : juce::String (", all threads"));
}

juce::String Benchmark::makeReport() const
{
    juce::String s;
    s << txt ("Valley S. · Performance Test\n");
    s << juce::Time::getCurrentTime().toString (true, true) << "\n";
    s << "System: " << juce::SystemStats::getOperatingSystemName() << txt (" · ") << juce::SystemStats::getCpuModel()
      << txt (" · ") << juce::SystemStats::getNumCpus() << " threads (" << juce::SystemStats::getNumPhysicalCpus() << txt (" cores)\n");

    if (driver != nullptr)
        s << txt ("Audio: virtual device (timing each block) · ") << driver->getSampleRate() << txt (" Hz · buffer ")
          << driver->getBlockSize() << " (" << juce::String (driver->getBlockSeconds() * 1000.0, 1) << " ms)\n";
    else if (auto* d = const_cast<AudioEngine&> (audio).getDeviceManager().getCurrentAudioDevice())
        s << "Audio: " << d->getTypeName() << txt (" · ") << d->getName() << txt (" · ") << d->getCurrentSampleRate() << txt (" Hz · buffer ")
          << d->getCurrentBufferSizeSamples() << " (" << juce::String (d->getCurrentBufferSizeSamples() * 1000.0 / juce::jmax (1.0, d->getCurrentSampleRate()), 1) << " ms)\n";
    else
        s << "Audio: no device\n";

    s << txt ("Each track: EQ Eight + Compressor + Saturator (+ Delay on every fourth track); mitad sinte with acordes, mitad audio.\n\n");
    const bool withOffline = std::any_of (results.begin(), results.end(), [] (const Result& r) { return r.offlineRealtimeFactor > 0.0; });
    s << txt ("Tracks | Average load | Worst block | Dropouts | Blocks >98 % | Cores used | Memory")
      << (withOffline ? " | Offline render" : "") << "\n";

    for (auto& r : results)
    {
        s << juce::String (r.tracks).paddedLeft (' ', 6) << " | "
          << juce::String (r.avgLoad * 100.0, 1).paddedLeft (' ', 9) << " % | "
          << juce::String (r.maxLoad * 100.0, 1).paddedLeft (' ', 9) << " % | "
          << (r.xruns < 0 ? juce::String ("n/a") : juce::String (r.xruns)).paddedLeft (' ', 6) << " | "
          << juce::String (r.overloads).paddedLeft (' ', 13) << " | "
          << juce::String (r.coresUsed, 2).paddedLeft (' ', 14) << " | "
          << (juce::String (juce::roundToInt (r.memoryMB)) + " MB").paddedLeft (' ', 7);

        if (withOffline)
            s << " | " << juce::String (r.offlineRealtimeFactor, 1) << "x real time";

        s << "\n";
    }

    if (stoppedEarly)
        s << txt ("(Stopped early due to overload in the last stage.)\n");

    if (cancelled)
        s << "(Canceled before completion.)\n";

    if (tuningSummary.isNotEmpty())
        s << "\n" << tuningSummary << "\n";

    s << txt ("\nLoad: audio processing time as a percentage of the buffer duration (100 % = dropout). Worst block: longest processing time. "
              "Cores used: process CPU time divided by elapsed time (1.0 = one full core).\n");
    return s;
}
}
