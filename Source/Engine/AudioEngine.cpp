#include "AudioEngine.h"
#include "Effects/Effects.h"
#include "Stretch/Transients.h"

namespace valley
{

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
    //  Beats    -> SoundTouch normal (ventanas cortas: respeta mejor los golpes)
    //  Tones    -> SoundTouch alta calidad (voces, bajos, instrumentos solistas)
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
            default:                    p.mode = valley::stretch::modeComplexPro; break;
        }

        return p;
    }

    namespace
    {
        const juce::Identifier takesID ("VALLEYTAKES"), takeID ("TAKE"), currentTakeID ("valleyTake");

        juce::ValueTree audioTakes (te::Clip& c)   { return c.state.getChildWithName (takesID); }
    }

    int getNumTakes (te::Clip& c)
    {
        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
            return mc->hasAnyTakes() ? mc->getNumTakes (false) : 0;

        const int n = audioTakes (c).getNumChildren();
        return n > 1 ? n : 0;
    }

    int getCurrentTake (te::Clip& c)
    {
        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
            return mc->getCurrentTake();

        return juce::jlimit (0, juce::jmax (0, audioTakes (c).getNumChildren() - 1), (int) c.state.getProperty (currentTakeID, 0));
    }

    juce::String getTakeName (te::Clip& c, int i)
    {
        auto t = audioTakes (c).getChild (i);
        return txt ("Toma ") + juce::String (i + 1)
             + (t.isValid() ? txt ("  ·  ") + juce::File (t.getProperty ("file").toString()).getFileNameWithoutExtension() : juce::String());
    }

    void setCurrentTake (te::Clip& c, int i)
    {
        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            mc->setCurrentTake (i);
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
        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            mc->clearTakes();
            return;
        }

        c.state.removeChild (audioTakes (c), &c.edit.getUndoManager());
        c.state.removeProperty (currentTakeID, &c.edit.getUndoManager());
    }

    bool supportsAudioGroove (te::AudioClipBase& c)
    {
        const auto m = getWarpMode (c);
        return c.getAutoTempo() && (m == WarpMode::beats || m == WarpMode::texture || m == WarpMode::complexPro);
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
            case WarpMode::tones:    c.setTimeStretchMode (te::TimeStretcher::soundtouchBetter); break;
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
/** Pasa las notas del teclado en pantalla al dispositivo MIDI virtual de Valley S. */
class AudioEngine::KeyboardForwarder  : private juce::MidiKeyboardState::Listener
{
public:
    KeyboardForwarder (AudioEngine& o) : owner (o)    { owner.keyboardState.addListener (this); }
    ~KeyboardForwarder() override                     { owner.keyboardState.removeListener (this); }

private:
    AudioEngine& owner;

    void send (const juce::MidiMessage& m)
    {
        for (auto& d : owner.engine.getDeviceManager().getMidiInDevices())
        {
            if (d != nullptr && d->getName() == virtualKeyboardName)
            {
                d->handleIncomingMidiMessage (m, d->getMPESourceID());
                return;
            }
        }
    }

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
    auto& dm = engine.getDeviceManager();

    loadSettings();

    // Efectos propios de Valley S.
    fx::registerEffects (engine);
    midiActivity = std::make_unique<MidiActivity>();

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
    valley::stretch::TransientCache::getInstance().stopAll();   // los análisis usan nuestro motor
    saveSettings();
    undoWatcher.reset();
    getSessionLockFile().deleteFile();   // cierre normal: no hubo cuelgue
    keyboardForwarder.reset();

    if (edit != nullptr)
        edit->getTransport().stop (false, true);

    edit.reset();
    engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
}

//==============================================================================
void AudioEngine::loadSettings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Valley S";
    o.filenameSuffix = ".settings";
    o.folderName = "Valley S";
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
                .getChildFile ("Valley S").getChildFile ("Proyectos");
    f.createDirectory();
    return f;
}

juce::File AudioEngine::createUntitledFile() const
{
    auto dir = engine.getTemporaryFileManager().getTempDirectory();
    dir.createDirectory();
    return dir.getNonexistentChildFile ("Sin titulo", projectExtension, false);
}

juce::String AudioEngine::getProjectName() const
{
    if (edit == nullptr || untitled)
        return txt ("Sin título");

    return edit->editFileRetriever().getFileNameWithoutExtension();
}

bool AudioEngine::hasUnsavedChanges() const
{
    return edit != nullptr && edit->hasChangedSinceSaved();
}

void AudioEngine::newProject()
{
    auto file = createUntitledFile();
    setEdit (te::createEmptyEdit (engine, file), true);
}

bool AudioEngine::openProject (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    auto loaded = te::loadEditFromFile (engine, file);

    if (loaded == nullptr)
        return false;

    setEdit (std::move (loaded), false);
    addToRecent (file);
    return true;
}

bool AudioEngine::saveProject (std::function<void (bool)> onDone)
{
    if (edit == nullptr || untitled)
        return false;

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
    edit->editFileRetriever = [file] { return file; };
    untitled = false;
    addToRecent (file);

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
             .getChildFile ("Valley S").getChildFile ("Autoguardado");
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
        result.add ({ f, info[0].isNotEmpty() ? info[0] : txt ("Sin título"), f.getLastModificationTime(),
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

    auto loaded = te::loadEditFromFile (engine, copy);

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

    edit = std::move (newEdit);
    untitled = isUntitledProject;
    wasRecording = false;
    firstUnsavedChange = 0;
    selectedTrackID = {};

    auto file = edit->editFileRetriever ? edit->editFileRetriever() : juce::File();
    edit->editFileRetriever = [file] { return file; };

    prepareEdit();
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
        if (isAudioTrack (*track))
            continue;   // las pistas de audio no llevan sinte

        if (track->getName().isEmpty() || track->getName().startsWith ("Track"))
            track->setName (txt ("Sinte ") + juce::String (n));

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
    if (t == nullptr || t->itemID == selectedTrackID)
        return;

    keyboardState.allNotesOff (0);   // evita notas colgadas en la pista anterior
    selectedTrackID = t->itemID;
    connectMidiInputs();

    if (onTracksChanged)
        onTracksChanged();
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
    edit->getUndoManager().beginNewTransaction (txt ("Añadir pista"));

    auto newTrack = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, tracks.getLast()), nullptr);

    if (newTrack == nullptr)
        return nullptr;

    newTrack->setName (txt ("Sinte ") + juce::String (tracks.size() + 1));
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
    edit->getUndoManager().beginNewTransaction (txt ("Añadir pista de audio"));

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

    p.parameterChangeGestureBegin();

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

    for (auto* p : track.pluginList.getPlugins())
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

    if (role == "clipGain")   return isPan ? txt ("Clip: panorama") : txt ("Clip: ganancia");
    if (role == "clipPitch")  return txt ("Clip: transposición");

    if (dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr)
        return isPan ? txt ("Pista: panorama") : txt ("Pista: volumen");

    static const std::pair<const char*, const char*> names[] = {
        { "filterFreq", "Corte del filtro" }, { "filterResonance", "Resonancia" },
        { "ampAttack", "Ataque" }, { "ampDecay", "Caída" }, { "ampSustain", "Sostén" }, { "ampRelease", "Liberación" },
        { "reverbMix", "Reverb" }, { "delayMix", "Delay" }, { "chorusMix", "Chorus" }, { "distortion", "Distorsión" },
        { "masterLevel", "Nivel del sinte" } };

    for (auto& [k, v] : names)
        if (param.paramID == k)
            return p->getName() + ": " + txt (v);

    return p->getName() + ": " + param.getParameterName();
}

//==============================================================================
juce::Array<te::Plugin*> AudioEngine::getEffects (te::PluginList& list)
{
    juce::Array<te::Plugin*> result;

    for (auto* p : list.getPlugins())
        if (dynamic_cast<fx::Effect*> (p) != nullptr)
            result.add (p);

    return result;
}

namespace
{
    /** Dónde va un efecto nuevo: justo antes del fader (el último VolumeAndPan sin papel especial). */
    int effectInsertIndex (te::PluginList& list)
    {
        auto plugins = list.getPlugins();

        for (int i = plugins.size(); --i >= 0;)
            if (auto* vp = dynamic_cast<te::VolumeAndPanPlugin*> (plugins[i].get()))
                if (vp->state.getProperty ("valleyRole").toString().isEmpty())
                    return i;

        for (int i = 0; i < plugins.size(); ++i)
            if (dynamic_cast<te::LevelMeterPlugin*> (plugins[i].get()) != nullptr)
                return i;

        return plugins.size();
    }
}

te::Plugin* AudioEngine::addEffect (te::PluginList& list, const juce::String& xmlType)
{
    edit->getUndoManager().beginNewTransaction (txt ("Añadir efecto"));
    auto plugin = edit->getPluginCache().createNewPlugin (xmlType, {});

    if (plugin == nullptr)
        return nullptr;

    list.insertPlugin (plugin, effectInsertIndex (list), nullptr);

    if (onEffectsChanged)
        onEffectsChanged();

    return plugin.get();
}

void AudioEngine::removeEffect (te::Plugin& p)
{
    edit->getUndoManager().beginNewTransaction (txt ("Quitar efecto"));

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
    edit->getUndoManager().beginNewTransaction (txt ("Mover efecto"));
    auto plugins = list->getPlugins();
    const int target = plugins.indexOf (te::Plugin::Ptr (effects[j]));
    te::Plugin::Ptr keep (&p);
    p.removeFromParent();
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
    if (auto* ctx = edit->getCurrentPlaybackContext())
        return &ctx->masterLevels;

    return nullptr;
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
    edit->getUndoManager().beginNewTransaction (txt ("Borrar pista"));

    bool wasSelected = (t->itemID == selectedTrackID);
    edit->deleteTrack (t);

    if (wasSelected)
        if (auto* first = getTracks().getFirst())
            selectedTrackID = first->itemID;

    connectMidiInputs();

    if (onTracksChanged)
        onTracksChanged();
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
    const bool audioTrack = isAudioTrack (*track);
    const auto chosenInput = getChosenAudioInput();

    // Entradas de audio: solo la elegida, y solo hacia una pista de audio seleccionada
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

    for (auto* instance : edit->getAllInputDevices())
    {
        auto& dev = instance->getInputDevice();

        if (dev.getDeviceType() != te::InputDevice::waveDevice)
            continue;

        const bool wanted = audioTrack && dev.getName() == chosenInput;
        auto targets = instance->getTargets();

        if (wanted)
        {
            if (targets.size() != 1 || targets.getFirst() != track->itemID)
            {
                for (auto t : targets)
                    [[maybe_unused]] auto r = instance->removeTarget (t, nullptr);

                [[maybe_unused]] auto res = instance->setTarget (track->itemID, true, nullptr);
                changed = true;
            }

            if (! instance->isRecordingEnabled (track->itemID))
                instance->setRecordingEnabled (track->itemID, true);
        }
        else if (! targets.isEmpty())
        {
            for (auto t : targets)
                [[maybe_unused]] auto r = instance->removeTarget (t, nullptr);

            changed = true;
        }
    }

    // Y las MIDI se conectan (armadas para grabar) a la pista seleccionada si es de instrumento
    for (auto* instance : edit->getAllInputDevices())
    {
        if (! isMidiInstance (*instance))
            continue;

        if (audioTrack)
        {
            auto targets = instance->getTargets();

            if (targets.contains (track->itemID))
            {
                [[maybe_unused]] auto r = instance->removeTarget (track->itemID, nullptr);
                changed = true;
            }

            continue;
        }

        auto targets = instance->getTargets();

        if (targets.size() != 1 || targets.getFirst() != track->itemID)
        {
            [[maybe_unused]] auto res = instance->setTarget (track->itemID, true, nullptr);
            changed = true;
        }

        if (! instance->isRecordingEnabled (track->itemID))
            instance->setRecordingEnabled (track->itemID, true);
    }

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
        const auto mask = folder.getChildFile ("%track%_Toma_%take%").getFullPathName();

        if (d->getFilenameMask() != mask)
            d->setFilenameMask (mask);
    }

    t.record (false);
}

juce::File AudioEngine::getRecordingsFolder() const
{
    if (edit == nullptr || untitled || ! edit->editFileRetriever)
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Valley S").getChildFile ("Grabaciones");

    auto project = edit->editFileRetriever();
    return project.getParentDirectory().getChildFile (project.getFileNameWithoutExtension() + " - Audio");
}

void AudioEngine::recordingStarted()
{
    clipsBeforeRecording.clear();
    recordingTrackID = {};

    if (auto* track = getSelectedTrack())
    {
        recordingTrackID = track->itemID;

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
            nc->setName (nc->getName().replace ("Recording", txt ("Grabación")));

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
    te::AudioTrack* track = nullptr;

    for (auto* t : getTracks())
        if (t->itemID == recordingTrackID)
            track = t;

    if (track == nullptr)
        return;

    finishAudioRecording (*track);

    // Separa los clips nuevos de los que ya estaban
    juce::Array<te::MidiClip*> newClips, oldClips;

    for (auto* c : track->getClips())
        if (auto* mc = dynamic_cast<te::MidiClip*> (c))
            (clipsBeforeRecording.contains (c->itemID) ? oldClips : newClips).add (mc);

    // Nombres en español
    for (auto* c : newClips)
        if (c->getName().contains ("Recording"))
            c->setName (c->getName().replace ("Recording", txt ("Grabación")));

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

        target->setCurrentTake (target->getNumTakes (false) - 1);
        newClip->removeFromParent();
    }
}

void AudioEngine::timerCallback()
{
    if (edit == nullptr)
        return;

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
double AudioEngine::getBpm() const
{
    if (auto* t = edit->tempoSequence.getTempo (0))
        return t->getBpm();

    return 120.0;
}

void AudioEngine::setBpm (double bpm)
{
    if (auto* t = edit->tempoSequence.getTempo (0))
        t->setBpm (juce::jlimit (20.0, 300.0, bpm));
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
        edit->getUndoManager().beginNewTransaction (txt ("Cambiar compás"));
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

        for (auto* p : t.pluginList.getPlugins())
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

            if (dstPlugin == nullptr || i >= dstList.size())
                continue;

            auto& dstCurve = dstList[i]->getCurve();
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
