#include "Exporter.h"

#if VALLEY_HAS_LAME
 #include <lame/lame.h>
#endif

namespace valley
{

//==============================================================================
juce::String encodeToMp3 (const juce::File& source, const juce::File& dest, int kbps,
                          std::atomic<float>& progress, std::atomic<bool>& shouldStop)
{
   #if VALLEY_HAS_LAME
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (source));

    if (reader == nullptr)
        return txt ("No se pudo leer el audio renderizado.");

    const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
    auto* lame = lame_init();

    if (lame == nullptr)
        return txt ("No se pudo iniciar el codificador de MP3.");

    lame_set_in_samplerate (lame, (int) reader->sampleRate);
    lame_set_num_channels (lame, channels);
    lame_set_mode (lame, channels == 1 ? MONO : JOINT_STEREO);
    lame_set_brate (lame, kbps);
    lame_set_quality (lame, 2);   // alta calidad

    if (lame_init_params (lame) < 0)
    {
        lame_close (lame);
        return txt ("Ajustes de MP3 no válidos.");
    }

    dest.deleteFile();
    juce::FileOutputStream out (dest);

    if (! out.openedOk())
    {
        lame_close (lame);
        return txt ("No se puede escribir en ") + dest.getFullPathName();
    }

    const int blockSize = 4096;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::HeapBlock<unsigned char> mp3Buffer ((size_t) (blockSize * 5 / 4 + 7200));
    juce::int64 pos = 0, total = reader->lengthInSamples;
    juce::String error;

    while (pos < total)
    {
        if (shouldStop)
        {
            error = txt ("Exportación cancelada.");
            break;
        }

        auto num = (int) juce::jmin ((juce::int64) blockSize, total - pos);
        buffer.clear();
        reader->read (&buffer, 0, num, pos, true, true);

        auto* left = buffer.getReadPointer (0);
        auto* right = channels > 1 ? buffer.getReadPointer (1) : left;

        auto bytes = lame_encode_buffer_ieee_float (lame, left, right, num, mp3Buffer, blockSize * 5 / 4 + 7200);

        if (bytes < 0)
        {
            error = txt ("Error al codificar el MP3.");
            break;
        }

        out.write (mp3Buffer, (size_t) bytes);
        pos += num;
        progress = (float) pos / (float) juce::jmax ((juce::int64) 1, total);
    }

    if (error.isEmpty())
    {
        auto bytes = lame_encode_flush (lame, mp3Buffer, blockSize * 5 / 4 + 7200);

        if (bytes > 0)
            out.write (mp3Buffer, (size_t) bytes);
    }

    lame_close (lame);
    out.flush();

    if (error.isNotEmpty())
        dest.deleteFile();

    return error;
   #else
    juce::ignoreUnused (source, dest, kbps, progress, shouldStop);
    return txt ("Esta versión de Valley S. no incluye el codificador de MP3.");
   #endif
}

//==============================================================================
Exporter::Exporter (te::Edit& e)  : edit (e) {}

Exporter::~Exporter()
{
    *alive = false;   // los avisos pendientes ya no deben tocar este objeto
    cancel();

    if (encoder != nullptr)
        encoder->stopThread (5000);

    renderHandle.reset();
    tempWav.deleteFile();
}

bool Exporter::canExportMp3()
{
   #if VALLEY_HAS_LAME
    return true;
   #else
    return false;
   #endif
}

te::TimeRange Exporter::getRange (const ExportSettings& s) const
{
    if (s.range == ExportSettings::Range::cycle)
        return edit.getTransport().getLoopRange();

    // Toda la canción: del principio al final del último clip, más una cola
    // de 2 segundos para que terminen las notas largas y la reverb
    te::TimePosition end;

    for (auto* t : te::getAudioTracks (edit))
        for (auto* c : t->getClips())
            end = std::max (end, c->getPosition().getEnd());

    return { te::TimePosition(), end + te::TimeDuration::fromSeconds (2.0) };
}

float Exporter::getProgress() const
{
    if (! running)
        return 0.0f;

    // Render 70 %, medir 10 %, guardar 10 % (o codificar el MP3)
    switch (postStage.load())
    {
        case 1:  return 0.7f + 0.1f * postProgress.load();
        case 2:  return 0.8f + 0.2f * postProgress.load();
        case 3:  return 0.8f + 0.2f * encodeProgress.load();
        default: break;
    }

    auto p = renderHandle != nullptr ? renderHandle->getProgress() : 0.0f;
    return p * 0.7f;
}

juce::String Exporter::getStage() const
{
    if (! running)  return {};

    switch (postStage.load())
    {
        case 1:  return txt ("Midiendo el volumen…");
        case 2:  return txt ("Guardando…");
        case 3:  return txt ("Codificando MP3…");
        default: return txt ("Renderizando…");
    }
}

void Exporter::cancel()
{
    cancelled = true;

    if (renderHandle != nullptr)
        renderHandle->cancel();
}

void Exporter::finish (juce::String error, std::function<void (juce::String)> onFinished)
{
    running = false;
    encoding = false;
    postStage = 0;
    tempWav.deleteFile();
    tempWav = juce::File();
    tempGain.deleteFile();
    tempGain = juce::File();

    if (onFinished)
        onFinished (error);
}

void Exporter::start (const juce::File& destination, const ExportSettings& s, std::function<void (juce::String)> onFinished)
{
    if (running)
        return;

    auto range = getRange (s);
    bool hasClips = false;

    for (auto* t : te::getAudioTracks (edit))
        if (! t->getClips().isEmpty())
            hasClips = true;

    if (range.getLength().inSeconds() < 0.1 || ! hasClips)
    {
        if (onFinished)
            onFinished (txt ("No hay nada que exportar: el proyecto está vacío."));
        return;
    }

    if (s.format == ExportSettings::Format::mp3 && ! canExportMp3())
    {
        if (onFinished)
            onFinished (txt ("Esta versión de Valley S. no incluye el codificador de MP3."));
        return;
    }

    running = true;
    cancelled = false;
    encodeProgress = 0.0f;

    bool isMp3 = s.format == ExportSettings::Format::mp3;
    loudness = {};
    appliedGainDb = 0.0;
    postStage = 0;

    // Siempre se renderiza en coma flotante (32 bits, sin recortes) a un archivo temporal: después se mide
    // el volumen y el pico real, se normaliza si se pide y se guarda el formato final con dither
    tempWav = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("valleys_export", ".wav");
    auto renderTarget = tempWav;
    renderTarget.deleteFile();

    te::Renderer::Parameters params (edit);
    params.destFile = renderTarget;
    params.audioFormat = &wavFormat;
    params.bitDepth = 32;
    params.sampleRateForAudio = s.sampleRate;
    params.blockSizeForAudio = 512;
    params.time = range;
    params.tracksToDo = te::toBitSet (te::getAllTracks (edit));
    params.usePlugins = true;
    params.useMasterPlugins = true;
    params.canRenderInMono = false;              // siempre estéreo
    params.checkNodesForAudio = false;
    params.ditheringEnabled = false;   // el dither se pone al guardar el formato final (writeWithGain)

    auto kbps = s.mp3Kbps;
    const int bitDepth = s.bitDepth;
    const double targetLufs = s.normaliseLufs, ceiling = s.ceilingDbtp;
    auto aliveFlag = alive;

    renderHandle = te::EditRenderer::render (params, [this, aliveFlag, isMp3, destination, kbps, bitDepth, targetLufs, ceiling, onFinished]
                                                     (tl::expected<juce::File, std::string> result)
    {
        juce::String error;

        if (! result.has_value())
            error = cancelled ? txt ("Exportación cancelada.") : juce::String (result.error());

        juce::MessageManager::callAsync ([this, aliveFlag, error, isMp3, destination, kbps, bitDepth, targetLufs, ceiling, onFinished]
        {
            if (! *aliveFlag)
                return;

            if (error.isNotEmpty())
            {
                finish (error, onFinished);
                return;
            }

            // Segundo paso, en otro hilo: medir, normalizar y guardar (WAV con dither o MP3)
            encoding = true;

            struct PostThread  : public juce::Thread
            {
                PostThread (Exporter& o, juce::File dst, bool mp3, int k, int bits, double target, double ceil,
                            std::function<void (juce::String)> done)
                    : juce::Thread ("Valley S exportar"), owner (o), dest (dst), isMp3 (mp3), kbps (k), bitDepth (bits),
                      targetLufs (target), ceilingDbtp (ceil), onDone (std::move (done)) {}

                void run() override
                {
                    auto err = process();
                    auto* o = &owner;
                    auto done = onDone;
                    auto flag = owner.alive;
                    juce::MessageManager::callAsync ([o, flag, err, done] { if (*flag) o->finish (err, done); });
                }

                juce::String process()
                {
                    // 1. Volumen (LUFS) y pico real del render
                    owner.postStage = 1;
                    auto measured = measureLoudness (owner.tempWav, &owner.cancelled, &owner.postProgress);

                    if (owner.cancelled)
                        return txt ("Exportación cancelada.");

                    // 2. Ganancia para llegar al objetivo, sin que el pico real pase del techo
                    double gainDb = 0.0;

                    if (targetLufs < 0.0 && measured.valid && measured.integratedLufs > -69.0)
                    {
                        gainDb = targetLufs - measured.integratedLufs;
                        gainDb = std::min (gainDb, ceilingDbtp - measured.truePeakDb);
                    }

                    owner.appliedGainDb = gainDb;
                    auto after = measured;
                    after.integratedLufs = measured.integratedLufs > -69.9 ? measured.integratedLufs + gainDb : measured.integratedLufs;
                    after.truePeakDb += gainDb;
                    after.samplePeakDb += gainDb;
                    owner.loudness = after;
                    const float gain = (float) juce::Decibels::decibelsToGain (gainDb, -300.0);

                    // 3. Formato final
                    owner.postStage = 2;
                    owner.postProgress = 0.0f;

                    if (! isMp3)
                        return writeWithGain (owner.tempWav, dest, bitDepth, gain, &owner.cancelled, &owner.postProgress);

                    auto source = owner.tempWav;

                    if (std::abs (gainDb) > 0.001)
                    {
                        owner.tempGain = owner.tempWav.getSiblingFile (owner.tempWav.getFileNameWithoutExtension() + "_vol.wav");
                        auto err = writeWithGain (owner.tempWav, owner.tempGain, 32, gain, &owner.cancelled, &owner.postProgress);

                        if (err.isNotEmpty())
                            return err;

                        source = owner.tempGain;
                    }

                    owner.postStage = 3;
                    return encodeToMp3 (source, dest, kbps, owner.encodeProgress, owner.cancelled);
                }

                Exporter& owner;
                juce::File dest;
                bool isMp3;
                int kbps, bitDepth;
                double targetLufs, ceilingDbtp;
                std::function<void (juce::String)> onDone;
            };

            encoder = std::make_unique<PostThread> (*this, destination, isMp3, kbps, bitDepth, targetLufs, ceiling, onFinished);
            encoder->startThread();
        });
    });

    if (renderHandle == nullptr)
        finish (txt ("No se pudo iniciar el render."), onFinished);
}

}
