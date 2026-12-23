// Autopruebas de Suricaja dentro de Valley: que cada nota suene como el motor suelto (que Tests/Caja compara con la
// página original), con el nivel y la variante que le tocan, las colas solapadas o cortadas (CORTAR), con cualquier
// bloque, afinada con TECLADO y que se guarde con el proyecto.
#include "SelfTestArrange.h"
#include "Kick/Kickopotamus.h"

#include <set>

namespace valley
{
namespace
{
    using kick::Kickopotamus;
    using Audio = juce::AudioBuffer<float>;

    constexpr double rate = 48000.0, tempoBpm = 150.0;

    Audio render (AudioEngine& audio, te::AudioTrack& track, const juce::File& folder, double seconds, const juce::String& name, int block = 512)
    {
        auto file = folder.getChildFile (name + ".wav");
        file.deleteFile();
        juce::WavAudioFormat wav;

        te::Renderer::Parameters p (audio.getEdit());
        p.destFile = file;
        p.audioFormat = &wav;
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = block;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &track });
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.ditheringEnabled = false;
        te::Renderer::renderToFile ("suricaja", p);

        Audio b;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file)); r != nullptr)
        {
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
        }

        return b;
    }

    /** Un golpe con el motor suelto: primero el de referencia y, si es otro, con sus ganancias (como la página). */
    kick::RenderResult golpe (const Kickopotamus& k, int tr, int g, double bpm = tempoBpm)
    {
        kick::Kick K;
        kick::parseKick (k.getKickJson().toStdString(), K);
        K.bpm = bpm;
        kick::RenderOptions o;
        o.sr = rate;
        o.tr = tr;
        auto ref = kick::renderKick (K, o);
        const int refG = (Kickopotamus::numLevels - 1) * Kickopotamus::numVariants;

        if (g == refG)
            return ref;

        o.lvl = Kickopotamus::levels[g / Kickopotamus::numVariants];
        o.vari = g % Kickopotamus::numVariants;
        o.hasRef = true; o.refGIn = ref.refGIn; o.refAg = ref.refAg; o.refL = ref.refL;
        return kick::renderKick (K, o);
    }

    struct Note { double beat; int note, vel; };

    void setNotes (te::AudioTrack& t, AudioEngine& audio, std::initializer_list<Note> notes)
    {
        for (auto* c : t.getClips())
            c->removeFromParent();

        auto& tempo = audio.getEdit().tempoSequence;
        auto clip = t.insertMIDIClip ("caja", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (8.0))), nullptr);

        if (clip != nullptr)
            for (auto& n : notes)
                clip->getSequence().addNote (n.note, te::BeatPosition::fromBeats (n.beat), te::BeatDuration::fromBeats (0.1), n.vel, 0, nullptr);
    }

    /** Lo que tiene que sonar: cada nota con su golpe (nivel y variante) y su volumen; con CORTAR, la nueva corta las anteriores. */
    std::vector<double> expected (const Kickopotamus& k, std::initializer_list<Note> notes, int tr, int length, bool cut, int channel)
    {
        std::vector<double> out ((size_t) length, 0.0);
        const double beat = rate * 60.0 / tempoBpm;
        std::vector<std::pair<int, int>> starts;

        for (auto& n : notes)
            starts.push_back ({ (int) std::lround (n.beat * beat), n.vel });

        for (size_t i = 0; i < starts.size(); ++i)
        {
            const auto it = notes.begin() + (long) i;
            const auto [g, gain] = k.hitFor ((float) it->vel / 127.0f, Kickopotamus::variantAt (it->beat));
            const auto r = golpe (k, tr, g);
            const auto& x = channel == 0 ? r.outL : r.outR;
            const int s0 = starts[i].first;
            const int end = cut && i + 1 < starts.size() ? starts[i + 1].first : length;
            const int fade = juce::jmax (1, (int) std::lround (5.0 * 0.001 * rate));

            for (int j = 0; j < r.n && s0 + j < length; ++j)
            {
                double gj = gain;

                if (s0 + j >= end)
                {
                    const int f = s0 + j - end;
                    if (f >= fade) break;
                    gj *= (double) (fade - f) / fade;
                }

                out[(size_t) (s0 + j)] += gj * x[(size_t) j];
            }
        }

        return out;
    }

    double worstDiff (const Audio& a, const Kickopotamus& k, std::initializer_list<Note> notes, int tr, bool cut)
    {
        double worst = a.getNumSamples() > 0 ? 0.0 : 1.0;

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto e = expected (k, notes, tr, a.getNumSamples(), cut, ch);

            for (int i = 0; i < a.getNumSamples(); ++i)
                worst = std::max (worst, std::abs ((double) a.getSample (ch, i) - e[(size_t) i]));
        }

        return worst;
    }
}

void runCajaTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    Suricaja" << std::endl;
    audio.newProject();

    for (auto* t : audio.getTracks())
        audio.deleteTrack (t);

    audio.setBpm (tempoBpm);
    auto* t = audio.addInstrumentTrack();
    auto* k = t != nullptr ? dynamic_cast<Kickopotamus*> (audio.setNativeInstrument (*t, kick::Suricaja::xmlTypeName)) : nullptr;
    check (k != nullptr && k->isCaja() && AudioEngine::getInstrumentOf (*t) == k, "Suricaja: es el instrumento de la pista");

    if (k == nullptr)
        return;

    const auto& lib = k->presets();
    check (lib.presets.size() == 500 && lib.styles.size() == 10,
           fmt ("Suricaja: %d presets en %d estilos", (int) lib.presets.size(), (int) lib.styles.size()));

    const int preset = juce::jmax (0, lib.defaultIndex()) + 3;
    k->loadPreset (preset);
    check (k->getPresetIndex() == preset && k->getKickName() == lib.presets[(size_t) preset].name && ! k->cutsNotes(),
           txt ("Suricaja: cargar un preset (") + k->getKickName() + ")");

    // 1. Los 20 golpes de una nota (5 niveles × 4 variantes): cuánto tarda el motor y cuánta memoria ocupan.
    //    (Aquí no hay tarjeta, así que se calculan seguidos en este hilo; el instrumento los reparte entre varios.)
    {
        kick::Kick K;
        kick::parseKick (k->getKickJson().toStdString(), K);
        K.bpm = tempoBpm;
        kick::RenderOptions o;
        o.sr = rate;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        const auto ref = kick::renderKick (K, o);
        size_t bytes = ref.outL.size() * 8;

        for (int g = 0; g < Kickopotamus::numLevels * Kickopotamus::numVariants - 1; ++g)
        {
            auto oo = o;
            oo.lvl = Kickopotamus::levels[g / Kickopotamus::numVariants];
            oo.vari = g % Kickopotamus::numVariants;
            oo.hasRef = true; oo.refGIn = ref.refGIn; oo.refAg = ref.refAg; oo.refL = ref.refL;
            bytes += kick::renderKick (K, oo).outL.size() * 8;
        }

        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        check (ms < 60000.0, fmt ("Suricaja: los 20 golpes de una nota, %.0f ms en un hilo (%.1f MB)", ms, bytes / 1048576.0));
    }

    // 2. Cada nota con su nivel, su variante (según la semicorchea) y su volumen; las colas se solapan
    const auto notes = { Note { 0.0, 60, 127 }, Note { 0.5, 60, 50 }, Note { 0.75, 60, 90 }, Note { 1.25, 60, 127 }, Note { 2.0, 60, 110 } };
    setNotes (*t, audio, notes);
    const auto a = render (audio, *t, folder, 4.0, "caja_512", 512);
    const double d = worstDiff (a, *k, notes, 0, false);
    check (d < 1.0e-5, fmt ("Suricaja: golpes exactos, con su nivel, su variante y las colas solapadas (diferencia %.1e)", d));

    std::set<int> variants, golpes;

    for (auto& n : notes)
    {
        variants.insert (Kickopotamus::variantAt (n.beat));
        golpes.insert (k->hitFor ((float) n.vel / 127.0f, Kickopotamus::variantAt (n.beat)).first);
    }

    check (variants.size() >= 3 && golpes.size() >= 4, fmt ("Suricaja: suenan golpes distintos (%d variantes y %d golpes en 5 notas)",
                                                           (int) variants.size(), (int) golpes.size()));

    // El volumen sigue a la velocidad sin escalones: 100 y 104 caen en el mismo nivel pero no suenan igual de fuerte
    const auto h100 = k->hitFor (100.0f / 127.0f, 0), h104 = k->hitFor (104.0f / 127.0f, 0);
    check (h100.first == h104.first && h104.second > h100.second * 1.05f,
           fmt ("Suricaja: el volumen sigue a la velocidad dentro de un nivel (%.3f y %.3f)", h100.second, h104.second));

    // 3. Mismo resultado con cualquier tamaño de bloque
    const auto b = render (audio, *t, folder, 4.0, "caja_256", 256);
    const auto c = render (audio, *t, folder, 4.0, "caja_441", 441);
    double blockDiff = 0.0;

    for (auto* other : { &b, &c })
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < std::min (a.getNumSamples(), other->getNumSamples()); ++i)
                blockDiff = std::max (blockDiff, (double) std::abs (a.getSample (ch, i) - other->getSample (ch, i)));

    check (blockDiff == 0.0, fmt ("Suricaja: igual con bloques de 512, 256 y 441 (diferencia %.1e)", blockDiff));

    // 4. CORTAR: cada nota corta la anterior con el fundido final de la caja
    k->setCutNotes (true);
    check (k->cutsNotes() && k->getKickJson().contains ("\"cut\":true"), "Suricaja: CORTAR se guarda en la caja");
    k->waitUntilReady (120000);
    const auto e = render (audio, *t, folder, 4.0, "caja_cortar");
    const double dc = worstDiff (e, *k, notes, 0, true);
    check (dc < 1.0e-5, fmt ("Suricaja: con CORTAR, la nota nueva corta la anterior (diferencia %.1e)", dc));
    k->setCutNotes (false);
    check (! k->cutsNotes(), "Suricaja: quitar CORTAR");

    // 5. TECLADO: la nota afina la caja
    k->setFollowNotes (true);
    const int key = k->getKey();
    const auto up = { Note { 0.0, key + 2, 127 }, Note { 1.0, key + 2, 70 } };
    setNotes (*t, audio, up);
    k->waitUntilReady (120000);
    const auto n = render (audio, *t, folder, 3.0, "caja_teclado");
    const double dt = worstDiff (n, *k, up, 2, false);
    check (dt < 1.0e-5, fmt ("Suricaja: TECLADO, +2 semitonos exactos (diferencia %.1e)", dt));
    k->setFollowNotes (false);

    // 6. Se guarda con el proyecto
    setNotes (*t, audio, notes);
    const auto json = k->getKickJson();
    auto file = folder.getChildFile ("suricaja" + juce::String (projectExtension));
    check (te::EditFileOperations (audio.getEdit()).writeToFile (file, false), "Suricaja: guardar el proyecto");
    check (audio.openProject (file), "Suricaja: abrir el proyecto guardado");

    te::AudioTrack* reopened = nullptr;
    Kickopotamus* k2 = nullptr;

    for (auto* tr : audio.getTracks())
        if (auto* found = dynamic_cast<Kickopotamus*> (AudioEngine::getInstrumentOf (*tr)))
        {
            reopened = tr;
            k2 = found;
        }

    check (k2 != nullptr && k2->isCaja() && k2->getKickJson() == json && k2->getPresetIndex() == preset, "Suricaja: la caja vuelve igual");

    if (k2 != nullptr && reopened != nullptr)
    {
        const auto again = render (audio, *reopened, folder, 4.0, "caja_reabierta");
        double reopenDiff = again.getNumSamples() > 0 ? 0.0 : 1.0;

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < std::min (again.getNumSamples(), a.getNumSamples()); ++i)
                reopenDiff = std::max (reopenDiff, (double) std::abs (again.getSample (ch, i) - a.getSample (ch, i)));

        check (reopenDiff == 0.0, fmt ("Suricaja: suena igual al reabrir (diferencia %.1e)", reopenDiff));
    }
}
}
