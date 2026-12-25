#include "ClipAudio.h"
#include "AudioEngine.h"
#include "Fades.h"

namespace valley
{
juce::String AudioPiece::makeId() const
{
    // 128 bits: dos cadenas de mezcla (la de SplitMix64) con semillas distintas
    juce::uint64 a = 0x243f6a8885a308d3ull, b = 0x13198a2e03707344ull;

    const auto add = [&] (juce::uint64 x)
    {
        const auto mix = [] (juce::uint64 z)
        {
            z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
            z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
            return z ^ (z >> 31);
        };

        a = mix (a + x + 0x9e3779b97f4a7c15ull);
        b = mix ((b ^ x) + 0xd1b54a32d192ed03ull);
    };

    const auto addChannel = [&] (const std::vector<float>& channel)
    {
        add (channel.size());

        for (const float x : channel)
        {
            juce::uint32 bits;
            std::memcpy (&bits, &x, sizeof (bits));
            add (bits);
        }
    };

    juce::uint64 rate;
    std::memcpy (&rate, &sampleRate, sizeof (rate));
    add (rate);
    addChannel (left);
    addChannel (right);
    return "v" + juce::String::toHexString ((juce::int64) a).paddedLeft ('0', 16) + juce::String::toHexString ((juce::int64) b).paddedLeft ('0', 16);
}

namespace clipaudio
{
namespace
{
    bool readAll (juce::AudioFormatReader* reader, std::vector<float>& left, std::vector<float>& right, double& sampleRate, double maxSeconds)
    {
        if (reader == nullptr || ! (reader->sampleRate > 0) || reader->numChannels < 1)
            return false;

        auto length = reader->lengthInSamples;

        if (maxSeconds > 0)
            length = std::min (length, (juce::int64) std::llround (maxSeconds * reader->sampleRate));

        if (length <= 0 || length > (juce::int64) 1 << 28)
            return false;

        const int n = (int) length;
        const bool stereo = reader->numChannels > 1;
        left.assign ((size_t) n, 0.0f);
        right.assign (stereo ? (size_t) n : 0, 0.0f);
        float* channels[] = { left.data(), stereo ? right.data() : nullptr };

        if (! reader->read (channels, stereo ? 2 : 1, 0, n))
            return false;

        for (auto* channel : { &left, &right })
            for (auto& x : *channel)
                if (! std::isfinite (x)) x = 0;

        // Los dos canales iguales: es mono (y ocupa la mitad)
        if (stereo && left == right)
            right.clear();

        sampleRate = reader->sampleRate;
        return true;
    }
}

bool writeWav (const juce::File& file, const std::vector<float>& left, const std::vector<float>& right, double sampleRate)
{
    if (left.empty() || ! file.getParentDirectory().createDirectory().wasOk())
        return false;

    // Primero a un archivo aparte, por si algo falla a medias
    juce::TemporaryFile temp (file);
    std::unique_ptr<juce::OutputStream> out = temp.getFile().createOutputStream();

    if (out == nullptr)
        return false;

    const int channels = right.empty() ? 1 : 2;
    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (channels).withBitsPerSample (32)
                                                         .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = wav.createWriterFor (out, options);

    if (writer == nullptr)
        return false;

    const float* data[] = { left.data(), right.empty() ? nullptr : right.data() };
    const bool ok = writer->writeFromFloatArrays (data, channels, (int) left.size());
    writer.reset();
    return ok && temp.overwriteTargetFileWithTemporary();
}

bool readWav (const juce::File& file, std::vector<float>& left, std::vector<float>& right, double& sampleRate)
{
    auto in = file.createInputStream();

    if (in == nullptr)
        return false;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (in.release(), true));
    return readAll (reader.get(), left, right, sampleRate, 0);
}

bool readFile (const juce::File& file, AudioPiece& piece, double maxSeconds)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    piece.name = file.getFileNameWithoutExtension();
    return readAll (reader.get(), piece.left, piece.right, piece.sampleRate, maxSeconds);
}

bool canRead (te::Clip* c)                               { return dynamic_cast<te::WaveAudioClip*> (c) != nullptr; }

bool readClip (te::Clip& clip, AudioPiece& piece, double maxSeconds)
{
    if (! canRead (&clip))
        return false;

    auto preview = te::Edit::createEditForPreviewingClip (clip);

    if (preview == nullptr)
        return false;

    preview->editFileRetriever = clip.edit.editFileRetriever;
    auto* track = te::getFirstAudioTrack (*preview);
    auto* copy = track != nullptr && ! track->getClips().isEmpty() ? dynamic_cast<te::WaveAudioClip*> (track->getClips().getFirst()) : nullptr;

    if (copy == nullptr)
        return false;

    copy->setMuted (false);
    ClipHelpers::prepareAudioClip (*copy);

    // Lo que se ve del clip: sin lo que se alarga por sus crossfades
    const auto& tempo = clip.edit.tempoSequence;
    const auto beats = fades::getLogicalRange (clip);
    te::TimeRange range (tempo.toTime (beats.getStart()), tempo.toTime (beats.getEnd()));

    if (maxSeconds > 0 && range.getLength().inSeconds() > maxSeconds)
        range = range.withLength (te::TimeDuration::fromSeconds (maxSeconds));

    if (range.getLength().inSeconds() <= 0.0)
        return false;

    // A la frecuencia del archivo: un clip sin warp sale igual, muestra a muestra
    const double fileRate = te::AudioFile (clip.edit.engine, copy->getCurrentSourceFile()).getSampleRate();
    juce::TemporaryFile temp (".wav");
    juce::WavAudioFormat wav;

    te::Renderer::Parameters p (*preview);
    p.destFile = temp.getFile();
    p.audioFormat = &wav;
    p.bitDepth = 32;
    p.sampleRateForAudio = fileRate >= 22050.0 && fileRate <= 192000.0 ? fileRate : 48000.0;
    p.blockSizeForAudio = 512;
    p.time = range;
    p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { track });
    p.usePlugins = false;
    p.useMasterPlugins = false;
    p.canRenderInMono = false;
    p.checkNodesForAudio = false;
    p.ditheringEnabled = false;

    // Directamente la tarea: Renderer::renderToFile pararía la reproducción del proyecto
    if (auto task = te::render_utils::createRenderTask (p, {}, nullptr, nullptr))
    {
        while (task->runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}

        if (task->errorMessage.isNotEmpty())
            return false;
    }

    double rate = 0;

    if (! readWav (temp.getFile(), piece.left, piece.right, rate))
        return false;

    // Al final puede sobrar algún bloque
    const auto wanted = (size_t) juce::jmax (1LL, (long long) std::llround (range.getLength().inSeconds() * rate));

    for (auto* channel : { &piece.left, &piece.right })
        if (channel->size() > wanted)
            channel->resize (wanted);

    piece.sampleRate = rate;
    piece.name = clip.getName();
    return true;
}
}
}
