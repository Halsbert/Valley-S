#include "AudioEngine.h"
#include "ParameterCatalogue.h"
#include "Effects/Effects.h"
#include "Kick/Kickopotamus.h"
#include "Chameleon/Chameleon.h"
#include "Granite/Granite.h"
#include "Origin2/Origin2.h"
#include "GuestHost.h"
#include "Percu/Percuspin.h"
#include "Grillo/Grillo.h"
#include "Stretch/Transients.h"
#include "Comping.h"
#include "Fades.h"

namespace valley
{
/** Avisa de los mandos que se tocan en la ventana de un plugin externo. */
struct AudioEngine::GestureWatcher  : public te::AutomatableParameter::Listener
{
    explicit GestureWatcher (AudioEngine& o) : owner (o) {}

    void curveHasChanged (te::AutomatableParameter&) override {}

    void parameterChangeGestureBegin (te::AutomatableParameter& p) override
    {
        if (owner.ownGesture)
            return;

        owner.lastTouched = &p;

        if (auto* t = owner.getTrackOf (p))
            if (t->automationMode.get() != te::AutomationMode::touch)
                t->automationMode.setValue (te::AutomationMode::touch, nullptr);

        if (owner.onParameterTouched)
            owner.onParameterTouched (p);
    }

    AudioEngine& owner;
    std::set<te::AutomatableParameter*> watched;
};


namespace
{
    const char* virtualKeyboardName = "Valley S Teclado";

    // Sonido inicial del sinte provisional (4OSC de Tracktion): una sierra suave con algo de reverb.
    const char* initPatch = R"(<PLUGIN type="4osc" presetName="Valley Init" filterType="1" filterFreq="96.0" filterResonance="12.0"
        filterAmount="0.25" filterDecay="0.6" filterSustain="40.0" ampAttack="0.005" ampDecay="0.4" ampSustain="70.0" ampRelease="0.35"
        ampVelocity="60.0" waveShape1="3" voices1="2" detune1="0.12" spread1="60.0" waveShape2="1" tune2="-12.0" level2="-10.0"
        reverbOn="1" reverbSize="0.55" reverbMix="0.14" masterLevel="-9.0"><MODMATRIX/></PLUGIN>)";

    bool isMidiInstance (te::InputDeviceInstance& i)
    {
        auto& d = i.getInputDevice();
        auto type = d.getDeviceType();

        // "All MIDI Ins" repite lo que llega por los teclados físicos: lo saltamos para no duplicar notas
        if (d.getDeviceID() == "all_midi_in")
            return false;

        return type == te::InputDevice::physicalMidiDevice || type == te::InputDevice::virtualMidiDevice;
    }
}

//==============================================================================
juce::MidiMessageSequence ClipHelpers::takeToSequence (te::MidiClip& clip, int takeIndex)
{
    juce::MidiMessageSequence seq;
    auto* list = clip.getTakeSequence (takeIndex);

    if (list == nullptr)
        return seq;

    auto& tempo = clip.edit.tempoSequence;
    auto contentStart = clip.getContentStartBeat();
    auto channel = juce::jmax (1, list->getMidiChannel().getChannelNumber());

    for (auto* n : list->getNotes())
    {
        auto start = tempo.toTime (contentStart + toDuration (n->getStartBeat())).inSeconds();
        auto end   = tempo.toTime (contentStart + toDuration (n->getEndBeat())).inSeconds();

        seq.addEvent (juce::MidiMessage::noteOn (channel, n->getNoteNumber(), (juce::uint8) n->getVelocity()), start);
        seq.addEvent (juce::MidiMessage::noteOff (channel, n->getNoteNumber()), end);
    }

    seq.updateMatchedPairs();
    return seq;
}

//==============================================================================
namespace ClipHelpers
{
    // Equivalencias con los modos de Ableton (aproximadas: los algoritmos de Ableton son suyos)
    //  Beats, Tones, Texture y Complex Pro -> motores propios (Engine/Stretch)
    //  Complex  -> Signalsmith Stretch (mezclas completas, polifonía)
    //  Re-Pitch -> el tono sigue a la velocidad, como un vinilo (se calcula según el tempo)

    WarpMode getWarpMode (te::AudioClipBase& c)
    {
        auto stored = (int) c.state.getProperty ("valleyWarpMode", -1);

        if (stored >= 0 && stored <= (int) WarpMode::complexPro)
            return (WarpMode) stored;

        switch ((int) c.getTimeStretchMode())
        {
            case valley::stretch::modeBeats:        return WarpMode::beats;
            case valley::stretch::modeTexture:      return WarpMode::texture;
            case valley::stretch::modeComplexPro:   return WarpMode::complexPro;
            case valley::stretch::modeTones:
            case te::TimeStretcher::soundtouchNormal:
            case te::TimeStretcher::soundtouchBetter:  return WarpMode::tones;
            default:                                    return WarpMode::complex;
        }
    }

    valley::stretch::Params getStretchParams (te::AudioClipBase& c)
    {
        auto p = valley::stretch::Params::fromString (c.elastiqueProOptions.get().custom.toStdString());

        switch (getWarpMode (c))
        {
            case WarpMode::beats:       p.mode = valley::stretch::modeBeats; break;
            case WarpMode::texture:     p.mode = valley::stretch::modeTexture; break;
            case WarpMode::tones:       p.mode = valley::stretch::modeTones; break;
            default:                    p.mode = valley::stretch::modeComplexPro; break;
        }

        return p;
    }

    namespace
    {
        const juce::Identifier takesID ("VALLEYTAKES"), takeID ("TAKE"), currentTakeID ("valleyTake");

        juce::ValueTree audioTakes (te::Clip& c)   { return c.state.getChildWithName (takesID); }
    }

    // MIDI: la toma oculta donde suena el comp no cuenta como toma
    te::MidiList* getMidiTake (te::MidiClip& mc, int i)
    {
        const int hidden = comp::getMidiCompList (mc);

        if (i < 0)
            return nullptr;

        return mc.getTakeSequence (hidden >= 0 && i >= hidden ? i + 1 : i);
    }

    int getNumTakes (te::Clip& c)
    {
        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            if (! mc->hasAnyTakes())
                return 0;

            const int n = mc->getNumTakes (true) - (comp::getMidiCompList (*mc) >= 0 ? 1 : 0);
            return n > 1 || comp::getNumComps (c) > 0 ? n : 0;
        }

        const int n = audioTakes (c).getNumChildren();
        return n > 1 || (n == 1 && comp::getNumComps (c) > 0) ? n : 0;
    }

    int getCurrentTake (te::Clip& c)
    {
        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            const int raw = mc->getCurrentTake(), hidden = comp::getMidiCompList (*mc);

            if (hidden < 0)
                return raw;

            if (raw == hidden)
                return juce::jlimit (0, juce::jmax (0, getNumTakes (c) - 1), (int) c.state.getProperty (currentTakeID, 0));

            return raw > hidden ? raw - 1 : raw;
        }

        return juce::jlimit (0, juce::jmax (0, audioTakes (c).getNumChildren() - 1), (int) c.state.getProperty (currentTakeID, 0));
    }

    juce::String getTakeName (te::Clip& c, int i)
    {
        auto t = audioTakes (c).getChild (i);
        return txt ("Take ") + juce::String (i + 1)
             + (t.isValid() ? txt ("  ·  ") + juce::File (t.getProperty ("file").toString()).getFileNameWithoutExtension() : juce::String());
    }

    void setCurrentTake (te::Clip& c, int i)
    {
        comp::deactivate (c);

        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            const int hidden = comp::getMidiCompList (*mc);
            c.state.setProperty (currentTakeID, i, &c.edit.getUndoManager());
            mc->setCurrentTake (hidden >= 0 && i >= hidden ? i + 1 : i);
            return;
        }

        auto takes = audioTakes (c);
        auto t = takes.getChild (i);
        auto* wc = dynamic_cast<te::WaveAudioClip*> (&c);

        if (! t.isValid() || wc == nullptr)
            return;

        auto* um = &c.edit.getUndoManager();
        c.state.setProperty (currentTakeID, i, um);
        wc->getSourceFileReference().setToFile (juce::File (t.getProperty ("file").toString()),
                                           te::SourceFileReference::PathStyle::alwaysAbsolute, false);

        // Cada toma lleva su sitio (las pasadas pueden empezar y acabar en momentos distintos)
        const auto start = te::TimePosition::fromSeconds ((double) t.getProperty ("start", c.getPosition().getStart().inSeconds()));
        const auto length = te::TimeDuration::fromSeconds ((double) t.getProperty ("length", c.getPosition().getLength().inSeconds()));
        c.setPosition ({ { start, start + length }, te::TimeDuration() });
    }

    void addAudioTake (te::WaveAudioClip& c, const juce::File& f, te::TimeRange range, bool makeCurrent)
    {
        auto* um = &c.edit.getUndoManager();
        auto takes = c.state.getOrCreateChildWithName (takesID, um);
        juce::ValueTree t (takeID);
        t.setProperty ("file", f.getFullPathName(), nullptr);
        t.setProperty ("start", range.getStart().inSeconds(), nullptr);
        t.setProperty ("length", range.getLength().inSeconds(), nullptr);
        takes.addChild (t, -1, um);

        if (makeCurrent)
            setCurrentTake (c, takes.getNumChildren() - 1);
    }

    void keepOnlyCurrentTake (te::Clip& c)
    {
        // Si suena un comp, se queda el comp (aplanar)
        if (comp::getActiveComp (c) >= 0)
            comp::realise (c);

        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            mc->clearTakes();
            comp::removeAll (c);
            c.state.removeProperty (currentTakeID, &c.edit.getUndoManager());
            return;
        }

        comp::removeAll (c);
        c.state.removeChild (audioTakes (c), &c.edit.getUndoManager());
        c.state.removeProperty (currentTakeID, &c.edit.getUndoManager());
    }

    bool supportsAudioGroove (te::AudioClipBase& c)
    {
        const auto m = getWarpMode (c);
        return c.getAutoTempo() && (m == WarpMode::beats || m == WarpMode::texture || m == WarpMode::tones || m == WarpMode::complexPro);
    }

    juce::String getAudioGroove (te::AudioClipBase& c)
    {
        return juce::String::fromUTF8 (getStretchParams (c).groove.c_str());
    }

    double getAudioGrooveAmount (te::AudioClipBase& c)
    {
        return getStretchParams (c).grooveAmount;
    }

    void setAudioGroove (te::AudioClipBase& c, const juce::String& name, double amount)
    {
        auto p = getStretchParams (c);
        p.groove = name.toStdString();
        p.grooveAmount = juce::jlimit (0.0, 100.0, amount);
        setStretchParams (c, p);
    }

    double getEnvelopeLoopBeats (te::AudioClipBase& c)
    {
        return (double) c.state.getProperty ("valleyEnvLoopBeats", 0.0);
    }

    void setEnvelopeLoopBeats (te::AudioClipBase& c, double beats)
    {
        c.state.setProperty ("valleyEnvLoopBeats", juce::jmax (0.0, beats), &c.edit.getUndoManager());
    }

    void applyEnvelopeLoop (te::AudioClipBase& c, te::AutomatableParameter& param, int editedPoint)
    {
        const double L = getEnvelopeLoopBeats (c);

        if (L <= 0.0)
            return;

        auto& curve = param.getCurve();
        auto& ts = c.edit.tempoSequence;
        auto* um = &c.edit.getUndoManager();
        const double bs = ts.toBeats (c.getPosition().getStart()).inBeats();
        const double be = ts.toBeats (c.getPosition().getEnd()).inBeats();
        auto timeAt = [&ts] (double beat) { return ts.toTime (te::BeatPosition::fromBeats (beat)); };
        auto beatOf = [&ts, &curve] (int i) { return ts.toBeats (curve.getPointTime (i)).inBeats(); };

        // Un punto editado en una repetición se lleva a su sitio dentro del patrón
        if (juce::isPositiveAndBelow (editedPoint, curve.getNumPoints()))
        {
            const double b = beatOf (editedPoint);

            if (b >= bs + L && b < be)
                curve.movePoint (editedPoint, timeAt (bs + std::fmod (b - bs, L)), curve.getPointValue (editedPoint),
                                 param.getValueRange(), false, um);
        }

        // El patrón son los puntos de los primeros L tiempos (sin el último 1,5 ms, donde va
        // el punto que cierra cada vuelta)
        const auto edge = timeAt (bs + L) - te::TimeDuration::fromSeconds (0.0015);
        struct Pt { double beat; float value, shape; };
        std::vector<Pt> pattern;

        for (int i = 0; i < curve.getNumPoints(); ++i)
        {
            const double b = beatOf (i);

            if (b >= bs - 1.0e-6 && curve.getPointTime (i) < edge)
                pattern.push_back ({ b, curve.getPointValue (i), curve.getPointCurve (i) });
        }

        const float def = param.getDefaultValue().value_or (param.getCurrentValue());
        const float startValue = curve.getValueAt (timeAt (bs), def);
        const float endValue = pattern.empty() ? startValue : pattern.back().value;   // tras el último punto, el valor se mantiene

        // Fuera las repeticiones anteriores y se vuelven a poner
        if (bs + L < be)
            curve.removePoints (te::TimeRange (edge, timeAt (be)), um);

        for (int k = 1; bs + k * L < be - 1.0e-6; ++k)
        {
            const double boundary = bs + k * L;
            curve.addPoint (timeAt (boundary) - te::TimeDuration::fromSeconds (0.001), endValue, 0.0f, um);
            curve.addPoint (timeAt (boundary), startValue, 0.0f, um);

            for (auto& pt : pattern)
            {
                const double nb = pt.beat - bs + boundary;

                if (nb > boundary + 1.0e-6 && nb < be - 1.0e-6)
                    curve.addPoint (timeAt (nb), pt.value, pt.shape, um);
            }
        }
    }

    void setStretchParams (te::AudioClipBase& c, const valley::stretch::Params& p)
    {
        auto options = c.elastiqueProOptions.get();
        const auto text = juce::String (p.toString());

        if (options.custom != text)
        {
            options.custom = text;
            c.elastiqueProOptions = options;   // cambia el «hash» del nodo: Tracktion lo rehace
        }
    }

    void setWarpMode (te::AudioClipBase& c, WarpMode m)
    {
        auto* um = &c.edit.getUndoManager();
        auto previous = getWarpMode (c);
        c.state.setProperty ("valleyWarpMode", (int) m, um);
        c.setAutoPitch (false);

        auto params = getStretchParams (c);

        switch (m)
        {
            case WarpMode::beats:
                params.mode = valley::stretch::modeBeats;
                c.setTimeStretchMode ((te::TimeStretcher::Mode) valley::stretch::modeBeats);
                break;
            case WarpMode::texture:
                params.mode = valley::stretch::modeTexture;
                c.setTimeStretchMode ((te::TimeStretcher::Mode) valley::stretch::modeTexture);
                break;
            case WarpMode::complexPro:
                params.mode = valley::stretch::modeComplexPro;
                c.setTimeStretchMode ((te::TimeStretcher::Mode) valley::stretch::modeComplexPro);
                break;
            case WarpMode::tones:
                params.mode = valley::stretch::modeTones;
                c.setTimeStretchMode ((te::TimeStretcher::Mode) valley::stretch::modeTones);
                break;
            case WarpMode::complex:  c.setTimeStretchMode (te::TimeStretcher::signalsmithCheaper); break;
            case WarpMode::repitch:  c.setTimeStretchMode (te::TimeStretcher::soundtouchBetter); break;
        }

        setStretchParams (c, params);

        // Al salir de Re-Pitch, se quita la transposición automática
        if (previous == WarpMode::repitch && m != WarpMode::repitch)
            c.setPitchChange (0.0f);

        updateRepitch (c);
    }

    void updateRepitch (te::AudioClipBase& c)
    {
        if (getWarpMode (c) != WarpMode::repitch || ! c.getAutoTempo())
            return;

        auto clipBpm = getClipBpm (c);

        if (clipBpm <= 0.0)
            return;

        auto editBpm = c.edit.tempoSequence.getBpmAt (c.getPosition().getStart());
        auto semitones = (float) (12.0 * std::log2 (editBpm / clipBpm));

        if (std::abs (c.getPitchChange() - semitones) > 0.001f)
            c.setPitchChange (semitones);
    }

    juce::String getWarpModeName (WarpMode m)
    {
        switch (m)
        {
            case WarpMode::beats:       return "Beats";
            case WarpMode::tones:       return "Tones";
            case WarpMode::texture:     return "Texture";
            case WarpMode::repitch:     return "Re-Pitch";
            case WarpMode::complex:     return "Complex";
            case WarpMode::complexPro:  return "Complex Pro";
        }

        return {};
    }

    double getClipBpm (te::AudioClipBase& c)
    {
        auto info = c.getAudioFile().getInfo();
        auto bpm = c.getLoopInfo().getBpm (info);
        return std::isfinite (bpm) && bpm > 0.0 ? bpm : 0.0;
    }

    void setClipBpm (te::AudioClipBase& c, double bpm)
    {
        if (bpm <= 0.0)
            return;

        // Se modifica el LoopInfo del propio clip (una copia no se guardaría en el proyecto)
        auto info = c.getAudioFile().getInfo();
        c.getLoopInfo().setBpm (bpm, info);

        // Como en Ableton: con warp, el clip pasa a durar lo que dura el audio a ese tempo
        if (c.getAutoTempo() && ! c.isLooping())
            fitClipLengthToAudio (c);
    }

    void fitClipLengthToAudio (te::AudioClipBase& c)
    {
        auto bpm = getClipBpm (c);

        if (bpm <= 0.0)
            return;

        auto beats = c.getSourceLength().inSeconds() * bpm / 60.0;
        auto& tempo = c.edit.tempoSequence;
        c.setEnd (tempo.toTime (c.getStartBeat() + te::BeatDuration::fromBeats (beats)), true);
    }

    void prepareAudioClip (te::AudioClipBase& c)
    {
        // Stretch en tiempo real: sin archivos intermedios («proxies»), así los cambios
        // de warp, tono o tempo se oyen al momento y la exportación no se queda esperando
        if (c.state.getProperty ("proxyAllowed", true))
            c.setUsesProxy (false);

        // Proyectos anteriores al Tones propio: pasa a sonar con él (y así «Grain Size» hace efecto)
        if (getWarpMode (c) == WarpMode::tones && (int) c.getTimeStretchMode() != valley::stretch::modeTones)
            setWarpMode (c, WarpMode::tones);
    }

    double editTimeToSourceTime (te::AudioClipBase& c, te::TimePosition t)
    {
        auto pos = c.getPosition();

        if (t < pos.getStart() || t >= pos.getEnd())
            return -1.0;

        auto& tempo = c.edit.tempoSequence;
        double warpSecs = 0.0;

        if (c.getAutoTempo())
        {
            auto bpm = getClipBpm (c);

            if (bpm <= 0.0)
                return -1.0;

            auto beats = (tempo.toBeats (t) - c.getStartBeat()).inBeats() + c.getOffsetInBeats().inBeats();

            if (c.isLooping())
            {
                auto ls = c.getLoopStartBeats().inBeats(), ll = c.getLoopLengthBeats().inBeats();

                if (ll > 0.0)
                    beats = ls + std::fmod (beats, ll);
            }

            warpSecs = beats * 60.0 / bpm;
        }
        else
        {
            warpSecs = (t - pos.getStart()).inSeconds() * c.getSpeedRatio() + pos.getOffset().inSeconds();

            if (c.isLooping())
            {
                auto ls = c.getLoopStart().inSeconds(), ll = c.getLoopLength().inSeconds();

                if (ll > 0.0)
                    warpSecs = ls + std::fmod (warpSecs - ls, ll);
            }
        }

        auto source = warpSecs;

        if (c.getWarpTime())
            source = c.getWarpTimeManager().warpTimeToSourceTime (te::TimePosition::fromSeconds (warpSecs)).inSeconds();

        auto length = c.getSourceLength().inSeconds();

        if (c.getIsReversed())
            source = length - source;

        return (source >= 0.0 && source <= length) ? source : -1.0;
    }

    //==============================================================================
    // «Tiempo warp»: segundos del audio antes de aplicar los marcadores de warp.
    // Es el eje horizontal del editor de clips de audio.

    static double editBpmAtClip (te::AudioClipBase& c)
    {
        return c.edit.tempoSequence.getBpmAt (c.getPosition().getStart());
    }

    double editTimeToWarpSeconds (te::AudioClipBase& c, te::TimePosition t)
    {
        auto& tempo = c.edit.tempoSequence;

        if (c.getAutoTempo())
        {
            auto bpm = getClipBpm (c);

            if (bpm <= 0.0)
                return 0.0;

            auto beats = (tempo.toBeats (t) - c.getStartBeat()).inBeats() + c.getOffsetInBeats().inBeats();
            return beats * 60.0 / bpm;
        }

        return (t - c.getPosition().getStart()).inSeconds() * c.getSpeedRatio() + c.getPosition().getOffset().inSeconds();
    }

    te::TimePosition warpSecondsToEditTime (te::AudioClipBase& c, double warpSecs)
    {
        auto& tempo = c.edit.tempoSequence;

        if (c.getAutoTempo())
        {
            auto bpm = getClipBpm (c);

            if (bpm <= 0.0)
                return c.getPosition().getStart();

            auto beats = warpSecs * bpm / 60.0 - c.getOffsetInBeats().inBeats();
            return tempo.toTime (c.getStartBeat() + te::BeatDuration::fromBeats (beats));
        }

        return c.getPosition().getStart()
                 + te::TimeDuration::fromSeconds ((warpSecs - c.getPosition().getOffset().inSeconds()) / juce::jmax (0.01, c.getSpeedRatio()));
    }

    double getStartWarpSeconds (te::AudioClipBase& c)
    {
        return editTimeToWarpSeconds (c, c.getPosition().getStart());
    }

    void setStartWarpSeconds (te::AudioClipBase& c, double warpSecs)
    {
        warpSecs = juce::jlimit (0.0, c.getSourceLength().inSeconds(), warpSecs);

        if (c.getAutoTempo())
        {
            auto bpm = getClipBpm (c);

            if (bpm > 0.0)
            {
                auto offsetBeats = warpSecs * bpm / 60.0;
                c.setOffset (te::TimeDuration::fromSeconds (offsetBeats * 60.0 / editBpmAtClip (c)));
            }
        }
        else
        {
            c.setOffset (te::TimeDuration::fromSeconds (warpSecs));
        }
    }

    double getEndWarpSeconds (te::AudioClipBase& c)
    {
        return editTimeToWarpSeconds (c, c.getPosition().getEnd());
    }

    void setEndWarpSeconds (te::AudioClipBase& c, double warpSecs)
    {
        auto start = getStartWarpSeconds (c);

        if (warpSecs <= start + 0.01)
            return;

        c.setEnd (warpSecondsToEditTime (c, warpSecs), true);
    }

    std::pair<double, double> getLoopWarpRange (te::AudioClipBase& c)
    {
        if (c.getAutoTempo())
        {
            auto bpm = getClipBpm (c);
            auto s = c.getLoopStartBeats().inBeats() * 60.0 / juce::jmax (1.0, bpm);
            return { s, s + c.getLoopLengthBeats().inBeats() * 60.0 / juce::jmax (1.0, bpm) };
        }

        return { c.getLoopStart().inSeconds(), c.getLoopStart().inSeconds() + c.getLoopLength().inSeconds() };
    }

    void setLoopWarpRange (te::AudioClipBase& c, double start, double end)
    {
        start = juce::jmax (0.0, start);

        if (end <= start + 0.01)
            return;

        if (c.getAutoTempo())
        {
            auto bpm = getClipBpm (c);

            if (bpm > 0.0)
                c.setLoopRangeBeats ({ te::BeatPosition::fromBeats (start * bpm / 60.0),
                                       te::BeatPosition::fromBeats (end * bpm / 60.0) });
        }
        else
        {
            c.setLoopRange ({ te::TimePosition::fromSeconds (start), te::TimePosition::fromSeconds (end) });
        }
    }

    bool makeLoop (te::Clip& c)
    {
        if (c.isLooping())
            return true;

        if (! c.canLoop())
            return false;

        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            const double offsetBeats = c.getStartBeat().inBeats() - c.getContentStartBeat().inBeats();
            const double lengthBeats = c.getLengthInBeats().inBeats();
            mc->setLoopRangeBeats ({ te::BeatPosition::fromBeats (juce::jmax (0.0, offsetBeats)), te::BeatDuration::fromBeats (lengthBeats) });
            mc->setOffset ({});
            return mc->isLooping();
        }

        if (auto* ac = dynamic_cast<te::AudioClipBase*> (&c))
        {
            const double a = getStartWarpSeconds (*ac), b = getEndWarpSeconds (*ac);
            setLoopWarpRange (*ac, a, b);
            ac->setOffset ({});
            return ac->isLooping();
        }

        return false;
    }

    void nudgeContent (te::AudioClipBase& c, double warpSecs)
    {
        setStartWarpSeconds (c, getStartWarpSeconds (c) + warpSecs);
    }

    void warpAsBarLoop (te::AudioClipBase& c, int bars)
    {
        auto len = c.getSourceLength().inSeconds();

        if (len <= 0.0 || bars <= 0)
            return;

        int bpb = 4;

        if (auto* ts = c.edit.tempoSequence.getTimeSig (0))
            bpb = juce::jmax (1, ts->numerator.get());

        c.getWarpTimeManager().removeAllMarkers();
        c.setWarpTime (false);
        c.setAutoTempo (true);
        setClipBpm (c, bars * bpb * 60.0 / len);
        fitClipLengthToAudio (c);
    }

    void warpStraightFrom (te::AudioClipBase& c, double warpSecs)
    {
        // Desde aquí, el audio va recto al BPM del clip: se quitan los marcadores posteriores
        auto& wtm = c.getWarpTimeManager();
        c.setWarpTime (true);

        for (int i = wtm.getMarkers().size(); --i >= 0;)
        {
            auto* m = wtm.getMarkers()[i];

            if (m->warpTime.inSeconds() > warpSecs + 1.0e-4 && i != wtm.getMarkers().size() - 1)
                wtm.removeMarker (i);
        }

        auto source = wtm.warpTimeToSourceTime (te::TimePosition::fromSeconds (warpSecs));
        wtm.insertMarker (te::WarpMarker (source, te::TimePosition::fromSeconds (warpSecs)));
    }

    void quantiseWarpMarkers (te::AudioClipBase& c)
    {
        auto bpm = getClipBpm (c);

        if (bpm <= 0.0)
            return;

        auto grid = 60.0 / bpm / 4.0;   // semicorcheas
        auto& wtm = c.getWarpTimeManager();

        for (int i = 0; i < wtm.getMarkers().size(); ++i)
        {
            auto w = wtm.getMarkers()[i]->warpTime.inSeconds();
            wtm.moveMarker (i, te::TimePosition::fromSeconds (std::round (w / grid) * grid));
        }
    }
}

//==============================================================================
void sendLiveMidi (AudioEngine& audio, const juce::MidiMessage& m)
{
    for (auto& d : audio.getEngine().getDeviceManager().getMidiInDevices())
        if (d != nullptr && d->getName() == virtualKeyboardName)
        {
            d->handleIncomingMidiMessage (m, d->getMPESourceID());
            return;
        }
}

/** Pasa las notas del teclado en pantalla al dispositivo MIDI virtual de Valley S. */
class AudioEngine::KeyboardForwarder  : private juce::MidiKeyboardState::Listener
{
public:
    KeyboardForwarder (AudioEngine& o) : owner (o)    { owner.keyboardState.addListener (this); }
    ~KeyboardForwarder() override                     { owner.keyboardState.removeListener (this); }

private:
    AudioEngine& owner;

    void send (const juce::MidiMessage& m)      { sendLiveMidi (owner, m); }

    void handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity) override
    {
        send (juce::MidiMessage::noteOn (channel, note, velocity));
    }

    void handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity) override
    {
        send (juce::MidiMessage::noteOff (channel, note, velocity));
    }
};

//==============================================================================
/** Piloto de MIDI: Tracktion avisa (sin prisa, en el hilo de la interfaz) cuando suenan notas. */
struct AudioEngine::MidiActivity  : public te::PhysicalMidiInputDevice::Listener
{
    ~MidiActivity() override
    {
        for (auto& w : watched)
            if (auto d = w.lock())
                if (auto* p = dynamic_cast<te::PhysicalMidiInputDevice*> (d.get()))
                    p->removeListener (this);
    }

    /** Escucha los teclados que aún no escuchaba (los enchufados después incluidos). */
    void watch (te::DeviceManager& dm)
    {
        for (auto& d : dm.getMidiInDevices())
        {
            auto* p = dynamic_cast<te::PhysicalMidiInputDevice*> (d.get());

            if (p == nullptr)
                continue;

            bool known = false;

            for (auto& w : watched)
                if (w.lock() == d)
                    known = true;

            if (! known)
            {
                p->addListener (this);
                watched.push_back (d);
            }
        }

        watched.erase (std::remove_if (watched.begin(), watched.end(), [] (auto& w) { return w.expired(); }), watched.end());
    }

    // Llega desde el hilo MIDI: solo se apunta la hora
    void handleIncomingMidiMessage (const juce::MidiMessage& m) override
    {
        if (m.isNoteOnOrOff() || m.isController() || m.isPitchWheel())
            last.store (juce::Time::getMillisecondCounter());
    }

    std::vector<std::weak_ptr<te::MidiInputDevice>> watched;
    std::atomic<juce::uint32> last { 0 };
};

juce::Array<AudioEngine::MidiInputInfo> AudioEngine::getMidiInputs()
{
    juce::Array<MidiInputInfo> list;

    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (d == nullptr || d->getDeviceID() == "all_midi_in" || d->getName() == virtualKeyboardName)
            continue;

        list.add ({ d->getName(), ! disabledMidiInputs.contains (d->getName()) });
    }

    return list;
}

void AudioEngine::setMidiInputEnabled (const juce::String& name, bool enabled)
{
    if (enabled)
        disabledMidiInputs.removeString (name);
    else
        disabledMidiInputs.addIfNotAlreadyThere (name);

    settingsFile->setValue ("midiDisabled", disabledMidiInputs.joinIntoString ("\n"));
    settingsFile->saveIfNeeded();
    connectMidiInputs();
}

juce::uint32 AudioEngine::getMsSinceMidiActivity() const
{
    if (midiActivity == nullptr || midiActivity->last.load() == 0)
        return 0xffffffff;

    return juce::Time::getMillisecondCounter() - midiActivity->last.load();
}

//==============================================================================
/** Detecta cada cambio del proyecto (todo cambio pasa por el UndoManager). */
struct AudioEngine::UndoWatcher  : public juce::ChangeListener
{
    UndoWatcher (AudioEngine& o, juce::UndoManager& u) : owner (o), um (u)   { um.addChangeListener (this); }
    ~UndoWatcher() override                                                  { um.removeChangeListener (this); }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (owner.firstUnsavedChange == 0)
            owner.firstUnsavedChange = juce::jmax ((juce::uint32) 1, juce::Time::getMillisecondCounter());
    }

    AudioEngine& owner;
    juce::UndoManager& um;
};

//==============================================================================
AudioEngine::AudioEngine()
{
    // Memoria de los nodos compartida y en un bloque: experimental (no mejoraba en las pruebas y es sospechosa
    // de un cierre en Windows). Desactivada salvo con VALLEY_ENGINE_POOLED=1, para comparar con --benchmark.
    {
        const bool pooled = juce::SystemStats::getEnvironmentVariable ("VALLEY_ENGINE_POOLED", {}) == "1";
        te::EditPlaybackContext::enablePooledMemory (pooled);
        te::EditPlaybackContext::enableNodeMemorySharing (pooled);
        te::EditPlaybackContext::enableAudioWorkgroup (pooled);

    }

    auto& dm = engine.getDeviceManager();

    loadSettings();

    // Ajuste del motor guardado por el autoajuste (la variable VALLEY_THREAD_STRATEGY manda, para comparar)
    {
        EngineTuning t;
        t.threadStrategy = settingsFile->getIntValue ("engineThreadStrategy", -1);
        t.cpus = settingsFile->getIntValue ("engineCpus", 0);
        const auto strategy = juce::SystemStats::getEnvironmentVariable ("VALLEY_THREAD_STRATEGY", {});

        if (strategy.isNotEmpty())
            t.threadStrategy = strategy.getIntValue();

        setEngineTuning (t, false);
    }

    // Plugins externos: si uno falla al procesar, se desactiva y Valley S. sigue (Windows)
    if (nativeCanGuard())
        te::ExternalPlugin::valleyGuard = nativeGuardedCall;

    // Efectos e instrumentos propios de Valley S.
    fx::registerEffects (engine);
    kick::registerKickopotamus (engine);
    percu::registerPercuspin (engine);
    granite::registerGranite (engine);
    origin2::registerOrigin2 (engine, *this);
    chameleon::registerChameleon (engine, *this);
    grillo::registerGrillo (engine);
    midiActivity = std::make_unique<MidiActivity>();
    gestureWatcher = std::make_unique<GestureWatcher> (*this);

    // Los mandos que se mueven en la ventana de Grillo y compañía
    ParameterCatalogue::onGesture = [this] (te::AutomatableParameter& p, ParameterCatalogue::Gesture g)
    {
        switch (g)
        {
            case ParameterCatalogue::Gesture::begin:  beginParameterGesture (p); break;
            case ParameterCatalogue::Gesture::end:    endParameterGesture (p); break;

            case ParameterCatalogue::Gesture::show:
                if (! automationMode) setAutomationMode (true);
                lastTouched = &p;
                if (onParameterTouched) onParameterTouched (p);
                break;
        }
    };

    // Las plantillas de swing de Tracktion vienen desactivadas: las activamos
    engine.getGrooveTemplateManager().useParameterizedGrooves (true);

    // El análisis de golpes (Beats, Complex Pro) abre los archivos con los formatos de Tracktion
    valley::stretch::TransientCache::getInstance().setReaderFactory ([this] (const juce::File& f)
    {
        return std::unique_ptr<juce::AudioFormatReader> (engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f));
    });

    // ¿Se cerró mal la última vez?
    getAutosaveFolder().createDirectory();
    crashedLastTime = getSessionLockFile().existsAsFile() && ! getAutosaveCopies().isEmpty();
    getSessionLockFile().replaceWithText (juce::Time::getCurrentTime().toString (true, true));

    // Si el sistema no ha podido abrir la salida por defecto, buscamos una que funcione.
    refreshAudioReport();

    if (! audioReport.ok)
        repairAudio();

    // Dispositivo MIDI virtual para tocar con el teclado del ordenador (si ya existe, no pasa nada).
    [[maybe_unused]] auto r = dm.createVirtualMidiDevice (virtualKeyboardName);

    keyboardForwarder = std::make_unique<KeyboardForwarder> (*this);

    newProject();
    startTimer (100);
}

AudioEngine::~AudioEngine()
{
    stopTimer();
    ParameterCatalogue::onGesture = nullptr;
    valley::stretch::TransientCache::getInstance().stopAll();   // los análisis usan nuestro motor
    saveSettings();
    undoWatcher.reset();
    getSessionLockFile().deleteFile();   // cierre normal: no hubo cuelgue
    keyboardForwarder.reset();

    if (edit != nullptr)
        edit->getTransport().stop (false, true);

    detachMasterLevels (true);
    playbackWatcher.reset();
    freezeWatcher.reset();
    edit.reset();
    engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
}

//==============================================================================
void AudioEngine::loadSettings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = appFolderName();
    o.filenameSuffix = ".settings";
    o.folderName = appFolderName();
    o.osxLibrarySubFolder = "Application Support";
    settingsFile = std::make_unique<juce::PropertiesFile> (o);

    recordSettings.mode     = (RecordMode) settingsFile->getIntValue ("recordMode", (int) RecordMode::takes);
    recordSettings.countIn  = settingsFile->getBoolValue ("countIn", true);
    recordSettings.quantise = settingsFile->getValue ("recordQuantise", "(none)");
    recordSettings.audioInput = settingsFile->getValue ("recordAudioInput", {});
    disabledMidiInputs = juce::StringArray::fromLines (settingsFile->getValue ("midiDisabled", {}));
    disabledMidiInputs.removeEmptyStrings();
    recordSettings.monitorInput = settingsFile->getBoolValue ("recordMonitor", false);

    recentFiles.setMaxNumberOfItems (10);
    recentFiles.restoreFromString (settingsFile->getValue ("recentProjects"));
}

void AudioEngine::saveSettings()
{
    if (settingsFile == nullptr)
        return;

    settingsFile->setValue ("recordMode", (int) recordSettings.mode);
    settingsFile->setValue ("countIn", recordSettings.countIn);
    settingsFile->setValue ("recordQuantise", recordSettings.quantise);
    settingsFile->setValue ("recordAudioInput", recordSettings.audioInput);
    settingsFile->setValue ("recordMonitor", recordSettings.monitorInput);
    settingsFile->setValue ("recentProjects", recentFiles.toString());
    settingsFile->saveIfNeeded();
}

//==============================================================================
juce::File AudioEngine::getProjectsFolder() const
{
    auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                .getChildFile (appFolderName()).getChildFile ("Proyectos");
    f.createDirectory();
    return f;
}

juce::File AudioEngine::createUntitledFile() const
{
    auto dir = engine.getTemporaryFileManager().getTempDirectory();
    dir.createDirectory();
    return dir.getNonexistentChildFile ("Untitled", projectExtension, false);
}

juce::String AudioEngine::getProjectName() const
{
    if (edit == nullptr || untitled)
        return txt ("Untitled");

    return edit->editFileRetriever().getFileNameWithoutExtension();
}

bool AudioEngine::hasUnsavedChanges() const
{
    return edit != nullptr && edit->hasChangedSinceSaved();
}

void AudioEngine::newProject()
{
    auto file = createUntitledFile();
    auto id = te::ProjectItemID::createNewID (te::ProjectID{});

    // Sin «proxies» (archivos estirados de antemano): el warp suena siempre en tiempo real.
    // Con proxies, un clip grabado, copiado o duplicado con Beats, Texture o Complex Pro se
    // quedaba sin sonido y Tracktion se ponía a renderizarlo sin fin (el ordenador se colgaba).
    setEdit (te::Edit::createEdit (te::Edit::Options { engine, te::loadEditFromFile (engine, {}, id), id,
                                                       editRole, nullptr, te::Edit::getDefaultNumUndoLevels(),
                                                       [file] { return file; }, {} }), true);
}

bool AudioEngine::openProject (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    auto loaded = te::loadEditFromFile (engine, file, editRole);

    if (loaded == nullptr)
        return false;

    setEdit (std::move (loaded), false);
    addToRecent (file);
    return true;
}

juce::StringArray AudioEngine::getTracksWithRemovedInstrument() const
{
    juce::StringArray names;
    if (edit == nullptr) return names;
    for (auto* t : te::getAudioTracks (*edit))
        for (const auto& child : t->state)
            if (child.hasType (te::IDs::PLUGIN) && child[te::IDs::type].toString() == "valleyOrigin") names.addIfNotAlreadyThere (t->getName());
    return names;
}

bool AudioEngine::saveProject (std::function<void (bool)> onDone)
{
    if (edit == nullptr || untitled)
        return false;

    if (edit->editFileRetriever)
    {
        grillo::Grillo::saveSamplesWith (*edit, edit->editFileRetriever());
        kick::Kickopotamus::saveSamplesWith (*edit, edit->editFileRetriever());
    }

    te::EditFileOperations (*edit).save (true, true, false, [this, onDone] (bool ok)
    {
        if (onDone)
            onDone (ok);
    });

    return true;
}

void AudioEngine::saveProjectAs (const juce::File& target, std::function<void (bool)> onDone)
{
    if (edit == nullptr)
        return;

    auto file = target.withFileExtension (projectExtension);
    const auto oldProcessed = edit->getTempDirectory (false);
    edit->editFileRetriever = [file] { return file; };
    untitled = false;
    addToRecent (file);

    // Las pistas congeladas se llevan su archivo a la carpeta del proyecto nuevo
    if (auto processed = getProcessedFolder(); processed != juce::File() && processed != oldProcessed)
    {
        processed.createDirectory();

        for (auto& f : oldProcessed.findChildFiles (juce::File::findFiles, false, "*.freeze"))
            f.copyFileTo (processed.getChildFile (f.getFileName()));

        edit->setTempDirectory (processed);
    }

    grillo::Grillo::saveSamplesWith (*edit, file);
    kick::Kickopotamus::saveSamplesWith (*edit, file);

    te::EditFileOperations (*edit).save (true, true, false, [this, onDone] (bool ok)
    {
        if (onDone)
            onDone (ok);
    });
}

//==============================================================================
void AudioEngine::addToRecent (const juce::File& f)
{
    recentFiles.addFile (f);
    saveSettings();
}

juce::StringArray AudioEngine::getRecentProjects() const
{
    juce::StringArray result;

    for (int i = 0; i < recentFiles.getNumFiles(); ++i)
        if (recentFiles.getFile (i).existsAsFile())
            result.add (recentFiles.getFile (i).getFullPathName());

    return result;
}

juce::File AudioEngine::getAutosaveFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
             .getChildFile (appFolderName()).getChildFile ("Autoguardado");
}

juce::File AudioEngine::getSessionLockFile() const
{
    // Existe mientras Valley S. está abierto; si al arrancar ya existe, la última vez se colgó
    return getAutosaveFolder().getChildFile ("sesion-abierta.lock");
}

void AudioEngine::autosaveNow()
{
    if (edit == nullptr || isRecording())
        return;

    auto folder = getAutosaveFolder();
    folder.createDirectory();

    auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
    auto file = folder.getChildFile ("autoguardado-" + stamp + projectExtension);

    if (! te::EditFileOperations (*edit).writeToFile (file, false))
        return;

    // Al lado, quién es: nombre del proyecto y archivo original
    file.withFileExtension (".txt").replaceWithText (getProjectName() + "\n"
                                                     + (untitled ? juce::String() : edit->editFileRetriever().getFullPathName()));

    // Solo se guardan las 5 últimas copias
    auto copies = getAutosaveCopies();

    for (int i = 5; i < copies.size(); ++i)
    {
        copies[i].file.deleteFile();
        copies[i].file.withFileExtension (".txt").deleteFile();
    }
}

juce::Array<AudioEngine::AutosaveCopy> AudioEngine::getAutosaveCopies() const
{
    juce::Array<AutosaveCopy> result;

    for (auto& f : getAutosaveFolder().findChildFiles (juce::File::findFiles, false, juce::String ("autoguardado-*") + projectExtension))
    {
        auto info = juce::StringArray::fromLines (f.withFileExtension (".txt").loadFileAsString());
        result.add ({ f, info[0].isNotEmpty() ? info[0] : txt ("Untitled"), f.getLastModificationTime(),
                      info[1].isNotEmpty() ? juce::File (info[1]) : juce::File() });
    }

    // La más reciente primero
    std::sort (result.begin(), result.end(), [] (auto& a, auto& b) { return a.time > b.time; });
    return result;
}

bool AudioEngine::recoverAutosave (const AutosaveCopy& copyInfo)
{
    if (! copyInfo.file.existsAsFile())
        return false;

    // Se trabaja sobre una copia temporal para no pisar el autoguardado
    auto copy = createUntitledFile();
    copyInfo.file.copyFileTo (copy);

    auto loaded = te::loadEditFromFile (engine, copy, editRole);

    if (loaded == nullptr)
        return false;

    auto original = copyInfo.original;
    bool hasOriginal = original != juce::File() && original.getParentDirectory().isDirectory();
    setEdit (std::move (loaded), ! hasOriginal);

    if (hasOriginal)
        edit->editFileRetriever = [original] { return original; };

    edit->markAsChanged();   // lo recuperado aún no está guardado en el proyecto
    crashedLastTime = false;
    return true;
}

void AudioEngine::setEdit (std::unique_ptr<te::Edit> newEdit, bool isUntitledProject)
{
    keyboardState.allNotesOff (0);

    if (edit != nullptr)
        edit->getTransport().stop (false, true);

    undoWatcher.reset();

    if (edit != nullptr && onProjectAboutToChange)
        onProjectAboutToChange();

    lastTouched = nullptr;

    // Los medidores del máster se sueltan del proyecto que se va (su medidor aún existe)
    detachMasterLevels (true);
    playbackWatcher.reset();
    freezeWatcher.reset();

    edit = std::move (newEdit);
    trackListSignature = 0;
    playbackWatcher = std::make_unique<PlaybackWatcher> (*this, edit->getTransport());
    attachMasterLevels();
    untitled = isUntitledProject;
    wasRecording = false;
    firstUnsavedChange = 0;
    selectedTrackID = {};
    masterSelected = false;

    auto file = edit->editFileRetriever ? edit->editFileRetriever() : juce::File();
    edit->editFileRetriever = [file] { return file; };

    // Archivos de pistas congeladas (y cachés de Tracktion) junto al proyecto: siguen ahí al volver a abrirlo
    if (auto processed = getProcessedFolder(); processed != juce::File())
        edit->setTempDirectory (processed);

    unfreezeMissingFiles();
    freezeWatcher = std::make_unique<FreezeWatcher> (*this);

    prepareEdit();

    // Plugins externos del proyecto: sus mandos cuentan como «último tocado»
    if (gestureWatcher != nullptr)
    {
        gestureWatcher->watched.clear();

        for (auto* t : getTracks())
            for (auto* p : t->pluginList.getPlugins())
                watchPluginParameters (*p);

        for (auto* p : edit->getMasterPluginList().getPlugins())
            watchPluginParameters (*p);
    }

    undoWatcher = std::make_unique<UndoWatcher> (*this, edit->getUndoManager());
    lastTouched = nullptr;
    edit->getAutomationRecordManager().setWritingAutomation (automationMode);

    if (onProjectChanged)
        onProjectChanged();
}

void AudioEngine::prepareEdit()
{
    edit->playInStopEnabled = true;   // las notas en directo suenan aunque el transporte esté parado

    if (untitled)
    {
        setBpm (120.0);
        // Ciclo inicial: compases 1 a 5, desactivado
        setCycleRange ({ te::BeatPosition(), te::BeatPosition::fromBeats (16.0) });
        edit->getTransport().looping = false;
    }

    // Garantiza al menos una pista, y que todas tengan instrumento
    edit->ensureNumberOfAudioTracks (1);

    int n = 1;

    for (auto* track : getTracks())
    {
        if (getTrackKind (*track) != TrackKind::instrument)
            continue;   // las pistas de audio, Aux y Track Stacks no llevan sinte

        if (track->getName().isEmpty() || track->getName().startsWith ("Track"))
            track->setName (txt ("Synth ") + juce::String (n));

        addInstrumentTo (*track);
        ++n;
    }

    if (auto* first = getTracks().getFirst())
        selectedTrackID = first->itemID;

    // Clips de audio de proyectos guardados: stretch en tiempo real
    for (auto* t : getTracks())
        for (auto* c : t->getClips())
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                ClipHelpers::prepareAudioClip (*ac);

    // Pistas que graban la salida de otra pista o bus: esa salida se ofrece como entrada
    for (auto* t : getTracks())
        if (auto* src = getTrackInputSource (*t))
            src->getWaveInputDevice().setEnabled (true);

    edit->getTransport().ensureContextAllocated();
    applyRecordSettings();
    connectMidiInputs();
    edit->restartPlayback();

    if (untitled)
        edit->resetChangedStatus();
}

//==============================================================================
juce::Array<te::AudioTrack*> AudioEngine::getTracks() const
{
    return edit != nullptr ? te::getAudioTracks (*edit) : juce::Array<te::AudioTrack*>();
}

te::AudioTrack* AudioEngine::getSelectedTrack() const
{
    auto tracks = getTracks();

    for (auto* t : tracks)
        if (t->itemID == selectedTrackID)
            return t;

    return tracks.getFirst();
}

void AudioEngine::selectTrack (te::AudioTrack* t)
{
    if (t == nullptr || (t->itemID == selectedTrackID && ! masterSelected))
        return;

    masterSelected = false;

    if (t->itemID != selectedTrackID)
    {
        keyboardState.allNotesOff (0);   // evita notas colgadas en la pista anterior
        selectedTrackID = t->itemID;
        connectMidiInputs();
    }

    if (onTracksChanged)
        tracksChanged();
}

void AudioEngine::selectMaster()
{
    if (masterSelected)
        return;

    masterSelected = true;

    if (onTracksChanged)
        tracksChanged();
}

void AudioEngine::addInstrumentTo (te::AudioTrack& track)
{
    if (getInstrumentOf (track) != nullptr)
        return;

    auto plugin = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {});

    if (plugin != nullptr)
    {
        if (auto vt = juce::ValueTree::fromXml (initPatch); vt.isValid())
            plugin->restorePluginStateFromValueTree (vt);

        track.pluginList.insertPlugin (plugin, 0, nullptr);
    }
}

te::AudioTrack* AudioEngine::addInstrumentTrack()
{
    auto tracks = getTracks();
    edit->getUndoManager().beginNewTransaction (txt ("Add Track"));

    auto newTrack = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, tracks.getLast()), nullptr);

    if (newTrack == nullptr)
        return nullptr;

    newTrack->setName (txt ("Synth ") + juce::String (tracks.size() + 1));
    addInstrumentTo (*newTrack);

    selectedTrackID = {};   // fuerza el aviso de cambio
    selectTrack (newTrack.get());
    return newTrack.get();
}

bool AudioEngine::isAudioTrack (te::Track& t)
{
    return t.state.getProperty ("valleyTrackType").toString() == "audio";
}

te::AudioTrack* AudioEngine::addAudioTrack()
{
    auto tracks = getTracks();
    edit->getUndoManager().beginNewTransaction (txt ("Add Audio Track"));

    auto newTrack = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, tracks.getLast()), nullptr);

    if (newTrack == nullptr)
        return nullptr;

    newTrack->state.setProperty ("valleyTrackType", "audio", &edit->getUndoManager());

    int n = 1;

    for (auto* t : getTracks())
        if (t != newTrack.get() && isAudioTrack (*t))
            ++n;

    newTrack->setName (txt ("Audio ") + juce::String (n));

    selectedTrackID = {};
    selectTrack (newTrack.get());
    return newTrack.get();
}

//==============================================================================
void AudioEngine::setAutomationMode (bool on)
{
    automationMode = on;

    if (edit != nullptr)
        edit->getAutomationRecordManager().setWritingAutomation (on);

    if (onAutomationModeChanged)
        onAutomationModeChanged();
}

void AudioEngine::beginParameterGesture (te::AutomatableParameter& p)
{
    lastTouched = &p;

    // Modo «touch» (como Ableton): graba mientras se mueve el mando y se detiene al soltarlo
    if (auto* t = getTrackOf (p))
        if (t->automationMode.get() != te::AutomationMode::touch)
            t->automationMode.setValue (te::AutomationMode::touch, nullptr);

    ownGesture = true;
    p.parameterChangeGestureBegin();
    ownGesture = false;

    if (onParameterTouched)
        onParameterTouched (p);
}

void AudioEngine::endParameterGesture (te::AutomatableParameter& p)
{
    p.parameterChangeGestureEnd();
}

te::AudioTrack* AudioEngine::getTrackOf (te::AutomatableParameter& p)
{
    if (auto* plugin = p.getPlugin())
        return dynamic_cast<te::AudioTrack*> (plugin->getOwnerTrack());

    return nullptr;
}

juce::Array<te::AutomatableParameter*> AudioEngine::getTrackParameters (te::AudioTrack& track)
{
    juce::Array<te::AutomatableParameter*> result;

    for (auto* p : GuestHost::with (track.pluginList.getPlugins()))
    {
        if (dynamic_cast<te::LevelMeterPlugin*> (p) != nullptr)
            continue;

        for (auto* param : p->getAutomatableParameters())
        {
            // Del transpositor de clip solo interesan los semitonos
            if (p->state.getProperty ("valleyRole").toString() == "clipPitch" && param->paramID != "semitones up")
                continue;

            result.add (param);
        }
    }

    return result;
}

juce::String AudioEngine::getParameterDisplayName (te::AutomatableParameter& param)
{
    auto* p = param.getPlugin();

    if (p == nullptr)
        return param.getParameterName();

    auto role = p->state.getProperty ("valleyRole").toString();
    bool isPan = param.paramID.contains ("pan");

    if (role == "clipGain")   return isPan ? txt ("Clip Pan") : txt ("Clip Gain");
    if (role == "clipPitch")  return txt ("Clip Transpose");

    if (dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr)
        return isPan ? txt ("Track Pan") : txt ("Track Volume");

    if (auto* send = dynamic_cast<te::AuxSendPlugin*> (p))
    {
        auto bus = p->edit.getAuxBusName (send->getBusNumber());
        return txt ("Send ") + (bus.isNotEmpty() ? bus : "Bus " + juce::String (send->getBusNumber() + 1));
    }

    if (auto* g = dynamic_cast<grillo::Grillo*> (p))
        return p->getName() + ": " + g->getHostParamName (param);

    static const std::pair<const char*, const char*> names[] = {
        { "filterFreq", "Filter Cutoff" }, { "filterResonance", "Resonance" },
        { "ampAttack", "Attack" }, { "ampDecay", "Decay" }, { "ampSustain", "Sustain" }, { "ampRelease", "Release" },
        { "reverbMix", "Reverb" }, { "delayMix", "Delay" }, { "chorusMix", "Chorus" }, { "distortion", "Distortion" },
        { "masterLevel", "Synth Level" } };

    for (auto& [k, v] : names)
        if (param.paramID == k)
            return p->getName() + ": " + txt (v);

    // Un efecto que va dentro de otro (en la cadena de ORIGIN) dice dónde está: puede haber otro igual detrás, en la pista
    if (const auto host = GuestHost::hostOf (*p))
        return host->getName() + " / " + p->getName() + ": " + param.getParameterName();

    return p->getName() + ": " + param.getParameterName();
}

//==============================================================================
namespace
{
    /** Dónde va un efecto nuevo: justo antes del fader (el último VolumeAndPan sin papel especial). */
    int effectInsertIndex (te::PluginList& list)
    {
        auto plugins = list.getPlugins();

        for (int i = plugins.size(); --i >= 0;)
            if (auto* vp = dynamic_cast<te::VolumeAndPanPlugin*> (plugins[i].get()))
                if (vp->state.getProperty ("valleyRole").toString().isEmpty())
                {
                    // Antes de los envíos pre-fader: así esos envíos llevan los efectos (como en Logic)
                    while (i > 0 && dynamic_cast<te::AuxSendPlugin*> (plugins[i - 1].get()) != nullptr)
                        --i;

                    return i;
                }

        for (int i = 0; i < plugins.size(); ++i)
            if (dynamic_cast<te::LevelMeterPlugin*> (plugins[i].get()) != nullptr)
                return i;

        return plugins.size();
    }
}

juce::Array<te::Plugin*> AudioEngine::getEffects (te::PluginList& list)
{
    juce::Array<te::Plugin*> result;

    for (auto* p : list.getPlugins())
        if ((dynamic_cast<fx::Effect*> (p) != nullptr && ! p->isSynth() && ! fx::isInternal (*p)) || (isExternal (*p) && ! p->isSynth()))
            result.add (p);

    return result;
}

bool AudioEngine::isExternal (te::Plugin& p)
{
    return dynamic_cast<te::ExternalPlugin*> (&p) != nullptr;
}

juce::Array<juce::PluginDescription> AudioEngine::getExternalPlugins (bool instruments)
{
    juce::Array<juce::PluginDescription> list;

    for (auto& d : getKnownPlugins().getTypes())
        if (d.isInstrument == instruments)
            list.add (d);

    std::sort (list.begin(), list.end(), [] (const auto& a, const auto& b)
    {
        const int m = a.manufacturerName.compareIgnoreCase (b.manufacturerName);
        return m != 0 ? m < 0 : a.name.compareIgnoreCase (b.name) < 0;
    });

    return list;
}

te::Plugin* AudioEngine::addExternalEffect (te::PluginList& list, const juce::PluginDescription& d)
{
    edit->getUndoManager().beginNewTransaction (txt ("Add Plug-in"));
    auto plugin = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::create (engine, d));

    if (plugin == nullptr)
        return nullptr;

    list.insertPlugin (plugin, effectInsertIndex (list), nullptr);
    watchPluginParameters (*plugin);

    if (onEffectsChanged)
        onEffectsChanged();

    return plugin.get();
}

te::Plugin* AudioEngine::setInstrument (te::AudioTrack& track, const juce::PluginDescription* d)
{
    if (d == nullptr)
        return setNativeInstrument (track, te::FourOscPlugin::xmlTypeName);

    if (getTrackKind (track) != TrackKind::instrument)
        return nullptr;

    edit->getUndoManager().beginNewTransaction (txt ("Change Instrument"));
    const int index = removeInstrument (track);
    auto plugin = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::create (engine, *d));
    return insertInstrument (track, plugin, index);
}

te::Plugin* AudioEngine::setNativeInstrument (te::AudioTrack& track, const juce::String& xmlType)
{
    if (getTrackKind (track) != TrackKind::instrument)
        return nullptr;

    edit->getUndoManager().beginNewTransaction (txt ("Change Instrument"));
    const int index = removeInstrument (track);
    auto plugin = edit->getPluginCache().createNewPlugin (xmlType, {});

    if (plugin != nullptr && xmlType == te::FourOscPlugin::xmlTypeName)
        if (auto vt = juce::ValueTree::fromXml (initPatch); vt.isValid())
            plugin->restorePluginStateFromValueTree (vt);

    return insertInstrument (track, plugin, index);
}

int AudioEngine::removeInstrument (te::AudioTrack& track)
{
    int index = 0;

    if (auto* old = getInstrumentOf (track))
    {
        index = track.pluginList.getPlugins().indexOf (te::Plugin::Ptr (old));

        if (lastTouched != nullptr && lastTouched->getPlugin() == old)
            lastTouched = nullptr;

        old->deleteFromParent();
    }

    return index;
}

te::Plugin* AudioEngine::insertInstrument (te::AudioTrack& track, te::Plugin::Ptr plugin, int index)
{
    if (plugin == nullptr)
        return nullptr;

    track.pluginList.insertPlugin (plugin, juce::jmax (0, index), nullptr);
    watchPluginParameters (*plugin);

    if (onEffectsChanged)
        onEffectsChanged();

    return plugin.get();
}

void AudioEngine::watchPluginParameters (te::Plugin& p)
{
    if (! isExternal (p) || gestureWatcher == nullptr)
        return;

    for (auto* param : p.getAutomatableParameters())
        if (gestureWatcher->watched.insert (param).second)
            param->addListener (gestureWatcher.get());
}

//==============================================================================
// Carpetas de tomas
te::AudioTrack* AudioEngine::addTrackLike (te::AudioTrack& src, const juce::String& name, te::AudioTrack* after)
{
    auto t = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, after != nullptr ? after : &src), nullptr);

    if (t == nullptr)
        return nullptr;

    if (isAudioTrack (src))
    {
        t->state.setProperty ("valleyTrackType", "audio", &edit->getUndoManager());
    }
    else if (auto* inst = getInstrumentOf (src))
    {
        // El mismo instrumento con los mismos ajustes (los de un VST3 no están en su estado hasta que se le piden)
        inst->flushPluginStateToValueTree();
        auto copy = inst->state.createCopy();
        te::EditItemID::remapIDs (copy, nullptr, *edit);

        if (auto p = edit->getPluginCache().createNewPlugin (copy))
        {
            t->pluginList.insertPlugin (p, 0, nullptr);
            watchPluginParameters (*p);
        }
    }
    else
    {
        addInstrumentTo (*t);
    }

    t->setName (name);
    return t.get();
}

namespace
{
    te::AudioFadeCurve::Type fadeTypeFor (comp::Curve c)
    {
        switch (c)
        {
            case comp::Curve::linear:  return te::AudioFadeCurve::linear;
            case comp::Curve::sCurve:  return te::AudioFadeCurve::sCurve;
            default:                   return te::AudioFadeCurve::convex;
        }
    }

    /** Clip MIDI nuevo con las notas de una lista que empiezan en [a, b) (tiempos de la lista). */
    te::MidiClip* midiClipFrom (te::AudioTrack& t, te::MidiClip& src, te::MidiList& list, double a, double b, const juce::String& name)
    {
        auto& ts = src.edit.tempoSequence;
        const double contentStart = src.getContentStartBeat().inBeats();
        const auto range = ts.toTime (te::BeatRange (te::BeatPosition::fromBeats (contentStart + a), te::BeatDuration::fromBeats (b - a)));
        auto clip = t.insertMIDIClip (name, range, nullptr);

        if (clip == nullptr)
            return nullptr;

        auto& dest = clip->getSequence();
        dest.setMidiChannel (list.getMidiChannel());

        for (auto* n : list.getNotes())
        {
            const double ns = n->getStartBeat().inBeats();

            if (ns < a - 1.0e-6 || ns >= b - 1.0e-6)
                continue;

            te::MidiNote copy (n->state.createCopy());
            copy.setStartAndLength (te::BeatPosition::fromBeats (ns - a), n->getLengthBeats(), nullptr);
            dest.addNote (copy, nullptr);
        }

        for (auto* e : list.getControllerEvents())
        {
            const double eb = e->getBeatPosition().inBeats();

            if (eb >= a - 1.0e-6 && eb < b - 1.0e-6)
                dest.addControllerEvent (te::BeatPosition::fromBeats (eb - a), e->getType(), e->getControllerValue(), e->getMetadata(), nullptr);
        }

        return clip.get();
    }
}

void AudioEngine::flattenTakeFolder (te::Clip& c, bool merge)
{
    edit->getUndoManager().beginNewTransaction (merge ? txt ("Flatten and Merge") : txt ("Flatten"));
    auto* track = dynamic_cast<te::AudioTrack*> (c.getTrack());

    if (merge || comp::getActiveComp (c) < 0 || track == nullptr)
    {
        ClipHelpers::keepOnlyCurrentTake (c);
        return;
    }

    // Como Logic: un clip por sección, con fundidos donde se tocan
    comp::realise (c);
    const auto secs = comp::getSections (c);
    const auto st = comp::getSettings (c);
    const auto range = comp::getRange (c);
    const double X = st.xfadeMs / 1000.0;
    const auto name = c.getName();
    te::Clip::Ptr keep (&c);
    te::AudioClipBase* previous = nullptr;   // el de la sección anterior, para que su fundido sea un crossfade

    for (size_t i = 0; i < secs.size(); ++i)
    {
        const auto& s = secs[i];

        if (s.take < 0)
            continue;

        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            if (auto* list = ClipHelpers::getMidiTake (*mc, s.take))
            {
                const auto trim = comp::getTakeTrim (c, s.take);
                midiClipFrom (*track, *mc, *list, juce::jmax (s.start, trim.getStart()), juce::jmin (s.end, trim.getEnd()),
                              name + txt (" · T") + juce::String (s.take + 1));
            }

            continue;
        }

        const double len = s.end - s.start;
        const double xl = i > 0 ? juce::jmin (X, len, secs[i - 1].end - secs[i - 1].start) : 0.0;
        const double xr = i + 1 < secs.size() ? juce::jmin (X, len, secs[i + 1].end - secs[i + 1].start) : 0.0;
        const auto trim = comp::getTakeTrim (c, s.take);
        const auto extent = comp::getTakeExtent (c, s.take);
        const double from = juce::jmax (range.getStart(), s.start - xl * 0.5, trim.getStart());
        const double to   = juce::jmin (range.getEnd(),   s.end + xr * 0.5,   trim.getEnd());

        if (to - from < 0.001)
            continue;

        const double origin = c.getPosition().getStart().inSeconds() - range.getStart();
        te::ClipPosition pos { { te::TimePosition::fromSeconds (origin + from), te::TimePosition::fromSeconds (origin + to) },
                               te::TimeDuration::fromSeconds (from - extent.getStart()) };

        if (auto nc = track->insertWaveClip (name + txt (" · T") + juce::String (s.take + 1), comp::getTakeFile (c, s.take), pos, false))
        {
            nc->setAutoTempo (false);
            nc->setFadeInType (fadeTypeFor (st.curve));
            nc->setFadeOutType (fadeTypeFor (st.curve));

            if (xl > 0.0 && s.start - xl * 0.5 >= from - 1.0e-6)   nc->setFadeIn (te::TimeDuration::fromSeconds (xl));
            if (xr > 0.0 && s.end + xr * 0.5 <= to + 1.0e-6)       nc->setFadeOut (te::TimeDuration::fromSeconds (xr));

            if (previous != nullptr)
                fades::adopt (*previous, *nc, edit->tempoSequence.toBeats (te::TimePosition::fromSeconds (origin + s.start)));

            previous = nc.get();
        }
    }

    c.removeFromParent();
}

void AudioEngine::removeTake (te::Clip& c, int take)
{
    auto* um = &edit->getUndoManager();
    const int current = ClipHelpers::getCurrentTake (c);
    const bool compPlaying = comp::getActiveComp (c) >= 0;

    if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
    {
        if (auto* list = ClipHelpers::getMidiTake (*mc, take))
        {
            auto tree = list->state;
            const int hidden = comp::getMidiCompList (*mc);
            mc->setCurrentTake (0);
            tree.getParent().removeChild (tree, um);
            const int newHidden = comp::getMidiCompList (*mc);
            juce::ignoreUnused (hidden);
            mc->setCurrentTake (newHidden == 0 ? 1 : 0);
        }
    }
    else
    {
        auto takes = c.state.getChildWithName ("VALLEYTAKES");
        takes.removeChild (take, um);
    }

    comp::takeRemoved (c, take);
    const int left = ClipHelpers::getNumTakes (c);

    if (compPlaying && comp::getNumComps (c) > 0)
        comp::realise (c);
    else if (left > 0 || comp::getNumComps (c) > 0)
        ClipHelpers::setCurrentTake (c, juce::jlimit (0, juce::jmax (0, left - 1), current > take ? current - 1 : (current == take ? 0 : current)));

    // Si solo queda una toma y no hay comps, deja de ser carpeta
    if (comp::getNumComps (c) == 0)
    {
        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            if (mc->getNumTakes (true) <= 1)
                mc->clearTakes();
        }
        else if (c.state.getChildWithName ("VALLEYTAKES").getNumChildren() == 1)
        {
            ClipHelpers::setCurrentTake (c, 0);
            ClipHelpers::keepOnlyCurrentTake (c);
        }
    }
}

te::AudioTrack* AudioEngine::takeToNewTrack (te::Clip& c, int take, bool move)
{
    auto* src = dynamic_cast<te::AudioTrack*> (c.getTrack());

    if (src == nullptr)
        return nullptr;

    edit->getUndoManager().beginNewTransaction (move ? txt ("Move to New Track") : txt ("Export to New Track"));
    const bool isComp = take < 0;

    if (isComp)
    {
        if (comp::getActiveComp (c) < 0)
            return nullptr;

        comp::realise (c);
    }

    const auto label = isComp ? comp::getCompName (c, comp::getActiveComp (c)) : txt ("Take ") + juce::String (take + 1);
    auto* t = addTrackLike (*src, src->getName() + " - " + label, src);

    if (t == nullptr)
        return nullptr;

    if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
    {
        auto* list = isComp ? &mc->getSequence() : ClipHelpers::getMidiTake (*mc, take);
        const auto r = isComp ? comp::getRange (c) : comp::getTakeTrim (c, take);

        if (list != nullptr)
            midiClipFrom (*t, *mc, *list, r.getStart(), r.getEnd(), c.getName() + " " + label);
    }
    else if (auto* wc = dynamic_cast<te::WaveAudioClip*> (&c))
    {
        if (isComp)
        {
            if (auto nc = t->insertWaveClip (c.getName() + " " + label, wc->getSourceFileReference().getFile(), c.getPosition(), false))
                nc->setAutoTempo (false);
        }
        else
        {
            const auto trim = comp::getTakeTrim (c, take);
            const auto extent = comp::getTakeExtent (c, take);
            const double origin = c.getPosition().getStart().inSeconds() - comp::getRange (c).getStart();
            const bool hasComps = comp::getNumComps (c) > 0;
            const double base = hasComps ? origin : 0.0;
            te::ClipPosition pos;

            if (hasComps)
                pos = { { te::TimePosition::fromSeconds (base + trim.getStart()), te::TimePosition::fromSeconds (base + trim.getEnd()) },
                        te::TimeDuration::fromSeconds (trim.getStart() - extent.getStart()) };
            else
            {
                auto tt = c.state.getChildWithName ("VALLEYTAKES").getChild (take);
                const double s = (double) tt.getProperty ("start", 0.0);
                pos = { { te::TimePosition::fromSeconds (s), te::TimePosition::fromSeconds (s + (double) tt.getProperty ("length", 0.0)) }, {} };
            }

            if (auto nc = t->insertWaveClip (c.getName() + " " + label, comp::getTakeFile (c, take), pos, false))
                nc->setAutoTempo (false);
        }
    }

    if (move)
    {
        if (isComp)
            comp::deleteComp (c, comp::getActiveComp (c));
        else
            removeTake (c, take);
    }

    return t;
}

void AudioEngine::unpackTakeFolder (te::Clip& c)
{
    auto* src = dynamic_cast<te::AudioTrack*> (c.getTrack());
    const int n = ClipHelpers::getNumTakes (c);

    if (src == nullptr || n == 0)
        return;

    edit->getUndoManager().beginNewTransaction (txt ("Unpack Takes"));
    te::AudioTrack* after = src;
    te::Clip::Ptr keep (&c);

    for (int i = 0; i < n; ++i)
    {
        // Cada toma en su pista (silenciada, para que no cambie lo que suena)
        auto* t = takeToNewTrack (c, i, false);

        if (t == nullptr)
            continue;

        t->setMute (true);

        if (t != after)
            edit->moveTrack (t, te::TrackInsertPoint (nullptr, after));

        after = t;
    }

    edit->getUndoManager().beginNewTransaction (txt ("Unpack Takes"));
    flattenTakeFolder (c, true);
}

juce::File AudioEngine::getPluginScanCrashFile() const
{
    return settingsFile->getFile().getSiblingFile ("PluginsQueFallan.txt");
}

te::Plugin* AudioEngine::addEffect (te::PluginList& list, const juce::String& xmlType)
{
    edit->getUndoManager().beginNewTransaction (txt ("Add Effect"));
    auto plugin = edit->getPluginCache().createNewPlugin (xmlType, {});

    if (plugin == nullptr)
        return nullptr;

    // Existing sessions without muModel retain the original five-control circuit.
    if (xmlType == "valleyMutation")
        if (auto* fxUnit = dynamic_cast<fx::Effect*> (plugin.get()))
            fxUnit->startNewInstance();

    list.insertPlugin (plugin, effectInsertIndex (list), nullptr);

    if (onEffectsChanged)
        onEffectsChanged();

    return plugin.get();
}

void AudioEngine::removeEffect (te::Plugin& p)
{
    edit->getUndoManager().beginNewTransaction (txt ("Remove Effect"));

    if (lastTouched != nullptr && lastTouched->getPlugin() == &p)
        lastTouched = nullptr;

    p.deleteFromParent();

    if (onEffectsChanged)
        onEffectsChanged();
}

void AudioEngine::moveEffect (te::Plugin& p, int delta)
{
    auto* list = p.getOwnerList();

    if (list == nullptr)
        return;

    auto effects = getEffects (*list);
    const int i = effects.indexOf (&p), j = i + delta;

    if (i < 0 || ! juce::isPositiveAndBelow (j, effects.size()))
        return;

    // Se intercambia con el efecto vecino (los demás plugins de la cadena no se mueven)
    edit->getUndoManager().beginNewTransaction (txt ("Move Effect"));
    auto plugins = list->getPlugins();
    const int target = plugins.indexOf (te::Plugin::Ptr (effects[j]));
    te::Plugin::Ptr keep (&p);
    p.removeFromParent();
    list->insertPlugin (keep, target, nullptr);

    if (onEffectsChanged)
        onEffectsChanged();
}

void AudioEngine::setEffectSidechain (te::Plugin& p, te::EditItemID source)
{
    edit->getUndoManager().beginNewTransaction (txt ("Sidechain"));

    if (source.isValid())
    {
        p.setSidechainSourceID (source);

        if (p.getNumWires() == 0)
            p.guessSidechainRouting();
    }
    else
    {
        p.setSidechainSourceID ({});
    }

    edit->restartPlayback();
}

void AudioEngine::moveEffectTo (te::Plugin& p, int newIndex)
{
    auto* list = p.getOwnerList();

    if (list == nullptr)
        return;

    auto effects = getEffects (*list);
    const int i = effects.indexOf (&p);
    newIndex = juce::jlimit (0, effects.size() - 1, newIndex);

    if (i < 0 || i == newIndex)
        return;

    // Se inserta en el sitio del efecto que ocupa esa posición (los demás plugins no se mueven)
    edit->getUndoManager().beginNewTransaction (txt ("Move Effect"));
    te::Plugin::Ptr keep (&p);
    te::Plugin::Ptr anchor (effects[newIndex]);
    p.removeFromParent();
    auto plugins = list->getPlugins();
    int target = plugins.indexOf (anchor);

    if (newIndex > i)
        ++target;   // bajando: detrás del que estaba en esa posición

    list->insertPlugin (keep, target, nullptr);

    if (onEffectsChanged)
        onEffectsChanged();
}

te::PluginList& AudioEngine::getMasterPlugins()
{
    return edit->getMasterPluginList();
}

te::VolumeAndPanPlugin* AudioEngine::getMasterVolume()
{
    return edit->getMasterVolumePlugin().get();
}

te::LevelMeasurer* AudioEngine::getMasterLevels()
{
    if (edit != nullptr)
        if (auto* ctx = edit->getCurrentPlaybackContext())
            return &ctx->masterLevels;

    return nullptr;
}

//==============================================================================
/** Avisa cuando Tracktion crea o destruye la reproducción del proyecto (EditPlaybackContext): el medidor
    del máster vive dentro y muere con ella. El aviso llega cuando la anterior ya no existe. */
struct AudioEngine::PlaybackWatcher  : public te::TransportControl::Listener
{
    PlaybackWatcher (AudioEngine& o, te::TransportControl& t)  : owner (o), transport (t)    { transport.addListener (this); }
    ~PlaybackWatcher() override                                                              { transport.removeListener (this); }

    void playbackContextChanged() override
    {
        owner.detachMasterLevels (false);   // el medidor anterior ya no existe: no se le toca
        owner.attachMasterLevels();
    }

    AudioEngine& owner;
    te::TransportControl& transport;
};

void AudioEngine::detachMasterLevels (bool measurerStillExists)
{
    if (attachedMasterLevels != nullptr && measurerStillExists)
        for (auto* c : masterLevelClients)
            attachedMasterLevels->removeClient (*c);

    attachedMasterLevels = nullptr;
}

void AudioEngine::attachMasterLevels()
{
    if (attachedMasterLevels != nullptr)
        return;

    attachedMasterLevels = getMasterLevels();

    if (attachedMasterLevels != nullptr)
        for (auto* c : masterLevelClients)
            attachedMasterLevels->addClient (*c);
}

void AudioEngine::addMasterLevelClient (te::LevelMeasurer::Client& c)
{
    if (masterLevelClients.contains (&c))
        return;

    masterLevelClients.add (&c);
    attachMasterLevels();

    if (attachedMasterLevels != nullptr)
        attachedMasterLevels->addClient (c);
}

void AudioEngine::removeMasterLevelClient (te::LevelMeasurer::Client& c)
{
    if (! masterLevelClients.contains (&c))
        return;

    if (attachedMasterLevels != nullptr)
        attachedMasterLevels->removeClient (c);

    masterLevelClients.removeFirstMatchingValue (&c);
}

//==============================================================================
juce::Array<te::Plugin*> AudioEngine::ensureClipEnvelopePlugins (te::AudioTrack& track)
{
    juce::Array<te::Plugin*> result;

    auto find = [&track] (const char* role) -> te::Plugin*
    {
        for (auto* p : track.pluginList.getPlugins())
            if (p->state.getProperty ("valleyRole").toString() == role)
                return p;

        return nullptr;
    };

    auto* gain = find ("clipGain");
    auto* pitch = find ("clipPitch");
    auto* um = &edit->getUndoManager();

    // Van al principio de la cadena: el fader de la pista sigue siendo el último VolumeAndPan
    if (pitch == nullptr)
    {
        if (auto p = edit->getPluginCache().createNewPlugin (te::PitchShiftPlugin::xmlTypeName, {}))
        {
            p->state.setProperty ("valleyRole", "clipPitch", um);
            track.pluginList.insertPlugin (p, 0, nullptr);
            pitch = p.get();
        }
    }

    if (gain == nullptr)
    {
        if (auto p = edit->getPluginCache().createNewPlugin (te::VolumeAndPanPlugin::xmlTypeName, {}))
        {
            p->state.setProperty ("valleyRole", "clipGain", um);
            track.pluginList.insertPlugin (p, 0, nullptr);
            gain = p.get();
        }
    }

    if (gain != nullptr)   result.add (gain);
    if (pitch != nullptr)  result.add (pitch);
    return result;
}

void AudioEngine::normaliseClipEnvelopes (te::AudioTrack& track, te::AutomatableParameter& param)
{
    // Como en Ableton, la envolvente es de cada clip: los clips de la pista que no tienen
    // puntos propios empiezan en el valor neutro, para no heredar la del clip anterior
    auto& curve = param.getCurve();

    if (curve.getNumPoints() == 0)
        return;

    auto neutral = param.getDefaultValue().value_or (param.getCurrentValue());

    for (auto* c : track.getClips())
    {
        auto range = c->getPosition().time;
        bool hasPoint = false;

        for (int i = 0; i < curve.getNumPoints(); ++i)
            if (curve.getPointTime (i) >= range.getStart() && curve.getPointTime (i) < range.getEnd())
                hasPoint = true;

        if (! hasPoint)
            curve.addPoint (range.getStart(), neutral, 0.0f, &edit->getUndoManager());
    }
}

bool AudioEngine::isAudioFile (const juce::File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;mp3;flac;ogg");
}

te::WaveAudioClip* AudioEngine::importAudio (const juce::File& file, te::AudioTrack& track, te::BeatPosition start)
{
    te::AudioFile audioFile (engine, file);

    if (! audioFile.isValid())
        return nullptr;

    auto length = te::TimeDuration::fromSeconds (audioFile.getLength());
    auto startTime = edit->tempoSequence.toTime (start);

    auto clip = track.insertWaveClip (file.getFileNameWithoutExtension(), file, { { startTime, length }, {} }, false);

    if (clip == nullptr)
        return nullptr;

    ClipHelpers::prepareAudioClip (*clip);

    // Como en Ableton: los audios largos (loops, canciones) se warpean al tempo del proyecto;
    // los cortos (golpes sueltos) se dejan tal cual
    if (length.inSeconds() >= 1.5 && clip->performTempoDetect())
    {
        clip->setAutoTempo (true);
        ClipHelpers::setWarpMode (*clip, length.inSeconds() < 12.0 ? ClipHelpers::WarpMode::beats
                                                                  : ClipHelpers::WarpMode::complexPro);
        ClipHelpers::fitClipLengthToAudio (*clip);
    }

    return clip.get();
}

void AudioEngine::deleteTrack (te::AudioTrack* t)
{
    if (t == nullptr || getTracks().size() <= 1)   // siempre queda al menos una pista
        return;

    keyboardState.allNotesOff (0);
    edit->getUndoManager().beginNewTransaction (txt ("Delete Track"));

    bool wasSelected = (t->itemID == selectedTrackID);
    edit->deleteTrack (t);

    if (wasSelected)
        if (auto* first = getTracks().getFirst())
            selectedTrackID = first->itemID;

    connectMidiInputs();

    if (onTracksChanged)
        tracksChanged();
}

te::Plugin* AudioEngine::getInstrumentOf (te::AudioTrack& track)
{
    if (isAudioTrack (track))
        return nullptr;

    for (auto* p : track.pluginList.getPlugins())
        if (p->isSynth())
            return p;

    return nullptr;
}

te::Plugin* AudioEngine::getInstrument()
{
    if (auto* track = getSelectedTrack())
        return getInstrumentOf (*track);

    return nullptr;
}

//==============================================================================
bool AudioEngine::syncTargets (te::InputDeviceInstance& instance, const juce::Array<te::EditItemID>& wanted,
                               const juce::Array<te::EditItemID>& recording)
{
    bool changed = false;
    auto targets = instance.getTargets();

    for (auto t : targets)
        if (! wanted.contains (t))
        {
            [[maybe_unused]] auto r = instance.removeTarget (t, nullptr);
            changed = true;
        }

    for (auto id : wanted)
    {
        if (! targets.contains (id))
        {
            [[maybe_unused]] auto res = instance.setTarget (id, false, nullptr);
            changed = true;
        }

        const bool rec = recording.contains (id);

        if (instance.isRecordingEnabled (id) != rec)
            instance.setRecordingEnabled (id, rec);
    }

    return changed;
}

//==============================================================================
// Armar varias pistas (R) y escuchar el teclado en pistas no seleccionadas (I)
bool AudioEngine::isTrackArmed (te::AudioTrack& t)
{
    return (bool) t.state.getProperty ("valleyArmed", false);
}

void AudioEngine::setTrackArmed (te::AudioTrack& t, bool armed)
{
    if (isRecording())
        return;

    // (Sin onTracksChanged: se llama desde el botón R de la propia cabecera, que no debe rehacerse)
    t.state.setProperty ("valleyArmed", armed, nullptr);
    connectMidiInputs();
}

bool AudioEngine::isTrackMonitoring (te::AudioTrack& t)
{
    return (bool) t.state.getProperty ("valleyMonitor", false);
}

void AudioEngine::setTrackMonitoring (te::AudioTrack& t, bool on)
{
    t.state.setProperty ("valleyMonitor", on, nullptr);
    connectMidiInputs();
}

juce::Array<te::AudioTrack*> AudioEngine::getRecordTargets() const
{
    juce::Array<te::AudioTrack*> armed;

    for (auto* t : getTracks())
        if (isTrackArmed (*t) && getTrackKind (*t) != TrackKind::aux && getTrackKind (*t) != TrackKind::stack)
            armed.add (t);

    // Sin ninguna armada, graba la seleccionada (como hasta ahora)
    if (armed.isEmpty())
        if (auto* s = getSelectedTrack())
            if (getTrackKind (*s) == TrackKind::audio || getTrackKind (*s) == TrackKind::instrument)
                armed.add (s);

    return armed;
}

void AudioEngine::clearAllSolo()
{
    edit->getUndoManager().beginNewTransaction (txt ("Clear All Solos"));

    for (auto* t : getTracks())
        if (t->isSolo (false))
            t->setSolo (false);
}

void AudioEngine::clearAllMute()
{
    edit->getUndoManager().beginNewTransaction (txt ("Unmute All"));

    for (auto* t : getTracks())
        if (t->isMuted (false))
            t->setMute (false);
}

void AudioEngine::clearAllArmed()
{
    for (auto* t : getTracks())
        t->state.setProperty ("valleyArmed", false, nullptr);

    connectMidiInputs();
}

void AudioEngine::connectMidiInputs()
{
    if (edit == nullptr || isRecording())
        return;

    auto* track = getSelectedTrack();

    if (track == nullptr)
        return;

    if (midiActivity != nullptr)
        midiActivity->watch (engine.getDeviceManager());

    // Activa las entradas MIDI (teclados físicos y el teclado virtual), salvo las que se han apagado
    // en Ajustes. Tracktion revisa cada pocos segundos si se ha enchufado alguno nuevo.
    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (d == nullptr || d->getDeviceID() == "all_midi_in")
            continue;

        const bool wanted = ! disabledMidiInputs.contains (d->getName());

        if (d->isEnabled() != wanted)
            d->setEnabled (wanted);

        if (! wanted)
            continue;

        if (d->getMonitorMode() != te::InputDevice::MonitorMode::on)
            d->setMonitorMode (te::InputDevice::MonitorMode::on);
    }

    bool changed = false;
    const auto chosenInput = getChosenAudioInput();
    const auto recordTargets = getRecordTargets();

    // Entradas de audio: monitor y modo de grabación
    for (auto* d : engine.getDeviceManager().getWaveInputDevices())
    {
        const auto monitor = recordSettings.monitorInput ? te::InputDevice::MonitorMode::automatic : te::InputDevice::MonitorMode::off;

        if (d->getMonitorMode() != monitor)
            d->setMonitorMode (monitor);

        // Sustituir: borra los clips que pisa; si no, se graba encima y luego se ordena (tomas o capas)
        const auto mode = te::WaveInputDevice::getMergeModes()[recordSettings.mode == RecordMode::replace ? 1 : 0];

        if (d->getMergeMode() != mode)
            d->setMergeMode (mode);
    }

    // Cada entrada de audio graba en todas las pistas de audio armadas que la usan:
    // la entrada elegida o la salida de otra pista o bus
    for (auto* instance : edit->getAllInputDevices())
    {
        auto& dev = instance->getInputDevice();
        const bool isTrackDevice = dev.getDeviceType() == te::InputDevice::trackWaveDevice;

        if (dev.getDeviceType() != te::InputDevice::waveDevice && ! isTrackDevice)
            continue;

        if (isTrackDevice)
        {
            // La salida de otra pista: se graba, pero no se escucha dos veces
            if (dev.getMonitorMode() != te::InputDevice::MonitorMode::off)
                dev.setMonitorMode (te::InputDevice::MonitorMode::off);

            if (auto* wd = dynamic_cast<te::WaveInputDevice*> (&dev))
            {
                const auto mode = te::WaveInputDevice::getMergeModes()[recordSettings.mode == RecordMode::replace ? 1 : 0];

                if (wd->getMergeMode() != mode)
                    wd->setMergeMode (mode);
            }
        }

        juce::Array<te::EditItemID> wantedTargets;

        for (auto* t : recordTargets)
        {
            if (getTrackKind (*t) != TrackKind::audio)
                continue;

            auto* src = getTrackInputSource (*t);
            const bool uses = src != nullptr ? &dev == &src->getWaveInputDevice()
                                             : (! isTrackDevice && dev.getName() == chosenInput);

            if (uses)
                wantedTargets.add (t->itemID);
        }

        // La salida de una pista solo se puede grabar en una pista a la vez (límite de Tracktion)
        if (isTrackDevice && wantedTargets.size() > 1)
            wantedTargets.resize (1);

        changed = syncTargets (*instance, wantedTargets, wantedTargets) || changed;
    }

    // MIDI: suena en la pista seleccionada y en las que tienen I (escuchar) o R (armadas);
    // solo graba en las armadas (o en la seleccionada si no hay ninguna armada)
    juce::Array<te::EditItemID> midiTargets, midiRecord;

    for (auto* t : getTracks())
    {
        if (getTrackKind (*t) != TrackKind::instrument)
            continue;

        const bool rec = recordTargets.contains (t);

        if (t == track || rec || isTrackMonitoring (*t))
            midiTargets.add (t->itemID);

        if (rec)
            midiRecord.add (t->itemID);
    }

    for (auto* instance : edit->getAllInputDevices())
        if (isMidiInstance (*instance))
            changed = syncTargets (*instance, midiTargets, midiRecord) || changed;

    if (changed)
        edit->restartPlayback();
}

//==============================================================================
void AudioEngine::setRecordSettings (const RecordSettings& s)
{
    recordSettings = s;
    applyRecordSettings();
    saveSettings();
}

void AudioEngine::applyRecordSettings()
{
    if (edit == nullptr)
        return;

    edit->setCountInMode (recordSettings.countIn ? te::Edit::CountIn::oneBar : te::Edit::CountIn::none);

    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (d == nullptr)
            continue;

        d->replaceExistingClips = (recordSettings.mode == RecordMode::replace);
        d->mergeRecordings      = (recordSettings.mode == RecordMode::merge);
        d->quantisation.setType (recordSettings.quantise);
    }
}

juce::StringArray AudioEngine::getAudioInputNames()
{
    juce::StringArray names;

    for (auto* d : engine.getDeviceManager().getWaveInputDevices())
        names.add (d->getName());

    return names;
}

juce::String AudioEngine::getChosenAudioInput()
{
    auto names = getAudioInputNames();

    if (names.contains (recordSettings.audioInput))
        return recordSettings.audioInput;

    return names.isEmpty() ? juce::String() : names[0];
}

bool AudioEngine::isRecording() const
{
    return edit != nullptr && edit->getTransport().isRecording();
}

void AudioEngine::toggleRecord()
{
    auto& t = edit->getTransport();

    if (t.isRecording())
    {
        t.stop (false, false);
        return;
    }

    applyRecordSettings();
    connectMidiInputs();

    // Dónde van las grabaciones de audio: junto al proyecto, o en Documentos si aún no tiene nombre
    auto folder = getRecordingsFolder();
    folder.createDirectory();

    for (auto* d : engine.getDeviceManager().getWaveInputDevices())
    {
        const auto mask = folder.getChildFile ("%track%_Take_%take%").getFullPathName();

        if (d->getFilenameMask() != mask)
            d->setFilenameMask (mask);
    }

    // También las salidas de pistas que se graban desde otra pista o bus
    for (auto* track : getTracks())
    {
        auto& d = track->getWaveInputDevice();
        const auto mask = folder.getChildFile ("%track%_Take_%take%").getFullPathName();

        if (d.isEnabled() && d.getFilenameMask() != mask)
            d.setFilenameMask (mask);
    }

    t.record (false);
}

//==============================================================================
/** Vigila las pistas congeladas: si se edita lo que suena desde el archivo (sus clips o sus efectos congelados),
    la pista se descongela sola, para que nunca suene una versión vieja. */
struct AudioEngine::FreezeWatcher  : private juce::ValueTree::Listener,
                                     private juce::AsyncUpdater
{
    explicit FreezeWatcher (AudioEngine& o)  : owner (o), state (o.edit->state)   { state.addListener (this); }
    ~FreezeWatcher() override                                                    { state.removeListener (this); cancelPendingUpdate(); }

    /** Mientras Valley congela o descongela (y un momento después), sus propios cambios no cuentan. */
    void ignoreForAWhile()      { ignoreUntil = juce::Time::getMillisecondCounter() + 1500; }
    void flush()                { handleUpdateNowIfNeeded(); }

    AudioEngine& owner;
    juce::ValueTree state;
    juce::uint32 ignoreUntil = 0;
    int busy = 0;
    juce::Array<te::EditItemID> toUnfreeze;

private:
    void check (juce::ValueTree v)
    {
        if (busy > 0 || juce::Time::getMillisecondCounter() < ignoreUntil)
            return;

        bool inClip = false;
        juce::ValueTree plugin;

        for (auto n = v; n.isValid(); n = n.getParent())
        {
            if (te::Clip::isClipState (n))
                inClip = true;
            else if (n.hasType (te::IDs::PLUGIN))
                plugin = n;     // si va dentro de otro (ORIGIN), cuenta el de fuera, que es el congelado

            if (n.hasType (te::IDs::TRACK))
            {
                const auto id = te::EditItemID::fromID (n);
                auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (*owner.edit, id));

                if (t == nullptr || ! t->isFrozen (te::Track::individualFreeze))
                    return;

                bool affects = inClip;

                if (! affects && plugin.isValid())
                    if (auto p = owner.edit->getPluginCache().getPluginFor (plugin))
                        affects = p->isFrozen();

                if (affects)
                {
                    toUnfreeze.addIfNotAlreadyThere (id);
                    triggerAsyncUpdate();
                }

                return;
            }
        }
    }

    void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier&) override   { check (v); }
    void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child) override
    {
        // Un clip nuevo en la pista, o un efecto que entra antes del punto de congelación
        if (te::Clip::isClipState (child) || child.hasType (te::IDs::PLUGIN))
            checkAddedOrRemoved (parent, child);
        else
            check (parent);
    }

    void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int) override
    {
        if (te::Clip::isClipState (child) || child.hasType (te::IDs::PLUGIN))
            checkAddedOrRemoved (parent, child);
        else
            check (parent);
    }

    void checkAddedOrRemoved (juce::ValueTree& parent, juce::ValueTree& child)
    {
        if (busy > 0 || juce::Time::getMillisecondCounter() < ignoreUntil)
            return;

        if (child.hasType (te::IDs::PLUGIN) && child[te::IDs::type].toString() == te::FreezePointPlugin::xmlTypeName)
            return;

        if (parent.hasType (te::IDs::TRACK))
        {
            const auto id = te::EditItemID::fromID (parent);

            if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (*owner.edit, id)))
            {
                if (t->isFrozen (te::Track::individualFreeze))
                {
                    toUnfreeze.addIfNotAlreadyThere (id);
                    triggerAsyncUpdate();
                }
            }

            return;
        }

        check (parent);
    }

    void handleAsyncUpdate() override
    {
        // Sin anidar (una ventana modal de la interfaz podría volver a llamar aquí)
        if (handling || owner.edit == nullptr)
            return;

        const juce::ScopedValueSetter<bool> svs (handling, true);
        auto ids = toUnfreeze;
        toUnfreeze.clear();
        juce::StringArray names;

        for (auto id : ids)
        {
            if (auto* t = te::findTrackForID (*owner.edit, id))
            {
                if (isFrozen (*t))
                {
                    owner.setFrozen (*t, false);
                    names.add (t->getName());
                }
            }
        }

        // El aviso, ya fuera de aquí: la interfaz no debe bloquear (ni borrar este vigilante) mientras se descongela
        if (! names.isEmpty() && owner.onTrackAutoUnfrozen)
            owner.onTrackAutoUnfrozen (names.joinIntoString (txt ("», «")));
    }

    bool handling = false;
};

void AudioEngine::flushPendingUnfreezes()
{
    if (freezeWatcher != nullptr)
        freezeWatcher->flush();
}

bool AudioEngine::canFreeze (te::Track& t)
{
    const auto kind = getTrackKind (t);
    return dynamic_cast<te::AudioTrack*> (&t) != nullptr && (kind == TrackKind::instrument || kind == TrackKind::audio);
}

bool AudioEngine::isFrozen (const te::Track& t)
{
    if (auto* at = dynamic_cast<const te::AudioTrack*> (&t))
        return at->isFrozen (te::Track::individualFreeze);

    return false;
}

juce::String AudioEngine::setFrozen (te::Track& track, bool shouldBeFrozen)
{
    auto* at = dynamic_cast<te::AudioTrack*> (&track);

    if (at == nullptr || ! canFreeze (track))
        return txt ("Only audio and instrument tracks can be frozen.");

    if (isFrozen (track) == shouldBeFrozen)
        return {};

    if (shouldBeFrozen)
    {
        if (at->getClips().isEmpty())
            return txt ("Cannot freeze an empty track.");

        if (at->getOutput().getDestinationTrack() != nullptr)
            return txt ("This track feeds an aux or stack. Freeze the destination track instead.");

        if (edit->getTransport().isRecording())
            return txt ("Cannot freeze while recording.");
    }

    // Se renderiza con el transporte parado; si sonaba, vuelve a sonar después
    auto& transport = edit->getTransport();
    const bool wasPlaying = transport.isPlaying();
    const auto position = transport.getPosition();

    if (wasPlaying)
        transport.stop (false, false);

    if (freezeWatcher != nullptr)
    {
        ++freezeWatcher->busy;
        freezeWatcher->ignoreForAWhile();
    }

    const auto result = at->setFrozen (shouldBeFrozen, te::Track::individualFreeze);

    if (freezeWatcher != nullptr)
    {
        --freezeWatcher->busy;
        freezeWatcher->ignoreForAWhile();
    }

    if (wasPlaying)
    {
        transport.setPosition (position);
        transport.play (false);
    }

    if (result.failed())
        return txt ("Could not freeze “") + track.getName() + txt ("”: ") + result.getErrorMessage();

    if (shouldBeFrozen && ! isFrozen (track))
        return txt ("Could not freeze “") + track.getName() + txt ("”. Render produced silence.");

    return {};
}

juce::File AudioEngine::getProcessedFolder() const
{
    if (edit == nullptr || untitled || ! edit->editFileRetriever)
        return {};

    auto project = edit->editFileRetriever();

    if (project == juce::File())
        return {};

    return project.getParentDirectory().getChildFile (project.getFileNameWithoutExtension() + " - Audio").getChildFile ("Procesado");
}

void AudioEngine::unfreezeMissingFiles()
{
    // Proyecto movido sin su carpeta de audio (o archivo borrado): la pista vuelve a sonar en directo
    for (auto* t : te::getAudioTracks (*edit))
        if (t->isFrozen (te::Track::individualFreeze) && ! te::TemporaryFileManager::getFreezeFileForTrack (*t).existsAsFile())
            (void) t->setFrozen (false, te::Track::individualFreeze);
}

AudioEngine::CpuReport AudioEngine::getCpuReport() const
{
    CpuReport r;

    if (edit == nullptr)
        return r;

    r.deviceLoad = engine.getDeviceManager().getCpuUsage();

    auto addRow = [&r] (const juce::String& name, te::PluginList& list, bool frozen)
    {
        CpuReport::Row row;
        row.name = name;
        row.frozen = frozen;

        for (auto* p : list)
        {
            if (dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr || dynamic_cast<te::LevelMeterPlugin*> (p) != nullptr
                 || dynamic_cast<te::FreezePointPlugin*> (p) != nullptr)
                continue;

            const double load = p->isEnabled() && ! p->isFrozen() ? p->getCpuUsage() : 0.0;
            row.plugins.push_back ({ p->getName(), load });
            row.load += load;
        }

        std::sort (row.plugins.begin(), row.plugins.end(), [] (auto& a, auto& b) { return a.load > b.load; });
        r.total += row.load;
        r.rows.push_back (std::move (row));
    };

    for (auto* t : getTracks())
        addRow (t->getName(), t->pluginList, isFrozen (*t));

    addRow (txt ("Master"), edit->getMasterPluginList(), false);

    std::stable_sort (r.rows.begin(), r.rows.end(), [] (auto& a, auto& b) { return a.load > b.load; });
    return r;
}

juce::File AudioEngine::getRecordingsFolder() const
{
    if (edit == nullptr || untitled || ! edit->editFileRetriever)
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (appFolderName()).getChildFile ("Grabaciones");

    auto project = edit->editFileRetriever();
    return project.getParentDirectory().getChildFile (project.getFileNameWithoutExtension() + " - Audio");
}

void AudioEngine::recordingStarted()
{
    clipsBeforeRecording.clear();
    recordingTrackIDs.clear();

    for (auto* track : getRecordTargets())
    {
        recordingTrackIDs.add (track->itemID);

        for (auto* c : track->getClips())
            clipsBeforeRecording.add (c->itemID);
    }
}

void AudioEngine::finishAudioRecording (te::AudioTrack& track)
{
    juce::Array<te::WaveAudioClip*> newClips, oldClips;

    for (auto* c : track.getClips())
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
            (clipsBeforeRecording.contains (c->itemID) ? oldClips : newClips).add (wc);

    for (auto* nc : newClips)
    {
        if (nc->getName().contains ("Recording"))
            nc->setName (nc->getName().replace ("Recording", txt ("Recording")));

        // Grabación en ciclo: Tracktion deja una toma por vuelta (de proyecto); pasan a tomas de Valley S.
        juce::Array<juce::File> files;
        auto tracktionTakes = nc->state.getChildWithName (te::IDs::TAKES);

        for (auto t : tracktionTakes)
        {
            auto f = te::SourceFileReference::findFileFromString (*edit, t.getProperty (te::IDs::source).toString());

            if (f.existsAsFile())
                files.addIfNotAlreadyThere (f);
        }

        if (tracktionTakes.isValid())
            nc->state.removeChild (tracktionTakes, nullptr);

        if (files.isEmpty())
            files.add (nc->getSourceFileReference().getFile());

        // Ruta completa: si luego se guarda el proyecto en otra carpeta, el audio se sigue encontrando
        nc->getSourceFileReference().setToFile (files.getLast(), te::SourceFileReference::PathStyle::alwaysAbsolute, false);

        const auto range = nc->getPosition().time;

        if (files.size() > 1)
            for (int i = 0; i < files.size(); ++i)
                ClipHelpers::addAudioTake (*nc, files[i], range, i == files.size() - 1);

        if (recordSettings.mode != RecordMode::takes)
            continue;

        // Toma nueva de un clip que ya estaba ahí (carpeta de tomas, como en Logic)
        te::WaveAudioClip* target = nullptr;
        double bestOverlap = 0.0;

        for (auto* old : oldClips)
        {
            const auto overlap = old->getPosition().time.getIntersectionWith (range).getLength().inSeconds();

            if (overlap > bestOverlap)
            {
                bestOverlap = overlap;
                target = old;
            }
        }

        if (target == nullptr)
            continue;

        if (ClipHelpers::getNumTakes (*target) == 0)
        {
            // La grabación de antes pasa a ser la toma 1
            const auto keepRange = target->getPosition().time;
            const auto keepFile = target->getSourceFileReference().getFile();
            target->state.removeChild (target->state.getChildWithName ("VALLEYTAKES"), nullptr);
            ClipHelpers::addAudioTake (*target, keepFile, keepRange, false);
        }

        for (int i = 0; i < files.size(); ++i)
            ClipHelpers::addAudioTake (*target, files[i], range, i == files.size() - 1);

        nc->removeFromParent();
    }
}

void AudioEngine::recordingFinished()
{
    for (auto* t : getTracks())
        if (recordingTrackIDs.contains (t->itemID))
            finishTrackRecording (*t);
}

void AudioEngine::finishTrackRecording (te::AudioTrack& trackRef)
{
    auto* track = &trackRef;
    finishAudioRecording (*track);

    // Separa los clips nuevos de los que ya estaban
    juce::Array<te::MidiClip*> newClips, oldClips;

    for (auto* c : track->getClips())
        if (auto* mc = dynamic_cast<te::MidiClip*> (c))
            (clipsBeforeRecording.contains (c->itemID) ? oldClips : newClips).add (mc);

    // Nombres en español
    for (auto* c : newClips)
        if (c->getName().contains ("Recording"))
            c->setName (c->getName().replace ("Recording", txt ("Recording")));

    if (recordSettings.mode != RecordMode::takes)
        return;

    // Cada clip nuevo que pisa a uno anterior se convierte en una toma de ese clip
    for (auto* newClip : newClips)
    {
        auto newRange = newClip->getEditTimeRange();
        te::MidiClip* target = nullptr;
        double bestOverlap = 0.0;

        for (auto* old : oldClips)
        {
            auto overlap = old->getEditTimeRange().getIntersectionWith (newRange).getLength().inSeconds();

            if (overlap > bestOverlap)
            {
                bestOverlap = overlap;
                target = old;
            }
        }

        if (target == nullptr)
            continue;

        // Ajusta el clip existente para que abarque también la toma nueva
        auto oldRange = target->getEditTimeRange();

        if (newRange.getStart() < oldRange.getStart())
            target->extendStart (newRange.getStart());

        if (newRange.getEnd() > oldRange.getEnd())
            target->setEnd (newRange.getEnd(), true);

        int numNewTakes = juce::jmax (1, newClip->getNumTakes (false));

        for (int i = 0; i < numNewTakes; ++i)
        {
            auto seq = ClipHelpers::takeToSequence (*newClip, i);
            target->addTake (seq, te::MidiList::NoteAutomationType::none);
        }

        ClipHelpers::setCurrentTake (*target, ClipHelpers::getNumTakes (*target) - 1);
        newClip->removeFromParent();
    }
}

void AudioEngine::timerCallback()
{
    if (edit == nullptr)
        return;

    // Crossfades: los que ya no cuadran (clip borrado o movido por otra vía, cambio de tempo) vuelven a su corte
    if (++fadeCheckCounter >= 4)
    {
        fadeCheckCounter = 0;

        if (! edit->getTransport().isRecording() && fades::validate (*edit) && onTracksChanged)
            tracksChanged();
    }

    // Comps: después de deshacer, abrir un proyecto o editar las tomas, el clip vuelve a sonar como su comp
    if (! comp::isEditing() && ++compCheckCounter >= 4)
    {
        compCheckCounter = 0;

        for (auto* t : getTracks())
            for (auto* c : t->getClips())
                if (comp::getNumComps (*c) > 0 && ! edit->getTransport().isRecording())
                {
                    comp::followClipMove (*c);

                    if (comp::needsRealise (*c))
                        comp::realise (*c);
                }
    }

    // Detecta el inicio y el final de cada grabación
    bool rec = edit->getTransport().isRecording();

    if (rec && ! wasRecording)
        recordingStarted();

    if (! rec && wasRecording && ! edit->getTransport().isRecordingStopping())
    {
        // Damos un momento a Tracktion para crear los clips grabados
        juce::Timer::callAfterDelay (250, [this] { recordingFinished(); });
    }

    if (! edit->getTransport().isRecordingStopping())
        wasRecording = rec;

    // ¿Algún plugin externo ha fallado? (queda desactivado; se avisa una vez)
    checkCrashedPlugins();

    // Pistas que aparecen o desaparecen sin pasar por aquí (deshacer, rehacer…): la interfaz se rehace
    {
        const auto sig = computeTrackListSignature();

        if (sig != trackListSignature)
        {
            const bool first = trackListSignature == 0;
            trackListSignature = sig;

            if (! first && onTracksChanged)
                onTracksChanged();
        }
    }

    // Los teclados MIDI se pueden conectar con la app abierta: los enganchamos solos
    if (++timerTicks % 10 == 0)
    {
        connectMidiInputs();

        // Re-Pitch: si cambia el tempo del proyecto, el tono de esos clips cambia con él
        for (auto* t : getTracks())
            for (auto* c : t->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                    ClipHelpers::updateRepitch (*ac);
    }

    // Autoguardado: 30 segundos después del primer cambio sin autoguardar
    if (firstUnsavedChange != 0 && juce::Time::getMillisecondCounter() - firstUnsavedChange >= 30000)
    {
        firstUnsavedChange = 0;
        autosaveNow();
    }
}

//==============================================================================
void AudioEngine::setEngineTuning (const EngineTuning& t, bool save)
{
    tuning = t;
    te::EditPlaybackContext::setThreadPoolStrategy (t.threadStrategy >= 0 ? t.threadStrategy
                                                                          : (int) tracktion::graph::ThreadPoolStrategy::lightweightSemHybrid);

    if (auto* b = dynamic_cast<ValleyEngineBehaviour*> (&engine.getEngineBehaviour()))
        b->audioCpus = juce::jmax (0, t.cpus);

    // La forma de repartir el trabajo se elige al preparar la reproducción: se rehace
    if (edit != nullptr)
    {
        auto& tc = edit->getTransport();
        const bool wasPlaying = tc.isPlaying() && ! tc.isRecording();
        const auto position = tc.getPosition();

        if (! tc.isRecording())
        {
            if (wasPlaying)
                tc.stop (false, true);

            tc.freePlaybackContext();
            tc.ensureContextAllocated();
            tc.setPosition (position);

            if (wasPlaying)
                tc.play (false);
        }
    }

    if (save && settingsFile != nullptr)
    {
        settingsFile->setValue ("engineThreadStrategy", t.threadStrategy);
        settingsFile->setValue ("engineCpus", t.cpus);
        settingsFile->saveIfNeeded();
    }
}

juce::uint64 AudioEngine::computeTrackListSignature() const
{
    juce::uint64 sig = 1469598103934665603ull;   // FNV-1a de los identificadores, en orden

    if (edit != nullptr)
        for (auto* t : te::getAllTracks (*edit))
            sig = (sig ^ t->itemID.getRawID()) * 1099511628211ull;

    return sig;
}

void AudioEngine::tracksChanged()
{
    trackListSignature = computeTrackListSignature();

    if (onTracksChanged)
        onTracksChanged();
}

void AudioEngine::checkCrashedPlugins()
{
    // Solo se mira si ha habido algún fallo nuevo (el contador lo sube el plugin al fallar)
    const int count = te::ExternalPlugin::valleyCrashCount.load();

    if (edit == nullptr || count == lastCrashCount)
        return;

    lastCrashCount = count;

    for (auto* p : GuestHost::all (*edit))
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            if (ext->hasCrashed() && reportedCrashes.insert (ext->itemID.getRawID()).second)
            {
                juce::String trackName;

                if (auto* t = ext->getOwnerTrack())
                    trackName = t->getName();

                const auto name = ext->getName();
                crashedPlugins.add (name + (trackName.isNotEmpty() ? " (" + trackName + ")" : juce::String()));
                std::cout << "Plug-in disabled after a crash: " << name << " in " << trackName
                          << fmt (" (code 0x%08X)", (unsigned int) ext->getCrashCode()) << std::endl;

                if (onPluginCrashed)
                    onPluginCrashed (name, trackName);
            }
}

//==============================================================================
double AudioEngine::getBpm() const
{
    if (auto* t = edit->tempoSequence.getTempo (0))
        return t->getBpm();

    return 120.0;
}

void AudioEngine::setBpm (double bpm)
{
    // Con cambios de tempo, se cambia el tramo donde está el cursor
    auto& ts = edit->tempoSequence;

    if (ts.getNumTempos() > 1)
        ts.getTempoAt (edit->getTransport().getPosition()).setBpm (juce::jlimit (20.0, 300.0, bpm));
    else if (auto* t = ts.getTempo (0))
        t->setBpm (juce::jlimit (20.0, 300.0, bpm));
}

double AudioEngine::getCurrentBpm() const
{
    return edit->tempoSequence.getBpmAt (edit->getTransport().getPosition());
}

bool AudioEngine::isMetronomeOn() const        { return edit->clickTrackEnabled.get(); }
void AudioEngine::setMetronomeOn (bool on)     { edit->clickTrackEnabled = on; }

juce::String AudioEngine::getTimeSignature() const
{
    if (auto* ts = edit->tempoSequence.getTimeSig (0))
        return ts->getStringTimeSig();

    return "4/4";
}

void AudioEngine::setTimeSignature (const juce::String& s)
{
    if (auto* ts = edit->tempoSequence.getTimeSig (0))
    {
        edit->getUndoManager().beginNewTransaction (txt ("Change Time Signature"));
        ts->setStringTimeSig (s);
    }
}

//==============================================================================
namespace
{
    // Parámetros automatizables de una pista, en orden estable (plugin a plugin)
    std::vector<std::pair<te::Plugin*, juce::Array<te::AutomatableParameter*>>> getTrackParams (te::AudioTrack& t)
    {
        std::vector<std::pair<te::Plugin*, juce::Array<te::AutomatableParameter*>>> result;

        for (auto* p : GuestHost::with (t.pluginList.getPlugins()))
            result.push_back ({ p, p->getAutomatableParameters() });

        return result;
    }
}

void AudioEngine::removeAutomation (te::AudioTrack& track, te::BeatRange range)
{
    auto timeRange = edit->tempoSequence.toTime (range);

    for (auto& [plugin, params] : getTrackParams (track))
        for (auto* param : params)
            if (param->getCurve().getNumPoints() > 0)
                param->getCurve().removePoints (te::EditTimeRange (timeRange), &edit->getUndoManager());
}

void AudioEngine::transferAutomation (te::AudioTrack& source, te::BeatRange sourceRange,
                                      te::AudioTrack& dest, double deltaBeats, bool copy)
{
    auto& tempo = edit->tempoSequence;
    auto* um = &edit->getUndoManager();
    auto srcTime = tempo.toTime (sourceRange);
    auto destRange = te::BeatRange (sourceRange.getStart() + te::BeatDuration::fromBeats (deltaBeats), sourceRange.getLength());
    auto destTime = tempo.toTime (destRange);

    // Si el origen tiene envolventes de clip, el destino también las necesita
    if (&source != &dest && isAudioTrack (dest))
    {
        for (auto* p : source.pluginList.getPlugins())
        {
            if (p->state.hasProperty ("valleyRole"))
            {
                ensureClipEnvelopePlugins (dest);
                break;
            }
        }
    }

    auto srcParams = getTrackParams (source);
    auto dstParams = getTrackParams (dest);

    for (size_t pi = 0; pi < srcParams.size(); ++pi)
    {
        auto* srcPlugin = srcParams[pi].first;

        // El plugin equivalente en la pista de destino (mismo tipo, mismo orden)
        te::Plugin* dstPlugin = nullptr;
        juce::Array<te::AutomatableParameter*> dstList;

        if (&source == &dest)
        {
            dstPlugin = srcPlugin;
            dstList = srcParams[pi].second;
        }
        else
        {
            // Mismo tipo y mismo orden entre los de ese tipo (p. ej. el 2º VolumeAndPan con el 2º)
            int ordinal = 0;

            for (size_t k = 0; k < pi; ++k)
                if (srcParams[k].first->getPluginType() == srcPlugin->getPluginType())
                    ++ordinal;

            int seen = 0;

            for (auto& [p, list] : dstParams)
            {
                if (p->getPluginType() == srcPlugin->getPluginType() && seen++ == ordinal)
                {
                    dstPlugin = p;
                    dstList = list;
                    break;
                }
            }
        }

        auto& srcList = srcParams[pi].second;

        for (int i = 0; i < srcList.size(); ++i)
        {
            auto& srcCurve = srcList[i]->getCurve();

            if (srcCurve.getNumPoints() == 0)
                continue;

            // Puntos del tramo de origen
            struct Pt { double beat; float value, curve; };
            std::vector<Pt> pts;

            for (int k = 0; k < srcCurve.getNumPoints(); ++k)
            {
                auto t = srcCurve.getPointTime (k);

                if (t >= srcTime.getStart() && t < srcTime.getEnd())
                    pts.push_back ({ tempo.toBeats (t).inBeats(), srcCurve.getPointValue (k), srcCurve.getPointCurve (k) });
            }

            if (pts.empty())
                continue;

            if (! copy)
                srcCurve.removePoints (te::EditTimeRange (srcTime), um);

            if (dstPlugin == nullptr)
                continue;

            // El mismo mando: los de Grillo y compañía se crean al usarlos, así que no van siempre en el mismo orden
            auto* dstParam = i < dstList.size() ? dstList[i] : nullptr;

            if (auto* catalogue = dynamic_cast<ParameterCatalogue*> (dstPlugin))
                dstParam = catalogue->useParameter (srcList[i]->paramID);

            if (dstParam == nullptr)
                continue;

            auto& dstCurve = dstParam->getCurve();
            dstCurve.removePoints (te::EditTimeRange (destTime), um);

            for (auto& pt : pts)
                dstCurve.addPoint (tempo.toTime (te::BeatPosition::fromBeats (pt.beat + deltaBeats)), pt.value, pt.curve, um);
        }
    }
}

bool AudioEngine::isCycleOn() const            { return edit->getTransport().looping.get(); }
void AudioEngine::setCycleOn (bool on)         { edit->getTransport().looping = on; }

te::BeatRange AudioEngine::getCycleRange() const
{
    return edit->tempoSequence.toBeats (edit->getTransport().getLoopRange());
}

void AudioEngine::setCycleRange (te::BeatRange r)
{
    if (r.getLength() < te::BeatDuration::fromBeats (1.0 / 64.0))   // cualquier longitud útil
        return;

    edit->getTransport().setLoopRange (edit->tempoSequence.toTime (r));
}

//==============================================================================
void AudioEngine::refreshAudioReport()
{
    audioReport = describeCurrentDevice (getDeviceManager());
}

AudioDeviceReport AudioEngine::repairAudio()
{
    audioReport = findWorkingAudioSetup (getDeviceManager());

    if (audioReport.ok)
        engine.getDeviceManager().saveSettings();

    return audioReport;
}

}
