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

    // Con MP3, el render es el 80 % del trabajo y la codificación el 20 %
    if (encoding)
        return 0.8f + 0.2f * encodeProgress.load();

    auto p = renderHandle != nullptr ? renderHandle->getProgress() : 0.0f;
    return encoder != nullptr || tempWav != juce::File() ? p * 0.8f : p;
}

juce::String Exporter::getStage() const
{
    if (! running)  return {};
    if (encoding)   return txt ("Codificando MP3…");
    return txt ("Renderizando…");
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
    tempWav.deleteFile();
    tempWav = juce::File();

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
    auto renderTarget = destination;

    if (isMp3)
    {
        tempWav = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("valleys_export", ".wav");
        renderTarget = tempWav;
    }

    renderTarget.deleteFile();

    te::Renderer::Parameters params (edit);
    params.destFile = renderTarget;
    params.audioFormat = &wavFormat;
    params.bitDepth = isMp3 ? 24 : s.bitDepth;
    params.sampleRateForAudio = s.sampleRate;
    params.blockSizeForAudio = 512;
    params.time = range;
    params.tracksToDo = te::toBitSet (te::getAllTracks (edit));
    params.usePlugins = true;
    params.useMasterPlugins = true;
    params.canRenderInMono = false;              // siempre estéreo
    params.checkNodesForAudio = false;
    params.ditheringEnabled = ! isMp3 && s.bitDepth == 16;

    auto kbps = s.mp3Kbps;

    auto aliveFlag = alive;

    renderHandle = te::EditRenderer::render (params, [this, aliveFlag, isMp3, destination, kbps, onFinished] (tl::expected<juce::File, std::string> result)
    {
        juce::String error;

        if (! result.has_value())
            error = cancelled ? txt ("Exportación cancelada.") : juce::String (result.error());

        juce::MessageManager::callAsync ([this, aliveFlag, error, isMp3, destination, kbps, onFinished]
        {
            if (! *aliveFlag)
                return;

            if (error.isNotEmpty() || ! isMp3)
            {
                finish (error, onFinished);
                return;
            }

            // Segundo paso: WAV temporal -> MP3
            encoding = true;

            struct EncodeThread  : public juce::Thread
            {
                EncodeThread (Exporter& o, juce::File src, juce::File dst, int k, std::function<void (juce::String)> done)
                    : juce::Thread ("Valley S MP3"), owner (o), source (src), dest (dst), kbps (k), onDone (std::move (done)) {}

                void run() override
                {
                    auto err = encodeToMp3 (source, dest, kbps, owner.encodeProgress, owner.cancelled);
                    auto* o = &owner;
                    auto done = onDone;
                    auto flag = owner.alive;
                    juce::MessageManager::callAsync ([o, flag, err, done] { if (*flag) o->finish (err, done); });
                }

                Exporter& owner;
                juce::File source, dest;
                int kbps;
                std::function<void (juce::String)> onDone;
            };

            encoder = std::make_unique<EncodeThread> (*this, tempWav, destination, kbps, onFinished);
            encoder->startThread();
        });
    });

    if (renderHandle == nullptr)
        finish (txt ("No se pudo iniciar el render."), onFinished);
}

}
