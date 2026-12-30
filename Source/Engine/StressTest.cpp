#include "StressTest.h"
#include "VirtualDevice.h"
#include "Benchmark.h"
#include "MidiFunctions.h"
#include "Fades.h"
#include "ClipAudio.h"
#include "Effects/Effects.h"
#include "Chameleon/Chameleon.h"
#include "Granite/Granite.h"
#include "Origin2/Origin2.h"
#include "SelfTestArrange.h"
#include "Kick/Kickopotamus.h"
#include "Percu/Percuspin.h"
#include "Grillo/Grillo.h"
#include "Grillo/GrilloLibrary.h"
#include "../UI/AudioDrop.h"
#include <cstdio>
#include <cstdlib>
#include <csignal>
#include <map>

namespace valley
{
namespace
{
    double nowSeconds()     { return juce::Time::getMillisecondCounterHiRes() * 0.001; }
}

//==============================================================================
/** Vigila desde otro hilo: si el hilo principal o el audio dejan de avanzar, lo dice y sale
    (un cuelgue no debe dejar la prueba esperando para siempre). */
class StressTest::Watchdog  : public juce::Thread
{
public:
    Watchdog (VirtualAudioDriver* d, juce::int64 seedToReport)  : juce::Thread ("Valley S - vigilante"), driver (d), seed (seedToReport)
    {
        beat();
        startThread();
    }

    ~Watchdog() override    { stopThread (2000); }

    void beat()             { lastBeat = nowSeconds(); }

    void setCurrent (const juce::String& what)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        current = what;
    }

    juce::String getCurrent()
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        return current;
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            wait (stopOnSlowBlock ? 50 : 500);

            if (nowSeconds() - lastBeat.load() > hangSeconds)
                bail (4, "el hilo principal lleva demasiado sin responder");

            if (driver != nullptr && driver->secondsSinceLastBlock() > 6.0)
                bail (3, "el motor de audio lleva 6 s sin procesar ningún bloque");

           #if JUCE_LINUX
            // Depuración: VALLEY_STRESS_STOP_ON_SLOW_BLOCK=1 detiene el proceso en mitad de un bloque lento
            // (más de 0,3 s) para mirar con un depurador dónde está cada hilo
            if (stopOnSlowBlock && driver != nullptr && driver->currentBlockSeconds() > 0.3)
            {
                std::printf ("\n== BLOQUE LENTO EN MARCHA ==  durante: %s\n", getCurrent().toRawUTF8());
                std::fflush (stdout);
                ::raise (SIGSTOP);
            }
           #endif
        }
    }

private:
    void bail (int code, const char* what)
    {
        std::printf ("\n== ESTRÉS MAL ==  Cuelgue: %s\nÚltimo cambio: %s\nSemilla (para repetirlo): %lld\n",
                     what, getCurrent().toRawUTF8(), (long long) seed);
        std::fflush (stdout);

        // Dónde está cada hilo (Windows): con esto se ve quién espera a quién
        const auto stacks = nativeDescribeAllThreads();

        if (! stacks.empty())
        {
            std::printf ("Pilas de los hilos:%s\n", stacks.c_str());
            std::fflush (stdout);
        }

        std::_Exit (code);
    }

    VirtualAudioDriver* driver;
    const juce::int64 seed;
    // Para depurar con un depurador enganchado: VALLEY_STRESS_HANG_SECONDS=300
    const bool stopOnSlowBlock = juce::SystemStats::getEnvironmentVariable ("VALLEY_STRESS_STOP_ON_SLOW_BLOCK", {}) == "1";
    const double hangSeconds = juce::jmax (5.0, juce::SystemStats::getEnvironmentVariable ("VALLEY_STRESS_HANG_SECONDS", "20").getDoubleValue());
    std::atomic<double> lastBeat { 0.0 };
    juce::SpinLock lock;
    juce::String current;
};

//==============================================================================
StressTest::StressTest (AudioEngine& a, VirtualAudioDriver* d)  : audio (a), driver (d)
{
}

StressTest::~StressTest()
{
    stopTimer();
    watchdog.reset();
}

void StressTest::start (const Options& o)
{
    options = o;
    seed = o.seed != 0 ? o.seed : juce::Time::currentTimeMillis();
    rnd.setSeed (seed);
    toneFile = getTestToneFile();
    projectFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("valley_estres.valleys");
    tester = findTestPlugin (audio);
    memoryStart = nativeProcessMemoryMB();

    std::cout << "== Prueba de estrés ==  semilla " << seed << ", " << o.seconds << " s, un cambio cada "
              << o.intervalMs << " ms" << std::endl;

    // Punto de partida: un proyecto con algo de todo, sonando en bucle
    audio.newProject();
    audio.setBpm (120.0);

    for (int i = 0; i < 6; ++i)
    {
        if (auto* t = (i % 2 == 0) ? audio.addInstrumentTrack() : audio.addAudioTrack())
        {
            if (i % 2 == 0)
                addMidiClip (*t);
            else
                addAudioClips (*t, 3);

            audio.addEffect (t->pluginList, "valleyEqEight");
            audio.addEffect (t->pluginList, "valleyCompressor");
        }
    }

    audio.setCycleRange (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (32.0)));
    audio.setCycleOn (true);
    audio.getTransport().play (false);

    if (driver != nullptr)
        driver->getStats (true);

    watchdog = std::make_unique<Watchdog> (driver, seed);
    startTime = nowSeconds();
    nextReopenAt = startTime + 20.0;
    startTimer (juce::jmax (1, o.intervalMs));
}

void StressTest::note (const juce::String& what)
{
    ++counts[what.upToFirstOccurrenceOf (":", false, false)];
    const auto line = "#" + juce::String (steps) + " " + what;

    if (watchdog != nullptr)
        watchdog->setCurrent (line);

    lastNote = what;
    std::cout << line << std::endl;
}

//==============================================================================
te::AudioTrack* StressTest::randomTrack()
{
    auto tracks = audio.getTracks();
    return tracks.isEmpty() ? nullptr : tracks[rnd.nextInt (tracks.size())];
}

te::AudioTrack* StressTest::randomTrackWithClips()
{
    juce::Array<te::AudioTrack*> withClips;

    for (auto* t : audio.getTracks())
        if (! t->getClips().isEmpty())
            withClips.add (t);

    return withClips.isEmpty() ? nullptr : withClips[rnd.nextInt (withClips.size())];
}

te::Clip* StressTest::randomClip()
{
    if (auto* t = randomTrackWithClips())
    {
        auto clips = t->getClips();
        return clips[rnd.nextInt (clips.size())];
    }

    return nullptr;
}

te::Plugin* StressTest::randomEffect (te::AudioTrack* in)
{
    if (in == nullptr)
        in = randomTrack();

    if (in == nullptr)
        return nullptr;

    auto effects = AudioEngine::getEffects (in->pluginList);
    return effects.isEmpty() ? nullptr : effects[rnd.nextInt (effects.size())];
}

te::AutomatableParameter* StressTest::randomParameter()
{
    auto* t = randomTrack();

    if (t == nullptr)
        return nullptr;

    // Efectos o el instrumento de la pista
    te::Plugin* p = rnd.nextInt (3) == 0 ? AudioEngine::getInstrumentOf (*t) : randomEffect (t);

    if (p == nullptr)
        return nullptr;

    auto params = p->getAutomatableParameters();
    return params.isEmpty() ? nullptr : params[rnd.nextInt (params.size())];
}

void StressTest::addMidiClip (te::AudioTrack& t)
{
    auto& ts = audio.getEdit().tempoSequence;
    const double startBeat = rnd.nextInt (8) * 4.0;
    const double lengthBeats = (1 + rnd.nextInt (4)) * 4.0;

    if (auto clip = t.insertMIDIClip (txt ("estrés"), ts.toTime (te::BeatRange (te::BeatPosition::fromBeats (startBeat),
                                                                         te::BeatDuration::fromBeats (lengthBeats))), nullptr))
    {
        const int notes = 4 + rnd.nextInt (28);

        for (int i = 0; i < notes; ++i)
            clip->getSequence().addNote (36 + rnd.nextInt (48), te::BeatPosition::fromBeats (rnd.nextDouble() * (lengthBeats - 0.25)),
                                         te::BeatDuration::fromBeats (0.1 + rnd.nextDouble() * 2.0), 30 + rnd.nextInt (97), 0, nullptr);
    }
}

void StressTest::addAudioClips (te::AudioTrack& t, int count)
{
    for (int i = 0; i < count; ++i)
        if (auto* c = audio.importAudio (toneFile, t, te::BeatPosition::fromBeats (rnd.nextInt (28))))
        {
            c->setAutoTempo (rnd.nextBool());

            if (c->getAutoTempo())
                ClipHelpers::setWarpMode (*c, (ClipHelpers::WarpMode) rnd.nextInt (6));
        }
}

/** Lo que se puede hacer con un Grillo: tocar mandos, pasos, moduladores y efectos, tocar en directo, grabar… */
void StressTest::changeGrillo (grillo::Grillo& g)
{
    static const juce::StringArray things { "elegir", "mando", "punch-in", "nota", "silenciar", "pasos", txt ("módulo"), "quitar", "escuchar", "remuestrear", "grabar", "demo", "entrada", "automatizar", "automatizar", "ventana" };
    // Abrir y cerrar su ventana es lento (arranca un navegador): solo si se pide
    static const bool windows = juce::SystemStats::getEnvironmentVariable ("VALLEY_ESTRES_VENTANAS", {}).isNotEmpty();

    const int what = rnd.nextInt (windows ? things.size() : things.size() - 1);
    const int sound = rnd.nextInt (grillo::numTracks);
    note ("grillo: " + things[what] + " " + juce::String (sound + 1));

    const auto change = [&g] (int part, auto&& f)
    {
        auto json = juce::JSON::parse (g.getPart (part));
        f (json);
        g.beginChange (txt ("estrés"));
        g.setPart (part, juce::JSON::toString (json, true));
    };

    const auto object = [] (std::initializer_list<std::pair<const char*, juce::var>> values)
    {
        auto* o = new juce::DynamicObject();
        for (auto& [name, value] : values) o->setProperty (name, value);
        return juce::var (o);
    };

    switch (what)
    {
        case 0:  g.setSelected (rnd.nextInt (grillo::numTracks + 1) - 1); g.setPattern (rnd.nextInt (grillo::numPatterns)); break;
        case 1:  g.setParam ({ sound, grillo::soundParams[rnd.nextInt (grillo::soundParams.n)].id }, rnd.nextDouble()); break;
        case 2:  g.setPunch (rnd.nextBool() ? rnd.nextInt (33) : 0); break;
        case 3:  { const int n = 48 + rnd.nextInt (24); g.noteOn (sound, n, 0.3f + 0.7f * rnd.nextFloat()); if (rnd.nextInt (4) != 0) g.noteOff (sound, n); break; }
        case 4:  g.setMuted (sound, ! g.isMuted (sound)); break;

        case 5:
            change (grillo::Grillo::patternPart + g.getPattern(), [&] (juce::var& p)
            {
                auto track = p["tracks"][sound];
                const int length = 1 + rnd.nextInt (64);
                track.getDynamicObject()->setProperty ("len", length);

                for (int k = rnd.nextInt (8); --k >= 0;)
                {
                    juce::Array<juce::var> n;
                    for (int i = 1 + rnd.nextInt (3); --i >= 0;) n.add (48 + rnd.nextInt (24));
                    track["steps"].getArray()->set (rnd.nextInt (length), rnd.nextInt (4) == 0 ? juce::var()
                        : object ({ { "n", n }, { "v", rnd.nextDouble() }, { "l", 1 + rnd.nextInt (6) }, { "p", rnd.nextDouble() }, { "r", 1 + rnd.nextInt (4) }, { "u", 0 }, { "c", 0 }, { "k", object ({}) } }));
                }
            });
            break;

        case 6:
            change (grillo::Grillo::soundPart + sound, [&] (juce::var& s)
            {
                const int id = (int) s["nid"];
                s.getDynamicObject()->setProperty ("nid", id + 1);

                if (rnd.nextBool() && s["fx"].size() < 5)
                    s["fx"].getArray()->add (object ({ { "id", id }, { "type", juce::String (grillo::fxTypes[rnd.nextInt (grillo::numFxTypes)].id) }, { "on", true }, { "p", object ({}) } }));
                else if (s["mods"].size() < 5)
                    s["mods"].getArray()->add (object ({ { "id", id }, { "type", juce::String (grillo::modTypes[rnd.nextInt (grillo::numModTypes)].id) }, { "on", true }, { "p", object ({}) },
                                                { "routes", juce::Array<juce::var> { object ({ { "to", juce::String (grillo::soundParams[rnd.nextInt (grillo::soundParams.n)].id) }, { "d", rnd.nextDouble() * 2 - 1 } }) } } }));
            });
            break;

        case 7:
            change (grillo::Grillo::soundPart + sound, [&] (juce::var& s) { s[rnd.nextBool() ? "fx" : "mods"].getArray()->clear(); });
            break;

        case 8:  { const auto all = g.getAllSamples(); g.audition (all.isEmpty() || rnd.nextBool() ? juce::String() : all[rnd.nextInt (all.size())]); break; }
        case 9:  { std::vector<float> l, r; if (g.readSampled (l, r)) g.stopSampling(); else g.startSampling (rnd.nextBool(), rnd.nextBool() ? 0.0 : 0.05); break; }
        case 10: g.setRecording (! g.isRecording()); break;
        case 11: g.beginChange ("demo"); g.setProject (juce::JSON::toString (juce::JSON::parse (grillo::Library::getDemoProject())["project"], true)); break;
        case 12: if (g.isInputOpen()) g.closeInput(); else g.openInput(); break;
        case 13:
        case 14:
        {
            // Cualquiera de sus mandos, creado al vuelo y con unos puntos (o sin los que tenía)
            const auto list = g.getCatalogue();

            if (auto* p = g.useParameter (list[(size_t) rnd.nextInt ((int) list.size())].id))
            {
                auto* const um = &g.edit.getUndoManager();
                um->beginNewTransaction (txt ("estrés"));

                if (p->getCurve().getNumPoints() > 0 && rnd.nextInt (3) == 0)
                    p->getCurve().clear (um);
                else
                    for (int i = 1 + rnd.nextInt (6); --i >= 0;)
                        p->getCurve().addPoint (te::TimePosition::fromSeconds (rnd.nextDouble() * 8.0), p->snapToState (p->valueRange.convertFrom0to1 (rnd.nextFloat())), rnd.nextFloat() * 2 - 1, um);
            }

            break;
        }

        default: if (g.windowState->isWindowShowing()) g.windowState->closeWindowExplicitly(); else g.showWindowExplicitly(); break;
    }
}

//==============================================================================
void StressTest::timerCallback()
{
    if (watchdog != nullptr)
        watchdog->beat();

    if (nowSeconds() - startTime >= options.seconds)
    {
        finish();
        return;
    }

    ++steps;
    step();

    // ¿Algún bloque de audio ha tardado más que su duración mientras se hacía este cambio? (sería un corte)
    if (driver != nullptr)
    {
        const auto st = driver->getStats (false);

        if (st.overruns > lastOverruns)
        {
            const auto line = txt ("   ↳ ") + juce::String (st.overruns - lastOverruns) + txt (" bloque(s) lento(s) durante el cambio #")
                            + juce::String (steps) + (st.maxLoad > lastMaxLoad ? txt (" (peor: ") + juce::String (juce::roundToInt (st.maxLoad * 100.0)) + " %)" : juce::String());
            std::cout << line << std::endl;
            slowSteps.add (lastNote + txt (" → ") + juce::String (st.overruns - lastOverruns));
        }

        lastOverruns = st.overruns;
        lastMaxLoad = st.maxLoad;
    }
}

void StressTest::step()
{
    auto& edit = audio.getEdit();
    auto& tc = audio.getTransport();
    auto* um = &edit.getUndoManager();
    const int numTracks = audio.getTracks().size();
    const double now = nowSeconds();

    // Grabación en marcha: se para cuando le toca
    if (audio.isRecording() || recordStopAt > 0.0)
    {
        if (now >= recordStopAt)
        {
            recordStopAt = 0.0;

            note ("grabar: parar");

            if (audio.isRecording())
                audio.toggleRecord();
            else
                tc.stop (false, false);   // aún en la cuenta atrás: se cancela

            tc.play (false);
        }

        return;   // mientras graba, solo se espera (como alguien grabando)
    }

    // De vez en cuando, guardar y volver a abrir el proyecto (la interfaz se reconstruye entera)
    if (now >= nextReopenAt)
    {
        nextReopenAt = now + 20.0 + rnd.nextDouble() * 10.0;
        note ("guardar y abrir: " + juce::String (numTracks) + " pistas");
        const bool wasPlaying = tc.isPlaying();
        te::EditFileOperations (edit).writeToFile (projectFile, false);
        audio.openProject (projectFile);

        if (wasPlaying)
            audio.getTransport().play (false);

        return;
    }

    struct Op { const char* name; int weight; };
    static const Op ops[] = {
        { "pista de instrumento", 6 }, { "pista de audio", 5 }, { "borrar pista", 5 }, { "duplicar pista", 2 },
        { "añadir efecto", 8 }, { "quitar efecto", 5 }, { "mover efecto", 2 }, { "parámetro", 12 },
        { "automatización", 4 }, { "mover clip", 5 }, { "alargar clip", 3 }, { "borrar clip", 2 }, { "cortar clip", 2 }, { "fundidos", 5 },
        { "clip MIDI", 3 }, { "funciones MIDI", 2 }, { "mute", 3 }, { "solo", 2 }, { "volumen", 3 }, { "tempo", 3 },
        { "punto de tempo", 1 }, { "compás", 1 }, { "reproducir o parar", 4 }, { "saltar", 4 }, { "ciclo", 2 },
        { "deshacer", 4 }, { "rehacer", 2 }, { "warp", 3 }, { "transponer", 2 }, { "envío", 2 }, { "salida a bus", 1 },
        { "track stack", 1 }, { "arrastrar pistas", 3 }, { "sidechain", 1 }, { "instrumento", 1 }, { "metrónomo", 1 }, { "seleccionar", 4 },
        { "grabar", 1 }, { "rebotar", 1 }, { "congelar", 2 }, { "ajuste del motor", 1 }, { "proyecto nuevo", 1 },
        { "kickopotamus", 3 }, { "suricaja", 3 }, { "percu", 3 }, { "grillo", 6 }, { "granite", 4 }, { "arrastrar audio", 2 }, { "origin2", 5 }, { "insertados", 4 }, { "chameleon", 5 } };

    // VALLEY_ESTRES_MAS=<cambio>: ese sale tanto como todos los demás juntos, para apretar algo concreto
    static const auto favourite = juce::SystemStats::getEnvironmentVariable ("VALLEY_ESTRES_MAS", {});
    int total = 0;

    for (auto& o : ops)
        total += o.weight;

    int pick = rnd.nextInt (total);
    juce::String op = favourite.isNotEmpty() && rnd.nextBool() ? favourite : juce::String();

    for (auto& o : ops)
    {
        if (op.isNotEmpty())
            break;

        if (pick < o.weight)
            op = juce::String::fromUTF8 (o.name);

        pick -= o.weight;
    }

    // Demasiadas pistas: se borra en vez de añadir
    if (numTracks >= options.maxTracks && (op.startsWith ("pista de") || op == "duplicar pista"))
        op = "borrar pista";

    auto* t = randomTrack();

    if (op == "pista de instrumento")
    {
        note (op);

        if (auto* nt = audio.addInstrumentTrack())
        {
            addMidiClip (*nt);

            if (rnd.nextBool())
                audio.addEffect (nt->pluginList, fx::getEffectTypes()[(size_t) rnd.nextInt ((int) fx::getEffectTypes().size())].xmlType);
        }
    }
    else if (op == "pista de audio")
    {
        note (op);

        if (auto* nt = audio.addAudioTrack())
            addAudioClips (*nt, 1 + rnd.nextInt (4));
    }
    else if (op == "borrar pista" && t != nullptr && numTracks > 3)
    {
        note (op + ": " + t->getName());
        audio.deleteTrack (t);
    }
    else if (op == "duplicar pista" && t != nullptr)
    {
        note (op + ": " + t->getName());
        audio.duplicateTrack (*t, rnd.nextBool());
    }
    else if (op == "añadir efecto" && t != nullptr)
    {
        auto& types = fx::getEffectTypes();
        const auto* type = types[(size_t) rnd.nextInt ((int) types.size())].xmlType;
        note (op + ": " + type + " en " + t->getName());
        audio.addEffect (rnd.nextInt (8) == 0 ? audio.getMasterPlugins() : t->pluginList, type);
    }
    else if (op == "quitar efecto")
    {
        if (auto* e = randomEffect (t))
        {
            note (op + ": " + e->getName());
            audio.removeEffect (*e);
        }
    }
    else if (op == "mover efecto")
    {
        if (auto* e = randomEffect (t))
        {
            note (op + ": " + e->getName());
            audio.moveEffect (*e, rnd.nextBool() ? 1 : -1);
        }
    }
    else if (op == "parámetro")
    {
        if (auto* p = randomParameter())
        {
            note (op + ": " + p->getParameterName());
            p->setNormalisedParameter (rnd.nextFloat(), juce::sendNotification);
        }
    }
    else if (op == "automatización")
    {
        if (auto* p = randomParameter())
        {
            note (op + ": " + p->getParameterName());
            const auto range = p->getValueRange();

            for (int i = 0; i < 1 + rnd.nextInt (6); ++i)
                p->getCurve().addPoint (te::TimePosition::fromSeconds (rnd.nextDouble() * 16.0),
                                        range.getStart() + rnd.nextFloat() * range.getLength(), 0.0f, um);
        }
    }
    else if (op == "mover clip")
    {
        if (auto* c = randomClip())
        {
            note (op + ": " + c->getName());
            c->setStart (te::TimePosition::fromSeconds (rnd.nextDouble() * 16.0), false, true);
        }
    }
    else if (op == "alargar clip")
    {
        if (auto* c = randomClip())
        {
            note (op + ": " + c->getName());
            c->setLength (te::TimeDuration::fromSeconds (0.1 + rnd.nextDouble() * 8.0), true);
        }
    }
    else if (op == "borrar clip")
    {
        if (auto* c = randomClip())
        {
            note (op + ": " + c->getName());
            c->removeFromParent();
        }
    }
    else if (op == "cortar clip")
    {
        if (auto* c = randomClip())
            if (auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack()))
            {
                note (op + ": " + c->getName());
                const auto pos = c->getPosition();
                ct->splitClip (*c, pos.getStart() + pos.getLength() * (0.2 + 0.6 * rnd.nextDouble()));
            }
    }
    else if (op == "fundidos")
    {
        te::AudioClipBase* c = nullptr;

        for (int i = 0; i < 20 && c == nullptr; ++i)
            c = dynamic_cast<te::AudioClipBase*> (randomClip());

        if (c == nullptr)
            return;

        using fades::Side;
        const auto side = rnd.nextBool() ? Side::in : Side::out;
        const auto range = fades::getLogicalRange (*c);
        const auto inside = range.getStart() + range.getLength() * (0.1 + 0.8 * rnd.nextDouble());
        const int what = rnd.nextInt (7);
        note (op + " " + juce::String (what) + ": " + c->getName());

        switch (what)
        {
            case 0:  fades::setFade (*c, side, rnd.nextDouble() * 2.0); break;
            case 1:  fades::setCurve (*c, side, fades::makeCurve ({ rnd.nextFloat() * 2.0f - 1.0f, rnd.nextFloat() * 2.0f - 1.0f })); break;
            case 2:  fades::trimStart (*c, inside); fades::validate (audio.getEdit()); break;
            case 3:  if (auto* ct = c->getClipTrack()) fades::addEdgeFades (audio.getEdit(), fades::trimOverlapped (*ct, { c })); break;
            case 4:  fades::removeFromSelection ({ c }); break;
            default:
                // Cortar y unir con un crossfade: lo más normal
                if (auto* right = dynamic_cast<te::AudioClipBase*> (fades::split (*c, inside)))
                    fades::setCrossfade (*c, *right, rnd.nextDouble() * 2.0, rnd.nextDouble() * 2.0);
                else if (auto* n = fades::getNeighbour (*c, Side::out))
                    fades::setCrossfade (*c, *n, rnd.nextDouble() * 2.0, rnd.nextDouble() * 2.0);
        }

        // Tras repasarlos una vez no puede quedar nada que arreglar
        fades::validate (audio.getEdit());

        if (fades::validate (audio.getEdit()))
            problems.addIfNotAlreadyThere (txt ("fundidos: un crossfade no llega a quedar en orden"));
    }
    else if (op == "clip MIDI")
    {
        if (t != nullptr && AudioEngine::getInstrumentOf (*t) != nullptr)
        {
            note (op + ": " + t->getName());
            addMidiClip (*t);
        }
    }
    else if (op == "funciones MIDI")
    {
        if (auto* mc = dynamic_cast<te::MidiClip*> (randomClip()))
        {
            note (op + ": " + mc->getName());
            auto notes = mc->getSequence().getNotes();

            switch (rnd.nextInt (4))
            {
                case 0:  MidiFunctions::humanise (notes, 30.0, 20, 30.0, um, rnd); break;
                case 1:  MidiFunctions::quantise (notes, 0.25, 1.0, rnd.nextBool(), um); break;
                case 2:  MidiFunctions::transpose (notes, rnd.nextInt (25) - 12, um); break;
                default: MidiFunctions::legato (notes, um); break;
            }
        }
    }
    else if (op == "mute" && t != nullptr)
    {
        note (op + ": " + t->getName());
        audio.setTrackMute (*t, ! t->isMuted (false));
    }
    else if (op == "solo" && t != nullptr)
    {
        note (op + ": " + t->getName());
        audio.setTrackSolo (*t, ! t->isSolo (false));
    }
    else if (op == "volumen" && t != nullptr)
    {
        note (op + ": " + t->getName());
        audio.setTrackVolumeDb (*t, -40.0f + rnd.nextFloat() * 46.0f);
    }
    else if (op == "tempo")
    {
        note (op);
        audio.setBpm (60.0 + rnd.nextDouble() * 130.0);
    }
    else if (op == "punto de tempo")
    {
        note (op);

        if (rnd.nextBool() || audio.getTempoPoints().size() < 2)
            audio.addTempoPoint (4.0 + rnd.nextInt (28), 70.0 + rnd.nextDouble() * 110.0);
        else
            audio.removeTempoPoint (1 + rnd.nextInt (audio.getTempoPoints().size() - 1));
    }
    else if (op == "compás")
    {
        static const char* sigs[] = { "4/4", "3/4", "6/8", "5/4", "7/8" };
        note (op);
        audio.setTimeSignature (sigs[rnd.nextInt (5)]);
    }
    else if (op == "reproducir o parar")
    {
        note (op);

        if (tc.isPlaying())
            tc.stop (false, false);
        else
            tc.play (false);
    }
    else if (op == "saltar")
    {
        note (op);
        tc.setPosition (te::TimePosition::fromSeconds (rnd.nextDouble() * 20.0));
    }
    else if (op == "ciclo")
    {
        note (op);

        if (rnd.nextBool())
            audio.setCycleOn (! audio.isCycleOn());
        else
            audio.setCycleRange (te::BeatRange (te::BeatPosition::fromBeats (rnd.nextInt (16)),
                                                te::BeatDuration::fromBeats (1 + rnd.nextInt (32))));
    }
    else if (op == "deshacer")
    {
        note (op);
        edit.undo();
    }
    else if (op == "rehacer")
    {
        note (op);
        edit.redo();
    }
    else if (op == "warp")
    {
        if (auto* ac = dynamic_cast<te::WaveAudioClip*> (randomClip()))
        {
            const auto mode = (ClipHelpers::WarpMode) rnd.nextInt (6);
            note (op + ": " + ClipHelpers::getWarpModeName (mode));
            ac->setAutoTempo (true);
            ClipHelpers::setWarpMode (*ac, mode);
        }
    }
    else if (op == "transponer")
    {
        if (auto* ac = dynamic_cast<te::AudioClipBase*> (randomClip()))
        {
            note (op + ": " + ac->getName());
            ac->setPitchChange ((float) (rnd.nextInt (25) - 12));
        }
    }
    else if (op == "envío" && t != nullptr && ! AudioEngine::isBusTrack (*t))
    {
        note (op + ": " + t->getName());

        auto sends = AudioEngine::getSends (*t);

        if (! sends.isEmpty() && rnd.nextBool())
            audio.removeSend (*sends[rnd.nextInt (sends.size())]);
        else
            audio.addSend (*t, rnd.nextInt (4));
    }
    else if (op == "salida a bus" && t != nullptr && ! AudioEngine::isBusTrack (*t))
    {
        note (op + ": " + t->getName());

        if (rnd.nextBool())
            audio.setTrackOutput (*t, nullptr);
        else
            audio.setTrackOutputToBus (*t, rnd.nextInt (4));
    }
    else if (op == "track stack")
    {
        auto tracks = audio.getTracks();
        juce::Array<te::AudioTrack*> group;

        for (auto* tr : tracks)
            if (! AudioEngine::isBusTrack (*tr) && audio.getStackOf (*tr) == nullptr && group.size() < 3 && rnd.nextBool())
                group.add (tr);

        if (rnd.nextBool() && group.size() >= 2)
        {
            note (op + ": crear");
            audio.createTrackStack (group);
        }
        else
        {
            for (auto* tr : tracks)
                if (AudioEngine::getTrackKind (*tr) == AudioEngine::TrackKind::stack)
                {
                    note (op + ": deshacer");
                    audio.dissolveStack (*tr);
                    break;
                }
        }
    }
    else if (op == "arrastrar pistas")
    {
        // Como al soltarlas con el ratón: detrás de cualquiera, dentro o fuera de un stack
        auto tracks = audio.getTracks();
        juce::Array<te::AudioTrack*> chosen;

        for (int i = 1 + rnd.nextInt (3); --i >= 0;)
            chosen.addIfNotAlreadyThere (tracks[rnd.nextInt (tracks.size())]);

        auto* after = tracks[rnd.nextInt (tracks.size() + 1)];   // fuera de la lista: al principio
        auto* stack = after != nullptr && AudioEngine::getTrackKind (*after) == AudioEngine::TrackKind::stack && rnd.nextBool()
                        ? after : after != nullptr ? audio.getStackOf (*after) : nullptr;
        note (op + ": " + juce::String (chosen.size()) + (stack != nullptr ? txt (" (a un stack)") : juce::String()));
        audio.moveTracks (chosen, after, stack);

        if (audio.getTracks().size() != tracks.size())
            problems.add (txt ("arrastrar pistas: se ha perdido alguna"));
    }
    else if (op == "sidechain")
    {
        for (auto* tr : audio.getTracks())
            for (auto* e : AudioEngine::getEffects (tr->pluginList))
                if (e->getPluginType() == "valleyCompressor" || e->getPluginType() == "valleyGlue")
                {
                    auto* source = randomTrack();
                    note (op + ": " + e->getName());
                    audio.setEffectSidechain (*e, source != nullptr && source != tr && rnd.nextBool() ? source->itemID : te::EditItemID());
                    return;
                }
    }
    else if (op == "instrumento" && t != nullptr && AudioEngine::getInstrumentOf (*t) != nullptr)
    {
        const int which = rnd.nextInt (8);
        note (op + " (" + juce::StringArray { "4OSC", "Kickopotamus", "Grillo", "Suricaja", "Percuspin", "Granite", "ORIGIN", "Chameleon" }[which] + "): " + t->getName());

        if (which == 0)  audio.setInstrument (*t, nullptr);
        else             audio.setNativeInstrument (*t, which == 1 ? kick::Kickopotamus::xmlTypeName
                                                         : which == 2 ? grillo::Grillo::xmlTypeName
                                                         : which == 3 ? kick::Suricaja::xmlTypeName
                                                         : which == 5 ? granite::Granite::xmlTypeName
                                                         : which == 7 ? chameleon::Chameleon::xmlTypeName
                                                         : which == 6 ? origin2::Origin2::xmlTypeName : percu::Percuspin::xmlTypeName);
    }
    else if (op == "chameleon")
    {
        juce::Array<chameleon::Chameleon*> all;
        for (auto* tr : audio.getTracks())
            if (auto* c = dynamic_cast<chameleon::Chameleon*> (AudioEngine::getInstrumentOf (*tr))) all.add (c);
        if (all.isEmpty() || (all.size() < 4 && rnd.nextInt (8) == 0))
        {
            if (t == nullptr || AudioEngine::getInstrumentOf (*t) == nullptr) return;
            note (op + " (poner): " + t->getName());
            audio.setNativeInstrument (*t, chameleon::Chameleon::xmlTypeName);
            return;
        }
        auto& c = *all[rnd.nextInt (all.size())];
        const int what = rnd.nextInt (11);
        note (op + ": " + juce::StringArray { "soltar audio", "soltar audio en zona", "mandos", "zonas", "cortes", "ventana", "carpeta", "vaciar", "vista previa", "principio y final", "todos los mandos" }[what]);
        juce::String text;
        if (what < 2)
        {
            AudioPiece piece;
            piece.name = "Estres " + juce::String (rnd.nextInt (6));
            piece.sampleRate = rnd.nextBool() ? 48000.0 : 44100.0;
            const float turn = 0.01f + 0.1f * rnd.nextFloat();
            for (int i = 2000 + rnd.nextInt (90000), k = 0; k < i; ++k) piece.left.push_back (0.3f * std::sin (turn * (float) k) + 0.1f * rnd.nextFloat());
            if (what == 0) c.setSample (piece, text); else c.addSample (piece, rnd.nextInt (128), text);
        }
        else if (what == 2) for (int i = 0; i < 12; ++i) c.getParam (rnd.nextInt (chameleon::numParams)).setNormalisedParameter (rnd.nextFloat(), juce::sendNotificationSync);
        else if (what == 3 || what == 4 || what == 8)
        {
            auto p = c.getProgram();
            if (p.isEmpty()) return;
            if (what == 4 && p.quick) { p.play = chameleon::Program::Play::slice; p.slices = c.findSlices (rnd.nextBool() ? 0 : 8, rnd.nextFloat()); }
            if (what == 4 && ! p.quick) { p.zones.erase (p.zones.begin()); if (p.zones.empty()) p = {}; }
            else if (what != 4)
            {
                if (p.quick) p.zones[0].loop = (chameleon::Loop) rnd.nextInt (4);
                else
                {
                    auto z = p.zones[(size_t) rnd.nextInt ((int) p.zones.size())];
                    z.lowKey = rnd.nextInt (100); z.highKey = z.lowKey + rnd.nextInt (28); z.root = rnd.nextInt (128); z.reverse = rnd.nextBool(); z.loop = (chameleon::Loop) rnd.nextInt (4);
                    z.loopStart = rnd.nextInt (9000); z.crossfade = rnd.nextInt (5000); z.start = rnd.nextInt (3000);
                    if (p.zones.size() < 60) p.zones.push_back (z);
                }
            }
            if (what == 8) c.preview (p); else c.setProgram (p, "Chameleon");
        }
        else if (what == 5) { if (c.windowState->isWindowShowing()) c.windowState->closeWindowExplicitly(); else c.showWindowExplicitly(); }
        else if (what == 6) c.import ({ toneFile, toneFile }, 0, [safe = te::Plugin::Ptr (&c), &c] (chameleon::Chameleon::ImportResult r) { if (r.error.isEmpty() && r.program.samples.size() < 200) c.apply (r); });
        else if (what == 7) c.clearProgram();
        else if (what == 9)
        {
            // Lo que hace quien arrastra el principio y el final mientras suena, y escucha una zona suelta
            auto p = c.getProgram();
            for (int i = 0; i < 6 && ! p.isEmpty(); ++i)
            {
                auto& z = p.zones[(size_t) rnd.nextInt ((int) p.zones.size())];
                z.start = rnd.nextInt (20000); z.end = rnd.nextBool() ? 0 : z.start + 64 + rnd.nextInt (60000); z.loopEnd = rnd.nextBool() ? 0 : rnd.nextInt (60000);
                z.release = rnd.nextBool() ? -1.0f : (float) rnd.nextInt (900);
                p.made.release = rnd.nextBool() ? -1.0f : (float) rnd.nextInt (900);
                c.preview (p);
                c.tryZone (rnd.nextInt ((int) p.zones.size() + 1) - 1);
            }
            c.setProgram (p, "Chameleon");
            c.tryZone (-1);
        }
        else for (int i = 0; i < chameleon::numParams; ++i) c.getParam (i).setNormalisedParameter (rnd.nextFloat(), juce::sendNotificationSync);
    }
    else if (op == "origin2" || op == "insertados")        // «insertados»: los efectos de la biblioteca metidos en su cadena
    {
        juce::Array<origin2::Origin2*> all;
        for (auto* tr : audio.getTracks())
            if (auto* o = dynamic_cast<origin2::Origin2*> (AudioEngine::getInstrumentOf (*tr))) all.add (o);

        if (all.isEmpty() || (all.size() < 4 && rnd.nextInt (8) == 0))
        {
            if (t == nullptr || AudioEngine::getInstrumentOf (*t) == nullptr) return;
            note (op + " (poner): " + t->getName());
            audio.setNativeInstrument (*t, origin2::Origin2::xmlTypeName);
            return;
        }

        auto& o = *all[rnd.nextInt (all.size())];
        const int what = op == "insertados" ? 17 : rnd.nextInt (17);
        note (op + ": " + juce::StringArray { "mandos", "todos los mandos", "preset", "tabla", "rutas", "A/B", "calidad", "comparar", "ventana", "fuentes", "textura", "soltar audio", "filtros", "efectos", "dibujar", "variar", "escuchar", "efectos de fuera" }[what]);
        juce::String text;
        const auto& presets = origin2::Presets::factory();

        if (what == 0)
            for (int i = 0; i < 12; ++i) o.getParam (rnd.nextInt (origin2::numParams)).setNormalisedParameter (rnd.nextFloat(), juce::sendNotificationSync);
        else if (what == 1)
        {
            std::vector<std::pair<int, float>> values;
            for (int i = 0; i < origin2::numParams; ++i)
            {
                const auto& s = o.getSpecs()[(size_t) i];
                values.push_back ({ i, rnd.nextInt (3) == 0 ? s.min + (s.max - s.min) * rnd.nextFloat() : s.def });
            }
            o.setMany (values, "ORIGIN");
        }
        else if (what == 2) o.loadPreset (presets[(size_t) rnd.nextInt ((int) presets.size())].patch, text);
        else if (what == 3) o.setTableId (rnd.nextInt (origin2::numOscs), origin2::Factory::id (rnd.nextInt (origin2::Factory::count())));
        else if (what == 4)
        {
            const int r = rnd.nextInt (origin2::numRoutes);
            o.setMany ({ { origin2::route (r, origin2::routeSource), (float) rnd.nextInt (origin2::numSources) }, { origin2::route (r, origin2::routeDest), (float) rnd.nextInt (origin2::numDests) },
                         { origin2::route (r, origin2::routeAmount), 200.0f * rnd.nextFloat() - 100.0f } }, "ORIGIN");
        }
        else if (what == 5) o.chooseSlot (! o.isOnB());
        else if (what == 6) o.setQuality (rnd.nextInt (3));
        else if (what == 7) o.compare (! o.isComparing());
        else if (what == 15) { if (o.isVaried() && rnd.nextBool()) o.backToOriginal(); else o.vary ({ (uint32_t) rnd.nextInt (1000) + 1, 100.0f * rnd.nextFloat(), (unsigned) rnd.nextInt (128) }); }
        else if (what == 16) { if (rnd.nextInt (3) == 0) o.stopAudition(); else o.audition (rnd.nextInt (origin2::numOscs)); }
        else if (what == 9)
        {
            // Motor, quién modula a quién (también en círculo), Warp y unison de los tres a la vez
            std::vector<std::pair<int, float>> values;
            for (int i = 0; i < origin2::numOscs; ++i)
                for (auto [param, options] : { std::pair { origin2::oscEngine, 3 }, { origin2::oscModType, 6 }, { origin2::oscModSource, 4 }, { origin2::oscWarp, 4 }, { origin2::oscOn, 2 }, { origin2::oscUnison, origin2::maxUnison } })
                    values.push_back ({ origin2::osc (i, param), (float) (rnd.nextInt (options) + (param == origin2::oscUnison ? 1 : 0)) });
            o.setMany (values, "ORIGIN");
        }
        else if (what == 12)
        {
            // Por dónde va cada fuente, los dos filtros con cualquier modelo (también los de línea de retardo) y la saturación, encendidos y apagados
            std::vector<std::pair<int, float>> values { { origin2::filterLink, (float) rnd.nextInt (2) }, { origin2::satOn, (float) rnd.nextInt (2) }, { origin2::satType, (float) rnd.nextInt (3) },
                                                        { origin2::satDrive, 36.0f * rnd.nextFloat() }, { origin2::satBias, 200.0f * rnd.nextFloat() - 100.0f }, { origin2::subRoute, (float) rnd.nextInt (4) } };
            for (int i = 0; i < origin2::numOscs; ++i) values.push_back ({ origin2::osc (i, origin2::oscRoute), (float) rnd.nextInt (4) });
            for (int f = 0; f < origin2::numFilters; ++f)
                for (auto [param, value] : { std::pair { origin2::fltOn, (float) rnd.nextInt (2) }, { origin2::fltModel, (float) rnd.nextInt (origin2::numFilterModels) }, { origin2::fltRes, 100.0f * rnd.nextFloat() }, { origin2::fltDrive, 36.0f * rnd.nextFloat() } })
                    values.push_back ({ origin2::flt (f, param), value });
            o.setMany (values, "ORIGIN");
        }
        else if (what == 13)
        {
            // Los efectos: encender, apagar, cambiar de sitio y de carril, con cualquier ajuste
            std::vector<std::pair<int, float>> values;
            for (int i = 0; i < origin2::numFxParams; ++i)
            {
                const auto& s = o.getSpecs()[(size_t) origin2::fxp (i)];
                if (rnd.nextInt (3) == 0) values.push_back ({ origin2::fxp (i), s.choices.isEmpty() && s.unit != valley::fx::Unit::toggle ? s.min + (s.max - s.min) * rnd.nextFloat() : (float) rnd.nextInt ((int) (s.max - s.min) + 1) + s.min });
            }
            o.setMany (values, "ORIGIN");
        }
        else if (what == 14)
        {
            // El secuenciador y un LFO dibujado, con Curve y Via en una ruta
            origin2::Origin2::Shape shape {};
            std::vector<origin2::LfoCurve::Point> points { { 0, 2.0f * rnd.nextFloat() - 1.0f, 0 } };
            for (int i = 2 + rnd.nextInt (100); --i > 0;) points.push_back ({ std::min (1.0f, points.back().x + 0.04f * rnd.nextFloat() * (float) rnd.nextInt (2)), 2.0f * rnd.nextFloat() - 1.0f, 2.0f * rnd.nextFloat() - 1.0f });
            points.push_back ({ 1.0f, 0, 0 });
            shape.fill (points);
            shape.loop = rnd.nextInt (shape.size) - 1;
            const int l = rnd.nextInt (origin2::numLfos), r = rnd.nextInt (origin2::numRoutes);
            o.setShape (l, shape);
            std::vector<std::pair<int, float>> values { { origin2::lfo (l, origin2::lfoShape), (float) origin2::drawn }, { origin2::lfo (l, origin2::lfoTrigger), (float) rnd.nextInt (3) }, { origin2::lfo (l, origin2::lfoSmooth), 100.0f * rnd.nextFloat() }, { origin2::lfo (l, origin2::lfoDelay), rnd.nextBool() ? 0.0f : 500.0f * rnd.nextFloat() }, { origin2::lfo (l, origin2::lfoRise), rnd.nextBool() ? 0.0f : 900.0f * rnd.nextFloat() },
                                                        { origin2::seqLength, (float) (1 + rnd.nextInt (16)) }, { origin2::seqBeats, (float) rnd.nextInt (20) }, { origin2::seqTrigger, (float) rnd.nextInt (2) },
                                                        { origin2::route (r, origin2::routeSource), (float) (rnd.nextBool() ? (int) origin2::fromSeq : (int) origin2::fromFollower) }, { origin2::route (r, origin2::routeDest), (float) rnd.nextInt (origin2::numDests) },
                                                        { origin2::route (r, origin2::routeAmount), 200.0f * rnd.nextFloat() - 100.0f }, { origin2::route (r, origin2::routeCurve), 200.0f * rnd.nextFloat() - 100.0f }, { origin2::route (r, origin2::routeVia), (float) rnd.nextInt (origin2::numSources) } };
            for (int i = 0; i < origin2::numSteps; ++i) values.push_back ({ origin2::seqStep0 + i, 200.0f * rnd.nextFloat() - 100.0f });
            o.setMany (values, "ORIGIN");
        }
        else if (what == 17)
        {
            // Efectos de la biblioteca (y el VST3 de prueba, si lo hay): meterlos, cambiarlos, quitarlos, moverlos, tocarlos y modularlos
            const int i = rnd.nextInt (origin2::numInserts), change = rnd.nextInt (8);
            auto* inside = o.getInsert (i);
            const auto params = inside != nullptr ? inside->getAutomatableParameters() : juce::Array<te::AutomatableParameter*>();
            // «Crash» hace caer al plugin de prueba a propósito: eso lo mira la autoprueba, en Windows
            const auto any = [&]() -> te::AutomatableParameter* { auto* p = params.isEmpty() ? nullptr : params[rnd.nextInt (params.size())]; return p != nullptr && p->getParameterName() != "Crash" ? p : nullptr; };
            if (inside == nullptr || change < 2)
            {
                const int instead = inside != nullptr && rnd.nextBool() ? i : -1;
                const auto& types = fx::getEffectTypes();
                if (tester.name.isNotEmpty() && rnd.nextInt (4) == 0) o.addInsert (tester, text, instead);
                else o.addInsert (types[(size_t) rnd.nextInt ((int) types.size())].xmlType, text, instead);
            }
            else if (change == 2) o.removeInsert (i);
            else if (change == 3) { for (int k = 0; k < 6; ++k) if (auto* p = any()) p->setNormalisedParameter (rnd.nextFloat(), juce::sendNotificationSync); }
            else if (change == 4) { if (inside->windowState->isWindowShowing()) inside->windowState->closeWindowExplicitly(); else inside->showWindowExplicitly(); }
            else if (change < 7)
            {
                if (auto* p = any(); p != nullptr && origin2::Origin2::canModulate (*p))
                {
                    if (auto* um = o.getUndoManager()) um->beginNewTransaction ("ORIGIN");
                    const int dest = o.destFor (i, *p, true), r = rnd.nextInt (origin2::numRoutes);
                    if (dest != origin2::noDest) o.setMany ({ { origin2::route (r, origin2::routeOn), 1.0f }, { origin2::route (r, origin2::routeSource), (float) (1 + rnd.nextInt (origin2::numSources - 1)) }, { origin2::route (r, origin2::routeDest), (float) dest }, { origin2::route (r, origin2::routeAmount), 200.0f * rnd.nextFloat() - 100.0f } }, "ORIGIN", false);
                }
            }
            else o.setMany ({ { origin2::fxp (origin2::insOn + i), (float) rnd.nextInt (2) }, { origin2::fxp (origin2::insMix + i), 100.0f * rnd.nextFloat() }, { origin2::fxp (origin2::fxLane + origin2::fxInsert + i), (float) rnd.nextInt (2) },
                              { origin2::fxp (origin2::fxSlot + rnd.nextInt (origin2::numFx)), (float) (origin2::fxInsert + i) } }, "ORIGIN");
        }
        else if (what == 10) o.setTextureId (rnd.nextInt (origin2::numOscs), origin2::Textures::id (rnd.nextInt (origin2::Textures::count())));
        else if (what == 11)
        {
            AudioPiece piece;
            piece.name = "Estres " + juce::String (rnd.nextInt (6));
            piece.sampleRate = rnd.nextBool() ? 48000.0 : 44100.0;
            const float turn = 0.01f + 0.1f * rnd.nextFloat();
            for (int i = 2000 + rnd.nextInt (90000), k = 0; k < i; ++k) piece.left.push_back (0.4f * std::sin (turn * (float) k) + 0.1f * rnd.nextFloat());
            const int which = rnd.nextInt (origin2::numOscs);
            if (o.setSample (which, piece, text)) o.setMany ({ { origin2::osc (which, origin2::oscEngine), (float) origin2::granular }, { origin2::osc (which, origin2::oscOn), 1.0f } }, "ORIGIN");
        }
        else if (o.windowState->isWindowShowing()) o.windowState->closeWindowExplicitly();
        else o.showWindowExplicitly();
    }
    else if (op == "grillo" && t != nullptr && AudioEngine::getInstrumentOf (*t) != nullptr)
    {
        juce::Array<te::AudioTrack*> grillos;

        for (auto* tr : audio.getTracks())
            if (dynamic_cast<grillo::Grillo*> (AudioEngine::getInstrumentOf (*tr)) != nullptr)
                grillos.add (tr);

        if (! grillos.isEmpty() && (grillos.size() > 5 || rnd.nextInt (6) != 0))
            t = grillos[rnd.nextInt (grillos.size())];

        if (auto* g = dynamic_cast<grillo::Grillo*> (AudioEngine::getInstrumentOf (*t)))
        {
            changeGrillo (*g);
        }
        else
        {
            note (txt ("grillo (poner): ") + t->getName());
            audio.setNativeInstrument (*t, grillo::Grillo::xmlTypeName);
        }
    }
    else if ((op == "kickopotamus" || op == "suricaja") && t != nullptr && AudioEngine::getInstrumentOf (*t) != nullptr)
    {
        // Cambiar el bombo (o la caja) mientras suena: se calcula en segundo plano y el audio cambia de golpe sin esperar.
        // Si ya hay pistas con ese instrumento, casi siempre se toca una de ellas
        const bool caja = op == "suricaja";
        auto ofThisKind = [caja] (te::AudioTrack& tr)
        {
            auto* k = dynamic_cast<kick::Kickopotamus*> (AudioEngine::getInstrumentOf (tr));
            return k != nullptr && k->isCaja() == caja ? k : nullptr;
        };

        juce::Array<te::AudioTrack*> kicks;

        for (auto* tr : audio.getTracks())
            if (ofThisKind (*tr) != nullptr)
                kicks.add (tr);

        if (! kicks.isEmpty() && rnd.nextInt (5) != 0)
            t = kicks[rnd.nextInt (kicks.size())];

        auto* k = ofThisKind (*t);

        if (k == nullptr)
        {
            note (op + txt (" (poner): ") + t->getName());
            audio.setNativeInstrument (*t, caja ? kick::Suricaja::xmlTypeName : kick::Kickopotamus::xmlTypeName);
        }
        else
        {
            const int what = rnd.nextInt (caja ? 8 : 5);
            const int presets = (int) k->presets().presets.size();
            note (op + ": " + juce::StringArray { "preset", "teclado", "golpe", "bucle", "editar", "cortar", "redoble", "ritmo" }[what] + ": " + t->getName());

            switch (what)
            {
                case 0:  if (presets > 0) k->loadPreset (rnd.nextInt (presets)); break;
                case 1:  k->setFollowNotes (! k->followsNotes()); break;
                case 2:  k->auditionHit (rnd.nextInt (13) - 6, rnd.nextFloat()); break;
                case 3:  k->setPreviewLoop (! k->isPreviewLooping(), rnd.nextBool()); break;
                case 5:  k->setCutNotes (! k->cutsNotes()); break;
                case 6:  k->auditionRoll(); break;
                case 7:  k->setPreviewPattern (! k->isPreviewLooping(), (uint32_t) rnd.nextInt (65536), (uint32_t) rnd.nextInt (65536),
                                               rnd.nextBool(), rnd.nextBool(), rnd.nextFloat()); break;
                default:
                {
                    // Como un mando de la ventana de Bombo: otro volumen para la primera capa
                    auto json = k->getKickJson();
                    const int at = json.indexOf ("\"vol\":");

                    if (at >= 0)
                    {
                        const int end = json.indexOfAnyOf (",}", at + 6);

                        if (end > at)
                            json = json.substring (0, at + 6) + juce::String (-(rnd.nextFloat() * 12.0f), 2) + json.substring (end);
                    }

                    k->setKickJson (json, -1, false);
                    break;
                }
            }
        }
    }
    else if (op == "percu" && t != nullptr && AudioEngine::getInstrumentOf (*t) != nullptr)
    {
        // Lo mismo con un kit de Percuspín: cambian los sonidos, la mezcla y los ritmos mientras suena
        juce::Array<te::AudioTrack*> kits;

        for (auto* tr : audio.getTracks())
            if (dynamic_cast<percu::Percuspin*> (AudioEngine::getInstrumentOf (*tr)) != nullptr)
                kits.add (tr);

        if (! kits.isEmpty() && (kits.size() > 3 || rnd.nextInt (6) != 0))
            t = kits[rnd.nextInt (kits.size())];

        if (auto* k = dynamic_cast<percu::Percuspin*> (AudioEngine::getInstrumentOf (*t)))
        {
            const int what = rnd.nextInt (8), pad = rnd.nextInt (percu::numPads);
            note (op + ": " + juce::StringArray { "kit", "sonido", "mezcla", "golpe", "nota", "redoble", "bucle", "escucha" }[what] + ": " + t->getName());

            // Un valor nuevo para un mando del pad (fuera del sonido) o, con vol, de su primera capa
            const auto change = [&] (bool sound, const std::string& key, const juce::String& value)
            {
                auto text = k->getKitJson().toStdString();
                const auto snd = percu::findSound (text, pad);
                const auto at = text.find ("\"" + key + "\":", sound ? snd.first : snd.first + snd.second);

                if (snd.second > 0 && at != std::string::npos)
                {
                    const auto from = at + key.size() + 3, end = text.find_first_of (",}", from);
                    k->setKitJson (juce::String::fromUTF8 ((text.substr (0, from) + value.toStdString() + text.substr (end)).c_str()), -1, false);
                }
            };

            switch (what)
            {
                case 0:   k->loadPreset (rnd.nextInt ((int) percu::kits().presets.size())); break;
                case 1:   change (true, "vol", juce::String (-(rnd.nextFloat() * 12.0f), 2)); break;
                case 2:   { const int m = rnd.nextInt (6);
                            change (false, juce::StringArray { "vol", "pan", "mute", "solo", "grp", "tune" }[m].toStdString(),
                                    m == 0 ? juce::String (-(rnd.nextFloat() * 20.0f), 2) : m == 1 ? juce::String (rnd.nextFloat() * 2.0f - 1.0f, 2)
                                      : m < 4 ? juce::String (rnd.nextBool() ? "true" : "false") : juce::String (rnd.nextInt (5))); break; }
                case 3:   k->auditionHit (pad, rnd.nextFloat()); break;
                case 4:   k->auditionNote (pad, rnd.nextInt (25) - 12, rnd.nextFloat()); break;
                case 5:   k->auditionRoll (pad); break;
                case 6:   k->setPreviewLoop (rnd.nextInt (3) != 0, (uint32_t) rnd.nextInt (65536), (uint32_t) rnd.nextInt (65536), rnd.nextBool(), rnd.nextBool(), rnd.nextFloat()); break;
                default:  k->setPreviewMonitor (rnd.nextInt (4), rnd.nextFloat()); break;
            }
        }
        else
        {
            note (op + txt (" (poner): ") + t->getName());
            audio.setNativeInstrument (*t, percu::Percuspin::xmlTypeName);
        }
    }
    else if (op == "granite")
    {
        juce::Array<granite::Granite*> all;
        for (auto* tr : audio.getTracks())
            if (auto* g = dynamic_cast<granite::Granite*> (AudioEngine::getInstrumentOf (*tr))) all.add (g);

        if (all.isEmpty())
        {
            if (t == nullptr || AudioEngine::getInstrumentOf (*t) == nullptr) return;
            note (op + " (poner): " + t->getName());
            audio.setNativeInstrument (*t, granite::Granite::xmlTypeName);
            return;
        }

        auto& g = *all[rnd.nextInt (all.size())];
        const int what = rnd.nextInt (6);
        note (op + ": " + juce::StringArray { "mandos", "fuente", "capturar", "guardar", "cancelar", "modo" }[what]);
        juce::String error;

        if (what == 0)
            for (int i = 0; i < 8; ++i) g.getParam (rnd.nextInt (granite::numParams)).setNormalisedParameter (rnd.nextFloat(), juce::sendNotificationSync);
        else if (what == 1)
        {
            auto* source = randomTrack();
            const bool own = rnd.nextInt (3) == 0;
            g.setOwnOutput (own);
            audio.setEffectSidechain (g, ! own && source != nullptr && source != g.getOwnerTrack() ? source->itemID : te::EditItemID());
        }
        else if (what == 2) { g.setCaptureSeconds (1 + rnd.nextInt (8)); g.capture (error); }
        else if (what == 3) g.saveCapture (error);
        else if (what == 4) g.cancelCapture();
        else                g.getParam (granite::grainMode).setParameter ((float) rnd.nextInt (3), juce::sendNotificationSync);
    }
    else if (op == "arrastrar audio")
    {
        // Un clip de audio soltado en un Kickopotamus, una Suricaja, un Percuspín o un Grillo, como con el ratón
        juce::Array<te::Plugin*> targets;

        for (auto* tr : audio.getTracks())
            if (auto* p = AudioEngine::getInstrumentOf (*tr); audiodrop::canTakeAudio (p))
                targets.add (p);

        auto* c = randomClip();

        if (! targets.isEmpty() && clipaudio::canRead (c))
        {
            const te::Plugin::Ptr p (targets[rnd.nextInt (targets.size())]);
            note (op + ": " + c->getName() + " -> " + p->getName());
            AudioPiece piece;
            juce::String error;

            if (clipaudio::readClip (*c, piece, juce::jmin (8.0, audiodrop::getMaxSeconds (*p) > 0 ? audiodrop::getMaxSeconds (*p) : 8.0)))
                audiodrop::give (*p, piece, error);
        }
    }
    else if (op == "metrónomo")
    {
        note (op);
        audio.setMetronomeOn (! audio.isMetronomeOn());
    }
    else if (op == "seleccionar" && t != nullptr)
    {
        note (op + ": " + t->getName());
        audio.selectTrack (t);
    }
    else if (op == "grabar")
    {
        // Graba unos segundos en una pista de audio (con la tarjeta virtual entra silencio)
        for (auto* tr : audio.getTracks())
            if (AudioEngine::isAudioTrack (*tr) && ! AudioEngine::isBusTrack (*tr))
            {
                note (op + ": " + tr->getName());
                audio.clearAllArmed();
                audio.setTrackArmed (*tr, true);
                audio.selectTrack (tr);
                audio.toggleRecord();
                recordStopAt = now + 1.5 + rnd.nextDouble() * 2.5;
                break;
            }
    }
    else if (op == "rebotar" && t != nullptr && ! t->getClips().isEmpty() && numTracks < options.maxTracks)
    {
        note (op + ": " + t->getName());
        AudioEngine::BounceOptions bo;
        bo.newTrack = true;
        bo.tailSeconds = 0.5;
        audio.bounceInPlace (*t, {}, bo);
    }
    else if (op == "congelar" && t != nullptr && AudioEngine::canFreeze (*t) && ! audio.isRecording())
    {
        const bool freeze = ! AudioEngine::isFrozen (*t);
        note (op + (freeze ? ": " : txt (" (descongelar): ")) + t->getName());
        (void) audio.setFrozen (*t, freeze);   // si no se puede (pista vacía, sale a un bus...), lo dice y no pasa nada
    }
    else if (op == "ajuste del motor")
    {
        AudioEngine::EngineTuning tuning;
        tuning.threadStrategy = rnd.nextInt (6);
        tuning.cpus = rnd.nextBool() ? 0 : 1 + rnd.nextInt (juce::jmax (1, juce::SystemStats::getNumCpus()));
        note (op + juce::String::formatted (": estrategia %d, %d hilos", tuning.threadStrategy, tuning.cpus));
        audio.setEngineTuning (tuning, false);
    }
    else if (op == "proyecto nuevo")
    {
        note (op);
        audio.newProject();

        for (int i = 0; i < 4; ++i)
            if (auto* nt = (i % 2 == 0) ? audio.addInstrumentTrack() : audio.addAudioTrack())
            {
                if (i % 2 == 0)
                    addMidiClip (*nt);
                else
                    addAudioClips (*nt, 2);
            }

        audio.setCycleRange (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (32.0)));
        audio.setCycleOn (true);
        audio.getTransport().play (false);
    }
}

void StressTest::finish()
{
    stopTimer();

    if (audio.isRecording())
        audio.toggleRecord();

    audio.getTransport().stop (false, false);
    audio.setEngineTuning ({}, false);

    juce::String s;
    bool ok = true;
    s << txt ("\n== Resultado de la prueba de estrés ==\n");
    s << "Semilla " << seed << txt (" · ") << juce::String (nowSeconds() - startTime, 1) << txt (" s · ") << steps << " cambios\n";

    for (auto& [name, count] : counts)
        s << "  " << name << ": " << count << "\n";

    for (auto& p : problems)
    {
        ok = false;
        s << "FALLO: " << p << "\n";
    }

    if (driver != nullptr)
    {
        const auto st = driver->getStats (false);
        s << "Bloques de audio: " << (int) st.blocks << txt (" · bloques que tardaron más que su duración: ") << (int) st.overruns
          << txt (" · peor bloque: ") << juce::String (juce::roundToInt (st.maxLoad * 100.0)) << txt (" % · media: ") << juce::String (st.averageLoad() * 100.0, 1)
          << txt (" % · valores no válidos: ") << (int) st.badBlocks << txt (" · pico: ") << juce::String (st.peak, 2) << "\n";

        if (st.badBlocks > 0)
        {
            ok = false;
            s << txt ("FALLO: han salido valores no válidos (NaN o infinito)\n");
        }

        if (st.blocks == 0)
        {
            ok = false;
            s << txt ("FALLO: el motor no ha procesado ningún bloque\n");
        }

        if (! slowSteps.isEmpty())
        {
            s << txt ("Cambios durante los que hubo bloques lentos (posibles cortes):\n");

            for (auto& l : slowSteps)
                s << "  " << l << "\n";
        }
    }

    s << "Memoria: " << juce::String (juce::roundToInt (memoryStart)) << " MB al empezar, " << juce::String (juce::roundToInt (nativeProcessMemoryMB())) << " MB al acabar\n";
    s << "Pistas al acabar: " << audio.getTracks().size() << "\n";
    s << (ok ? txt ("== ESTRÉS BIEN == (STRESS OK)\n") : txt ("== ESTRÉS MAL == (STRESS FAILED)\n"));

    watchdog.reset();
    projectFile.deleteFile();

    if (onFinished)
        onFinished (ok, s);
}
}
