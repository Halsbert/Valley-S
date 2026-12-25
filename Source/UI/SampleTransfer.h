#pragma once

#include "Engine/Kick/KickSamples.h"
#include "UI/WebPage.h"

/** El audio de las capas MUESTRA entre Valley y las páginas de Kickopotamus, Suricaja y Percuspín
    (al otro lado está Resources/Kick/SampleBridge.js). */
namespace valley::kick
{
    /** Audio que llega de la página, a trozos: al completarse va al SampleStore. */
    class SampleUploads
    {
    public:
        void begin (const juce::var& v)
        {
            auto u = std::make_unique<Upload>();
            u->sampleRate = v.getProperty ("sr", 0.0);
            u->stereo = v.getProperty ("stereo", false);
            u->size = (juce::int64) (double) v.getProperty ("size", 0.0);
            uploads[v.getProperty ("id", {}).toString()] = std::move (u);
        }

        void receive (const juce::var& v, const juce::String& instrument)
        {
            const auto id = v.getProperty ("id", {}).toString();
            const auto it = uploads.find (id);

            if (it == uploads.end() || ! juce::Base64::convertFromBase64 (it->second->data, v.getProperty ("b64", {}).toString())
                 || (juce::int64) it->second->data.getDataSize() < it->second->size)
                return;

            const auto u = std::move (it->second);
            uploads.erase (it);
            const auto total = u->data.getDataSize() / sizeof (float), n = u->stereo ? total / 2 : total;
            const auto* x = static_cast<const float*> (u->data.getData());
            std::vector<float> left (x, x + n), right;
            if (u->stereo) right.assign (x + n, x + 2 * n);

            if (! SampleStore::get().add (id, std::move (left), std::move (right), u->sampleRate))
                juce::Logger::writeToLog (instrument + txt (": la muestra no se ha podido guardar"));
        }

    private:
        struct Upload { double sampleRate = 0; bool stereo = false; juce::int64 size = 0; juce::MemoryOutputStream data; };
        std::map<juce::String, std::unique_ptr<Upload>> uploads;
    };

   #if JUCE_WEB_BROWSER
    /** Lo que se contesta a /muestra/<id>: frecuencia, tono y pico (double), duración y canales (uint32) y el audio en
        float32, un canal detrás de otro. */
    inline std::optional<webpage::Resource> sampleResource (const juce::String& path, const juce::File& projectSamples)
    {
        const auto s = SampleStore::get().load (juce::URL::removeEscapeChars (path.fromFirstOccurrenceOf ("/muestra/", false, false)), projectSamples);

        if (s == nullptr)
            return std::nullopt;

        juce::MemoryOutputStream out;
        out.writeDouble (s->sr);
        out.writeDouble (s->f0);
        out.writeDouble (s->peak);
        out.writeInt ((int) s->L.size());
        out.writeInt (s->R.empty() ? 1 : 2);
        out.write (s->L.data(), s->L.size() * sizeof (float));
        out.write (s->R.data(), s->R.size() * sizeof (float));
        return webpage::resource (out.getData(), out.getDataSize(), "application/octet-stream");
    }
   #endif
}
