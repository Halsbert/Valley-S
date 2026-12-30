#include "ChameleonEditor.h"
#include "ChameleonView.h"
#include "UI/ComputerKeyboard.h"
#include "UI/Origin2/OriginEditor.h"

namespace valley::chameleon::ui
{
namespace
{
    constexpr int top = 52, voiceY = 470, voiceHeight = 86, lowY = voiceY + voiceHeight + 6;
    const juce::Rectangle<int> filterBox { 8, lowY, 276, Canvas::height - lowY - 8 }, envBox { 290, lowY, 300, filterBox.getHeight() }, lfoBox { 596, lowY, 226, filterBox.getHeight() }, matrixBox { 828, lowY, 364, filterBox.getHeight() };

    double noteFrom (const juce::String& text, double fallback)
    {
        const auto r = readName (text.trim().toStdString());
        // En pantalla las notas se escriben como en el resto de Valley; readName las lee con C4 = 60
        if (r.note >= 0) return r.note + (60 - (fx::noteName (60).getTrailingIntValue() + 1) * 12);
        return text.containsAnyOf ("0123456789") ? text.getDoubleValue() : fallback;
    }
    const Idle noIdle;
    juce::String signedText (double v, int places, const char* unit)     { return (v > 0.04 ? "+" : "") + (places > 0 ? juce::String (v, places) : juce::String (juce::roundToInt (v))) + unit; }
}

Canvas::Canvas (AudioEngine& a, Chameleon& s)  : shared (a, s), animal (shared), wave (shared), map (shared), envelope (shared), filter (shared), lfoView (shared), library (shared, [this] (const juce::File& f) { openFile (f); toHear = true; }, [this] { showLibrary (false); }), keep (&s)
{
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (true);
    shared.onMessage = [this] (const juce::String& t) { say (t); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &animal, &wave, &map, &envelope, &filter, &lfoView }) addAndMakeVisible (c);

    // ── Cabecera
    quickTab = &add<Push> ("Quick", [this] { showQuick (true); });
    mapTab = &add<Push> ("Instrument", [this] { showQuick (false); });
    quickTab->lit = [this] { return shared.program().quick && ! library.isVisible(); };
    mapTab->lit = [this] { return ! shared.program().quick && ! library.isVisible(); };
    quickTab->setTooltip ("One sample: play it, loop it or slice it");
    mapTab->setTooltip ("Many samples mapped across keys and velocities");
    openButton = &add<Push> ("Open...", [this] { showMenu(); });
    libraryButton = &add<Push> ("Library", [this] { showLibrary (! library.isVisible()); });
    libraryButton->lit = [this] { return library.isVisible(); };
    libraryButton->setTooltip ("Free instruments to download, and your own");
    articulation = &add<Choice> ("Articulation", [this] { juce::StringArray l; for (int i = 0; i < lastResult.stems.size(); ++i) l.add (lastResult.stems[i].isEmpty() ? juce::String ("Main") : lastResult.stems[i] + (lastResult.files[(size_t) i] > 0 ? "  (" + juce::String (lastResult.files[(size_t) i]) + ")" : juce::String())); if (lastResult.canSwitch) l.add ("All, with Key Switches"); return l; },
                                 [this] { return lastResult.chosen == Chameleon::allArticulations ? lastResult.stems.size() : lastResult.chosen; }, [this] (int i) { import (lastImport, i >= lastResult.stems.size() ? Chameleon::allArticulations : i); });
    articulation->setTooltip ("This folder has more than one way of playing the instrument: pick which one to map");

    switches = &add<Choice> ("Key Switch", [this] { juce::StringArray l; for (auto& [k, n] : shared.program().switchNames) l.add (fx::noteName (k) + "  " + (n.isEmpty() ? juce::String ("-") : n)); return l; },
                             [this] { int i = 0; const int now = shared.synth.getView().switchNow.load(); for (auto& [k, n] : shared.program().switchNames) { if (k == now) return i; ++i; } return -1; },
                             [this] (int i)
                             {
                                 auto it = shared.program().switchNames.begin();
                                 std::advance (it, i);
                                 shared.reach();
                                 sendLiveMidi (shared.audio, juce::MidiMessage::noteOn (1, it->first, 0.8f));
                                 sendLiveMidi (shared.audio, juce::MidiMessage::noteOff (1, it->first));
                             });
    switches->setTooltip ("The way the instrument is played. The keys marked in gold on the keyboard change it");

    // ── Zonas
    const auto zoneField = [this] (const juce::String& name, double low, double high, double per, std::function<double (const Zone&)> get, std::function<void (Zone&, double)> set, double plain = 0) -> Field&
    {
        auto& f = add<Field> (name, low, high, per, [this, get] { const auto* z = shared.zone(); return z != nullptr ? get (*z) : 0.0; },
                              [this, set, name] (double v, bool commit) { shared.editZones ([&] (Zone& z) { set (z, v); }, name, commit); });
        f.plain = plain;
        f.say = shared.onMessage;
        f.holding = [this] (bool b) { shared.busy = b; };
        return f;
    };
    // El principio y el final, en tiempo: se arrastran y se escriben
    const auto spotField = [&] (const juce::String& name, bool first) -> Field&
    {
        auto& f = add<Field> (name, 0, 100, 0.05, [this, first]
        {
            const auto s = shared.sample();
            const auto* z = shared.zone();
            return s == nullptr || z == nullptr ? 0.0 : 100.0 * (first ? z->start : z->end > 0 ? juce::jmin (z->end, s->length) : s->length) / s->length;
        }, [this, first] (double v, bool commit)
        {
            const auto s = shared.sample();
            if (s == nullptr) return;
            const int at = juce::roundToInt (v * 0.01 * s->length);
            shared.editZones ([&] (Zone& z)
            {
                const int last = z.end > 0 ? juce::jmin (z.end, s->length) : s->length;
                if (first)  z.start = juce::jlimit (0, juce::jmax (0, last - 64), at);
                else        z.end = at >= s->length ? 0 : juce::jmax (z.start + 64, at);
            }, first ? "Sample Start" : "Sample End", commit);
        });
        f.words = [this] (double v) { const auto s = shared.sample(); const double t = s != nullptr ? v * 0.01 * s->seconds() : 0; return t < 1 ? juce::String (t * 1000, 1) + " ms" : juce::String (t, 3) + " s"; };
        f.parse = [this] (const juce::String& t, double was)
        {
            const auto s = shared.sample();
            if (s == nullptr || ! t.containsAnyOf ("0123456789")) return was;
            const double v = t.replaceCharacter (',', '.').getDoubleValue();
            return 100.0 * (t.containsIgnoreCase ("s") && ! t.containsIgnoreCase ("ms") ? v : v * 0.001) / s->seconds();
        };
        f.plain = first ? 0 : 100;
        f.say = shared.onMessage;
        f.holding = [this] (bool b) { shared.busy = b; };
        f.idle = [this] { return shared.zone() != nullptr && shared.sample() == nullptr ? juce::String ("The sample is still loading, or it is missing") : juce::String(); };
        f.setTooltip (first ? "Where the sample starts. Drag it, or double-click to type the time" : "Where the sample ends. Drag it, or double-click to type the time");
        return f;
    };
    auto& play_ = add<PlayButton> (shared);
    auto& startField = spotField ("Start", true);
    auto& endField = spotField ("End", false);
    const auto keyField = [&] (const juce::String& name, int Zone::* member) -> Field&
    {
        auto& f = zoneField (name, 0, 127, 0.2, [member] (const Zone& z) { return z.*member; }, [member] (Zone& z, double v)
        {
            z.*member = juce::roundToInt (v);
            if (member == &Zone::lowKey) z.highKey = juce::jmax (z.highKey, z.lowKey);
            if (member == &Zone::highKey) z.lowKey = juce::jmin (z.lowKey, z.highKey);
        }, 60);
        f.words = [] (double v) { return fx::noteName (juce::roundToInt (v)); };
        f.parse = noteFrom;
        return f;
    };

    auto& play = add<Choice> ("Play", [] { return juce::StringArray { "Classic", "One-Shot", "Slice" }; }, [this] { return (int) shared.program().play; }, [this] (int i)
    {
        shared.edit ([&] (Program& p)
        {
            p.play = (Program::Play) i;
            if (p.play == Program::Play::slice && p.slices.empty()) p.slices = shared.synth.findSlices (p.divisions, p.sensitivity);
        }, "Play Mode");
        layoutStrips();
    });
    play.setTooltip ("Classic: held notes, with the envelope. One-Shot: always to the end. Slice: one piece per key, from C1");
    auto& root = keyField ("Root", &Zone::root);
    root.setTooltip ("The key at which the sample plays at its original pitch");
    auto& tuneField = zoneField ("Tune", -100, 100, 0.5, [] (const Zone& z) { return z.tune; }, [] (Zone& z, double v) { z.tune = (float) v; });
    tuneField.words = [] (double v) { return signedText (v, 0, " ct"); };
    auto& gain = zoneField ("Gain", -48, 24, 0.1, [] (const Zone& z) { return z.gain; }, [] (Zone& z, double v) { z.gain = (float) v; });
    gain.words = [] (double v) { return signedText (v, 1, " dB"); };
    auto& loop = add<Choice> ("Loop", [] { return juce::StringArray { "Off", "Forward", "Back & Forth", "Sustain" }; }, [this] { const auto* z = shared.zone(); return z != nullptr ? (int) z->loop : -1; }, [this] (int i)
    {
        // Con varias zonas, cada una busca su bucle en su muestra
        shared.eachZone ([i] (Zone& z, const Sample* sample)
        {
            z.loop = (Loop) i;
            if (z.loop == Loop::off || sample == nullptr || z.loopEnd > 0) return;
            // Para empezar: la segunda mitad, con un cruce corto y el final donde encaje
            const int last = z.end > 0 ? z.end : sample->length;
            z.loopStart = nearestZero (*sample, z.start + (last - z.start) / 2, 400);
            int finish = juce::jmax (z.loopStart + 128, last - (last - z.start) / 12);
            fitLoop (*sample, z.loopStart, finish, (int) (sample->rate * 0.02));
            z.loopEnd = finish;
            z.crossfade = juce::jmin (z.loopStart, (z.loopEnd - z.loopStart) / 5);
        }, "Loop Mode");
    });
    loop.setTooltip ("Sustain loops while the key is held and then plays to the end");
    const auto noLoop = [this] { const auto* z = shared.zone(); return z != nullptr && z->loop == Loop::off ? juce::String ("Turn Loop on first") : juce::String(); };
    auto& fade = zoneField ("X-Fade", 0, 2000, 1, [this] (const Zone& z) { const auto sample = shared.sample(); return sample != nullptr ? 1000.0 * z.crossfade / sample->rate : 0.0; }, [this] (Zone& z, double v)
    {
        const auto sample = shared.sample();
        if (sample == nullptr) return;
        const int finish = z.loopEnd > 0 ? z.loopEnd : z.end > 0 ? z.end : sample->length;
        z.crossfade = juce::jlimit (0, juce::jmax (0, juce::jmin (z.loopStart, finish - z.loopStart)), juce::roundToInt (v * 0.001 * sample->rate));
    });
    fade.words = [] (double v) { return juce::String (juce::roundToInt (v)) + " ms"; };
    fade.idle = noLoop;
    auto& snap = add<Push> ("Fit Loop", [this]
    {
        double alike = -1;
        shared.eachZone ([&] (Zone& q, const Sample* sample)
        {
            if (sample == nullptr || q.loop == Loop::off) return;
            int finish = q.loopEnd > 0 ? q.loopEnd : sample->length;
            const double a = fitLoop (*sample, q.loopStart, finish, (int) (sample->rate * 0.025));
            if (alike < 0) alike = juce::jmax (0.0, a);
            q.loopEnd = finish;
        }, "Fit Loop");
        if (alike >= 0) say ("Loop end moved to the best match (" + juce::String (juce::roundToInt (alike * 100)) + " %)");
    });
    snap.idle = noLoop;
    snap.say = shared.onMessage;
    snap.setTooltip ("Moves the loop end, up to 25 ms, to where the wave looks most like the loop start");
    const auto zoneToggle = [this] (const juce::String& name, std::function<bool (const Zone&)> get, std::function<void (Zone&, bool)> set) -> Toggle&
    {
        return add<Toggle> (name, [this, get] { const auto* z = shared.zone(); return z != nullptr && get (*z); }, [this, set, name] (bool b) { shared.editZones ([&] (Zone& z) { set (z, b); }, name); });
    };
    auto& reverse = zoneToggle ("Reverse", [] (const Zone& z) { return z.reverse; }, [] (Zone& z, bool b) { z.reverse = b; });
    auto& track = zoneToggle ("Key Track", [] (const Zone& z) { return z.keyTrack != 0; }, [] (Zone& z, bool b) { z.keyTrack = b ? 100.0f : 0.0f; });
    track.setTooltip ("Off: every key plays the same pitch");
    auto& fixed = zoneToggle ("One-Shot", [] (const Zone& z) { return z.oneShot; }, [] (Zone& z, bool b) { z.oneShot = b; });
    fixed.setTooltip ("Releasing the key does not stop the sound");

    auto& by = add<Choice> ("Slice By", [] { return juce::StringArray { "Transients", "4 Parts", "8 Parts", "16 Parts", "32 Parts", "64 Parts" }; },
                            [this] { const int d = shared.program().divisions; return d == 0 ? 0 : juce::jlimit (1, 5, juce::roundToInt (std::log2 ((double) d)) - 1); },
                            [this] (int i) { slice (i == 0 ? 0 : 2 << i, shared.program().sensitivity, true); });
    auto& sense = add<Field> ("Sensitivity", 0, 100, 0.5, [this] { return shared.program().sensitivity * 100.0; }, [this] (double v, bool commit) { slice (0, (float) v * 0.01f, commit); });
    sense.words = [] (double v) { return juce::String (juce::roundToInt (v)) + " %"; };
    sense.plain = 50;
    auto& gate = zoneToggle ("Gate", [] (const Zone& z) { return ! z.oneShot; }, [] (Zone& z, bool b) { z.oneShot = ! b; });
    gate.setTooltip ("On: a slice stops when the key is released");
    auto& choke = zoneToggle ("Choke", [] (const Zone& z) { return z.group != 0; }, [] (Zone& z, bool b) { z.group = b ? 1 : 0; });
    choke.setTooltip ("Each slice cuts the one before it");

    auto& low = keyField ("Key Low", &Zone::lowKey);
    auto& high = keyField ("Key High", &Zone::highKey);
    auto& lowVel = zoneField ("Vel Low", 1, 127, 0.25, [] (const Zone& z) { return z.lowVel; }, [] (Zone& z, double v) { z.lowVel = juce::roundToInt (v); z.highVel = juce::jmax (z.highVel, z.lowVel); }, 1);
    auto& highVel = zoneField ("Vel High", 1, 127, 0.25, [] (const Zone& z) { return z.highVel; }, [] (Zone& z, double v) { z.highVel = juce::roundToInt (v); z.lowVel = juce::jmin (z.lowVel, z.highVel); }, 127);
    auto& panField = zoneField ("Pan", -100, 100, 0.5, [] (const Zone& z) { return z.pan; }, [] (Zone& z, double v) { z.pan = (float) v; });
    panField.words = [] (double v) { const int n = juce::roundToInt (v); return n == 0 ? juce::String ("C") : juce::String (std::abs (n)) + (n < 0 ? " L" : " R"); };
    auto& group = zoneField ("Choke Group", 0, 16, 0.05, [] (const Zone& z) { return z.group; }, [] (Zone& z, double v) { z.group = z.offBy = juce::roundToInt (v); });
    group.words = [] (double v) { return v < 0.5 ? juce::String ("Off") : juce::String (juce::roundToInt (v)); };
    group.setTooltip ("Zones in the same group cut each other, like an open and a closed hi-hat");

    auto& scope = add<Choice> ("Edit", [this] { const int n = (int) shared.chosen().size(); return juce::StringArray { n > 1 ? juce::String (n) + " Zones" : juce::String ("This Zone"), "All Zones" }; }, [this] { return shared.everyZone ? 1 : 0; }, [this] (int i)
    {
        shared.everyZone = i == 1;
        say (i == 1 ? "What you change here changes every zone by the same amount" : "What you change here changes only the zones you pick");
    });
    scope.setTooltip ("All Zones: Start, End, Tune, Gain, Loop... change in every sample of the instrument at once");
    auto& follow = add<Toggle> ("Follow Keys", [this] { return shared.isFollowing(); }, [this] (bool b) { shared.setFollow (b); });
    follow.setTooltip ("The last zone you play is the one you see and edit");

    quickStrip = { &play_, &play, &root, &tuneField, &gain, &startField, &endField, &loop, &fade, &snap, &reverse, &track };
    sliceStrip = { &play_, &play, &by, &sense, &startField, &endField, &gain, &gate, &choke, &reverse };
    mapStrip = { &scope, &follow, &root, &tuneField, &gain, &panField, &low, &high, &lowVel, &highVel, &group };
    zoneStrip = { &play_, &startField, &endField, &loop, &fade, &snap, &reverse, &track, &fixed };

    // ── La voz
    const auto knob = [this] (int p, const char* name, bool centred = false) -> Knob& { return add<Knob> (shared, p, name, 36.0f, centred); };
    const auto modeIs = [this] (int m) { return juce::roundToInt (shared.value (voiceMode)) == m; };
    auto& mode = add<Segments> (shared, voiceMode, "Voice Mode");
    mode.setTooltip ("Legato: overlapping notes join into one line, without a new attack");
    auto &slide = knob (glide, "Glide"), &blend = knob (legatoTime, "Leg X-Fade"), &attack = knob (legatoAttack, "Leg Attack"), &most = knob (Param::voices, "Voices"), &offset = knob (Param::start, "Offset");
    slide.setTooltip ("How long the pitch takes to slide from one note to the next, in Mono and Legato");
    slide.idle = [modeIs] { return modeIs (poly) ? juce::String ("Glide works in Mono and Legato") : juce::String(); };
    blend.setTooltip ("In Legato, how long one sample takes to turn into the next");
    attack.setTooltip ("In Legato, how much of the attack of the new note is heard: 0 %, none");
    blend.idle = attack.idle = [modeIs] { return modeIs (legato) ? juce::String() : juce::String ("Pick Legato first: overlapping notes will join without a new attack"); };
    most.idle = [modeIs] { return modeIs (poly) ? juce::String() : juce::String ("Mono and Legato play one note at a time"); };
    offset.setTooltip ("Skips the beginning of every sample");
    voiceStrip = { &knob (volume, "Volume"), &knob (pan, "Pan", true), &knob (transpose, "Transpose", true), &knob (tune, "Fine Tune", true), &mode, &slide, &blend, &attack, &most, &knob (bendRange, "Bend"), &knob (velAmount, "Velocity"), &offset };
    for (int i = 0, x = 18; i < (int) voiceStrip.size(); ++i)
    {
        const int w = i == 4 ? 204 : 87;
        voiceStrip[(size_t) i]->setBounds (i == 4 ? juce::Rectangle<int> (x + 6, voiceY + 16, w - 12, 46) : juce::Rectangle<int> (x, voiceY + 6, w, voiceHeight - 10));
        x += w;
    }

    // ── Filtro
    auto r = filterBox.reduced (8, 6);
    auto head = r.removeFromTop (22);
    add<Toggle> (shared, filterOn, "Filter").setBounds (head.removeFromLeft (70));
    auto& type = add<Choice> (shared, filterType, "Filter Type");
    type.named = false;
    type.setBounds (head.removeFromRight (100));
    r.removeFromTop (6);
    auto low_ = r.removeFromBottom (66);
    filter.setBounds (r.withTrimmedBottom (4));
    for (auto [p, name, centred] : { std::tuple { cutoff, "Cutoff", false }, { resonance, "Res", false }, { filterEnv, "Env", true }, { filterKey, "Key", true }, { filterVel, "Vel", false } })
    {
        auto& k = add<Knob> (shared, p, name, 32.0f, centred);
        k.setBounds (low_.removeFromLeft (52));
        k.touched = [this] { shared.wakeFilter(); };
    }

    // ── Envolventes
    r = envBox.reduced (8, 6);
    head = r.removeFromTop (22);
    for (int i = 0; i < 3; ++i)
    {
        auto* t = &add<Push> (juce::StringArray { "Amp", "Filter", "Mod" }[i], [this, i] { env = i; envelope.show (i); layoutStrips(); });
        t->lit = [this, i] { return env == i; };
        t->setBounds (head.removeFromLeft (64).withTrimmedRight (4));
        envTabs.push_back (t);
    }
    r.removeFromTop (6);
    low_ = r.removeFromBottom (66);
    envelope.setBounds (r.withTrimmedBottom (4));
    for (int e = 0; e < 3; ++e)
    {
        const int first = e == 0 ? ampA : e == 1 ? fltA : modA;
        const juce::StringArray names = e == 0 ? juce::StringArray { "Attack", "Hold", "Decay", "Sustain", "Release" } : juce::StringArray { "Attack", "Decay", "Sustain", "Release" };
        auto row = low_;
        for (int i = 0; i < names.size(); ++i)
        {
            auto& k = add<Knob> (shared, first + i, names[i], 32.0f);
            k.setBounds (row.removeFromLeft (low_.getWidth() / names.size()));
            envKnobs[e].push_back (&k);
            // Los que ahora no se oirían dicen por qué
            if (e == 0 && (names[i] == "Hold" || names[i] == "Decay")) k.idle = [this] { return shared.value (ampS) > 99.95f ? juce::String ("Hold and Decay are heard with Sustain below 100 %") : juce::String(); };
            if (e == 0 && names[i] == "Release") k.idle = [this]
            {
                const auto* z = shared.zone();
                const auto& now = shared.program();
                return (now.quick && now.play == Program::Play::oneShot) || (z != nullptr && z->oneShot) ? juce::String ("One-Shot always plays to the end: Release is not used") : juce::String();
            };
            if (e == 1) k.idle = [this] { return (shared.value (filterOn) > 0.5f && shared.value (filterEnv) != 0) || whyStill (fromFilterEnv, "Filter Env").isEmpty() ? juce::String() : juce::String ("This envelope moves the filter: turn Env up in the Filter"); };
            if (e == 2) k.idle = [this] { return whyStill (fromModEnv, "Mod Env"); };
        }
    }

    // ── LFO
    r = lfoBox.reduced (8, 6);
    head = r.removeFromTop (22);
    for (int l = 0; l < numLfos; ++l)
    {
        auto* t = &add<Push> ("LFO " + juce::String (l + 1), [this, l] { lfoShown = l; lfoView.which = l; layoutStrips(); });
        t->lit = [this, l] { return lfoShown == l; };
        t->setBounds (head.removeFromLeft (52).withTrimmedRight (4));
        lfoTabs.push_back (t);
        lfoShapes[l] = &add<Choice> (shared, lfo (l, lfoShape), "LFO Shape");
        lfoShapes[l]->named = false;
        lfoShapes[l]->setBounds (lfoBox.getRight() - 8 - 100, head.getY(), 100, 22);
    }
    r.removeFromTop (6);
    low_ = r.removeFromBottom (66);
    auto mid = r.removeFromBottom (26);
    lfoView.setBounds (r.withTrimmedBottom (4));
    for (int l = 0; l < numLfos; ++l)
    {
        auto m = mid.withTrimmedBottom (4);
        lfoSyncs[l] = &add<Toggle> (shared, lfo (l, lfoSync), "Sync");
        lfoSyncs[l]->setBounds (m.removeFromLeft (52).withTrimmedRight (4));
        lfoTriggers[l] = &add<Choice> (shared, lfo (l, lfoTrigger), "LFO Trigger");
        lfoTriggers[l]->named = false;
        lfoTriggers[l]->setTooltip ("Free: all notes share it. Note: starts again with each note");
        lfoTriggers[l]->setBounds (m.removeFromRight (76));
        auto row = low_;
        for (auto [field, name] : { std::pair { lfoRate, "Rate" }, { lfoPhase, "Phase" }, { lfoFade, "Fade In" } })
        {
            auto& k = add<Knob> (shared, lfo (l, field), name, 32.0f);
            k.setBounds (row.removeFromLeft (low_.getWidth() / 3));
            lfoKnobs[l].push_back (&k);
            k.idle = [this, l] { return whyStill (fromLfo1 + l, "LFO " + juce::String (l + 1)); };
        }
        lfoNotes[l] = &add<Choice> (shared, lfo (l, lfoNote), "Rate");
        lfoNotes[l]->setBounds (lfoKnobs[l][0]->getBounds().reduced (2, 12));
    }

    // ── Matriz
    r = matrixBox.reduced (8, 6);
    r.removeFromTop (18);
    const int each = r.getHeight() / numRoutes;
    for (int i = 0; i < numRoutes; ++i)
    {
        auto row = r.removeFromTop (each).reduced (0, 1);
        const auto pickOne = [&] (int field, const char* name, int w) { auto& c = add<Choice> (shared, route (i, field), juce::String (name) + " " + juce::String (i + 1)); c.named = false; c.setBounds (row.removeFromLeft (w).withTrimmedRight (4)); };
        pickOne (routeSource, "Source", 92);
        pickOne (routeDest, "Destination", 92);
        add<Bar> (shared, route (i, routeAmount), "Amount " + juce::String (i + 1)).setBounds (row.removeFromLeft (76).withTrimmedRight (4));
        pickOne (routeVia, "Via", 88);
    }

    addChildComponent (library);
    library.setBounds (8, top, width - 16, voiceY + voiceHeight - top);
    addMouseListener (this, true);
    setSize (width, height);
    layoutStrips();
    startTimerHz (30);
}

void Canvas::resized() {}

/** Lo que se ve depende de la vista: rápida, de cortes o de zonas. */
void Canvas::layoutStrips()
{
    const bool quick = shared.program().quick, slicing = quick && shared.program().play == Program::Play::slice;
    wasQuick = quick;
    wasSlicing = slicing;
    animal.setBounds (12, 4, 88, 44);
    quickTab->setBounds (330, 13, 84, 26);
    mapTab->setBounds (418, 13, 96, 26);
    openButton->setBounds (522, 13, 70, 26);
    libraryButton->setBounds (596, 13, 74, 26);
    articulation->setBounds (680, 5, 190, 36);
    articulation->setVisible (! quick && lastResult.stems.size() > 1);
    switches->setBounds (articulation->isVisible() ? 878 : 680, 5, 150, 36);
    switches->setVisible (! quick && ! shared.program().switchNames.empty());

    map.onlyKeys = quick;
    const int foot = stripTop() - 6;
    if (quick)
    {
        wave.setBounds (8, top, width - 16, foot - 46 - top);
        map.setBounds (8, foot - 40, width - 16, 40);
    }
    else
    {
        // El mapa y la onda, uno encima de otro y a todo lo ancho: se ven las teclas y se afina el corte
        map.setBounds (8, top, width - 16, 174);
        wave.setBounds (8, top + 180, width - 16, foot - top - 180);
    }

    std::vector<std::vector<juce::Component*>*> rows;
    if (! quick) rows = { &mapStrip, &zoneStrip };
    else rows = { slicing ? &sliceStrip : &quickStrip };
    for (auto* list : { &quickStrip, &sliceStrip, &mapStrip, &zoneStrip }) for (auto* c : *list) c->setVisible (false);
    int y = stripTop();
    for (auto* row : rows)
    {
        constexpr int gap = 8, button = 40;
        const bool plays = row->front() == quickStrip.front();
        const int count = (int) row->size() - (plays ? 1 : 0), wide = juce::jmin (124, (width - 40 - (plays ? button + gap : 0) - gap * (count - 1)) / count);
        int x = 20;
        for (auto* c : *row)
        {
            const bool plain = dynamic_cast<Push*> (c) != nullptr || dynamic_cast<Toggle*> (c) != nullptr;
            const int w = plays && c == row->front() ? button : wide;
            c->setVisible (true);
            c->setBounds (x, y + (plain ? 23 : 8), w, plain ? 26 : 41);
            x += w + gap;
        }
        y += 48;
    }
    for (int e = 0; e < 3; ++e) for (auto* k : envKnobs[e]) k->setVisible (e == env);
    for (int l = 0; l < numLfos; ++l)
    {
        const bool shown = l == lfoShown, sync = shared.value (lfo (l, lfoSync)) > 0.5f;
        for (juce::Component* c : std::initializer_list<juce::Component*> { lfoShapes[l], lfoSyncs[l], lfoTriggers[l], lfoKnobs[l][1], lfoKnobs[l][2] }) c->setVisible (shown);
        lfoKnobs[l][0]->setVisible (shown && ! sync);
        lfoNotes[l]->setVisible (shown && sync);
    }
    repaint();
}

juce::String Canvas::status() const
{
    const auto& p = shared.program();
    if (shared.synth.isImporting()) return "Listening to the samples...";
    if (p.isEmpty()) return "No samples";
    if (const int n = shared.synth.getNumLoading(); n > 0) return "Loading " + juce::String (n) + (n == 1 ? " sample..." : " samples...");
    if (const int n = shared.synth.getNumMissing(); n > 0) return juce::String (n) + (n == 1 ? " sample missing: " : " samples missing: ") + "Open... > Locate Missing Samples";
    juce::String t;
    if (p.quick)
    {
        if (const auto s = shared.sample()) t = juce::String (s->seconds(), 2) + " s, " + juce::String (s->rate / 1000.0, 1) + " kHz, " + (s->stereo ? "stereo" : "mono");
        if (p.play == Program::Play::slice) t << ", " << (int) p.slices.size() << " slices";
    }
    else t = juce::String ((int) p.zones.size()) + (p.zones.size() == 1 ? " zone, " : " zones, ") + juce::String ((int) p.samples.size()) + (p.samples.size() == 1 ? " sample, " : " samples, ") + juce::String (juce::jmax (1, juce::roundToInt (shared.synth.getMegabytes()))) + " MB";
    if (shared.synth.hasExternal()) t << ", in their own folder";
    return t;
}

void Canvas::paint (juce::Graphics& g)
{
    g.fillAll (tone::back);
    g.setColour (tone::ink);
    g.setFont (font (20.0f, true));
    g.drawText ("Chameleon", 106, 6, 220, 24, juce::Justification::centredLeft, false);
    const auto& p = shared.program();
    g.setColour (p.name.isNotEmpty() ? tone::leaf : tone::soft);
    g.setFont (font (13.0f));
    g.drawText (p.name.isNotEmpty() ? p.name : juce::String ("Sampler"), 106, 28, 218, 18, juce::Justification::centredLeft, true);

    const bool talking = message.isNotEmpty();
    const int left = switches->isVisible() ? switches->getRight() + 8 : articulation->isVisible() ? 878 : 680;
    g.setColour (talking ? tone::gold : tone::soft);
    g.setFont (font (12.5f));
    g.drawFittedText (talking ? message : status(), left, 10, width - left - 12, 32, juce::Justification::centredRight, 2, 0.8f);

    panel (g, juce::Rectangle<int> (8, stripTop(), width - 16, stripBottom - stripTop()).toFloat());
    panel (g, juce::Rectangle<int> (8, voiceY, width - 16, voiceHeight).toFloat());
    for (auto& b : { filterBox, envBox, lfoBox, matrixBox }) panel (g, b.toFloat());
    g.setColour (tone::soft);
    g.setFont (font (11.5f));
    int x = matrixBox.getX() + 8;
    for (auto [name, w] : { std::pair { "Source", 92 }, { "Destination", 92 }, { "Amount", 76 }, { "Via", 88 } })
    {
        g.drawText (name, x + 2, matrixBox.getY() + 5, w, 16, juce::Justification::centredLeft, false);
        x += w;
    }
    if (dropping)
    {
        g.setColour (tone::gold);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f, 3.0f);
    }
}

void Canvas::say (const juce::String& t)
{
    message = t;
    until = juce::Time::getMillisecondCounter() + 5000;
    repaint (0, 0, width, top);
}

void Canvas::tick()
{
    const auto& p = shared.program();
    if (p.quick != wasQuick || (p.quick && (p.play == Program::Play::slice) != wasSlicing) || lfoNotes[lfoShown]->isVisible() != (shared.value (lfo (lfoShown, lfoSync)) > 0.5f)
         || articulation->isVisible() != (! p.quick && lastResult.stems.size() > 1) || switches->isVisible() != (! p.quick && ! p.switchNames.empty())) layoutStrips();
    if (library.isVisible()) library.tick();
    if (message.isNotEmpty() && juce::Time::getMillisecondCounter() > until) { message = {}; repaint (0, 0, width, top); }
    if (const auto now = p.name + status(); now != lastStatus) { lastStatus = now; repaint (0, 0, width, top); }
    shared.followNotes();
    if (toHear && ! shared.synth.isImporting() && shared.synth.getNumLoading() == 0) { toHear = false; playMiddle(); }

    // Sin muestra no hay nada que mover; y lo que ahora no haría nada se ve apagado (al tocarlo, dice por qué)
    const bool any = shared.zone() != nullptr;
    for (auto* list : { &quickStrip, &sliceStrip, &mapStrip, &zoneStrip }) for (auto* c : *list) if (c->isEnabled() != any) { c->setEnabled (any); c->repaint(); }

    for (auto* c : pieces)
    {
        if (! c->isVisible()) continue;
        const auto* k = dynamic_cast<Knob*> (c);
        const auto* f_ = dynamic_cast<Field*> (c);
        const auto* b = dynamic_cast<Push*> (c);
        const auto& idle = k != nullptr ? k->idle : f_ != nullptr ? f_->idle : b != nullptr ? b->idle : noIdle;
        if (const float bright = ! c->isEnabled() || (idle && idle().isNotEmpty()) ? 0.42f : 1.0f; c->getAlpha() != bright) c->setAlpha (bright);
        if (auto* d = dynamic_cast<faces::Dial*> (c))   d->sync();
        else if (auto* f = dynamic_cast<Field*> (c))    f->sync();
        else if (auto* o = dynamic_cast<Choice*> (c))   o->sync();
        else if (auto* t = dynamic_cast<Toggle*> (c))   t->sync();
        else if (auto* m = dynamic_cast<Segments*> (c)) m->sync();
    }
    static constexpr int drawn[] = { ampA, ampH, ampD, ampS, ampR, fltA, fltD, fltS, fltR, modA, modD, modS, modR, filterOn, filterType, cutoff, resonance, lfo (0, lfoShape), lfo (0, lfoPhase), lfo (1, lfoShape), lfo (1, lfoPhase) };
    float sum = 0;
    for (int i : drawn) sum = sum * 1.618f + shared.synth.getParam (i).getCurrentNormalisedValue();
    if (sum != drawnSum) { drawnSum = sum; envelope.repaint(); filter.repaint(); }
    lfoView.repaint();
    filter.tick();
    wave.tick();
    map.tick();
    animal.tick();
}

bool Canvas::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    if (k == juce::KeyPress::spaceKey) { pressInValley (k); return true; }
    if (k == juce::KeyPress::escapeKey && library.isVisible()) { showLibrary (false); return true; }
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && ! shared.program().quick && ! shared.chosen().empty())
    {
        const auto gone = shared.chosen();
        shared.edit ([&] (Program& p) { for (int i = (int) p.zones.size(); --i >= 0;) if (std::find (gone.begin(), gone.end(), i) != gone.end()) p.zones.erase (p.zones.begin() + i); }, "Delete Zone");
        shared.choose (-1);
        return true;
    }
    if (mods.isCommandDown() && ! mods.isAltDown())
    {
        const int c = (int) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode());
        if (c == 'Z' || c == 'Y' || c == 'S') { pressInValley (k); return true; }
        if (c == 'A' && ! shared.program().quick)
        {
            shared.selected.clear();
            for (int i = 0; i < (int) shared.program().zones.size(); ++i) shared.selected.push_back (i);
            ++shared.selection;
            return true;
        }
    }
    return false;                       // las notas y lo demás, a la ventana
}

//==============================================================================
void Canvas::slice (int divisions, float sensitivity, bool commit)
{
    const auto cuts = shared.synth.findSlices (divisions, sensitivity);
    shared.edit ([&] (Program& p) { p.divisions = divisions; p.sensitivity = sensitivity; p.slices = cuts; }, "Slice", commit);
}

void Canvas::showQuick (bool quick)
{
    // Desde la biblioteca, las pestañas solo vuelven: que por querer salir no se pierda el instrumento
    if (library.isVisible()) { showLibrary (false); return; }
    const auto& now = shared.program();
    if (now.quick == quick || now.isEmpty())
    {
        if (now.isEmpty() && now.quick != quick) shared.edit ([&] (Program& p) { p.quick = quick; }, "View", false);
        layoutStrips();
        return;
    }
    if (! quick)
    {
        const auto s = shared.sample();
        shared.edit ([&] (Program& p) { p.zones = p.expanded (s != nullptr ? s->length : 0); p.quick = false; p.slices.clear(); p.play = Program::Play::classic; }, "Convert to Instrument");
        shared.choose (0);
    }
    else
    {
        if (now.zones.empty()) return;
        const auto i = (size_t) juce::jmax (0, shared.front());
        const bool several = now.zones.size() > 1;
        shared.edit ([&] (Program& p)
        {
            auto z = p.zones[i];
            const auto ref = p.samples[(size_t) z.sample];
            z.sample = 0; z.lowKey = 0; z.highKey = 127; z.lowVel = 1; z.highVel = 127; z.seqLength = z.seqPosition = 1; z.fadeLowVel = z.fadeHighVel = z.fadeLowKey = z.fadeHighKey = 0; z.velTrack = 100;
            p.samples = { ref };
            p.zones = { z };
            p.quick = true;
            p.play = z.oneShot ? Program::Play::oneShot : Program::Play::classic;
            p.slices.clear();
            p.name = ref.name;
        }, "Edit One Sample");
        if (several) say ("Only this sample is left. Undo brings the whole instrument back");
    }
    layoutStrips();
}

void Canvas::import (const juce::Array<juce::File>& files, int which)
{
    if (files.isEmpty()) return;
    lastImport = files;
    say ("Listening to the samples...");
    shared.synth.import (files, which, [safe = juce::Component::SafePointer<Canvas> (this)] (Chameleon::ImportResult r)
    {
        if (safe == nullptr) return;
        auto& c = *safe;
        if (r.error.isNotEmpty()) { c.say (r.error); return; }
        c.lastResult = r;
        c.shared.choose (0);
        c.shared.synth.apply (r);
        juce::String t = juce::String ((int) r.program.zones.size()) + (r.program.zones.size() == 1 ? " sample mapped" : " samples mapped") + (r.pitched ? " by note" : ", one sound per key from C1");
        if (r.layers > 1) t << ", " << r.layers << " velocity layers";
        if (r.takes > 1) t << ", " << r.takes << " round robins";
        if (! r.program.switchNames.empty()) t << ", " << (int) r.program.switchNames.size() << " key switches";
        if (r.unreadable > 0) t << ". " << r.unreadable << " could not be read";
        if (r.note.isNotEmpty()) t << ". " << r.note;
        c.say (t);
        c.layoutStrips();
    });
}

void Canvas::openFile (const juce::File& f)
{
    if (! f.hasFileExtension (Chameleon::extension)) { import ({ f }); return; }
    juce::String error;
    lastResult = {};
    say (shared.synth.load (f, error) ? "\"" + f.getFileNameWithoutExtension() + "\" loaded" : error);
    shared.choose (0);
    layoutStrips();
}

void Canvas::showLibrary (bool on)
{
    library.setVisible (on);
    if (on) { library.refresh(); library.toFront (false); }
    else if (isShowing()) grabKeyboardFocus();
    repaint();
}

/** Por qué ese origen no mueve nada ahora mismo. Vacío, si la matriz lo lleva a algún sitio. */
juce::String Canvas::whyStill (int source, const juce::String& name) const
{
    const auto at = [this] (int r, int field) { return juce::roundToInt (shared.value (route (r, field))); };
    const bool down = shared.synth.getView().wheel.load() <= 0;
    bool waiting = false;
    for (int r = 0; r < numRoutes; ++r)
    {
        if ((at (r, routeSource) != source && at (r, routeVia) != source) || at (r, routeSource) == noSource || at (r, routeDest) == noDest || shared.value (route (r, routeAmount)) == 0) continue;
        if (! down || (at (r, routeSource) != fromWheel && at (r, routeVia) != fromWheel)) return {};
        waiting = true;
    }
    return waiting ? name + " goes through the Mod Wheel, which is down: raise it, or set Via to None in the matrix" : "Pick " + name + " as a Source in the matrix, and what it moves";
}

/** Una nota de en medio, para oír lo que se acaba de cargar. Con la canción en marcha, no. */
void Canvas::playMiddle()
{
    const auto& p = shared.program();
    if (p.zones.empty() || shared.audio.getEdit().getTransport().isPlaying()) return;
    int best = -1, far = 1000;
    for (int i = 0; i < (int) p.zones.size(); ++i)
    {
        const auto& z = p.zones[(size_t) i];
        if (z.trigger == Trigger::release || (z.switchKey >= 0 && z.switchKey != p.switches.start) || shared.synth.getSample (z.sample) == nullptr) continue;
        const int key = juce::jlimit (z.lowKey, juce::jmax (z.lowKey, z.highKey), z.root), away = std::abs (key - 60) * 8 + (100 >= z.lowVel && 100 <= z.highVel ? 0 : 4) + (z.seqPosition > 1 ? 1 : 0);
        if (away < far) { far = away; best = i; }
    }
    if (best < 0) return;
    shared.choose (best);
    auto& synth = shared.synth;
    synth.tryZone (best, 100.0f / 127.0f);
    juce::Timer::callAfterDelay (1300, [alive = shared.keep, s = &synth, was = synth.getTrials()] { if (s->getTrials() == was) s->tryZone (-1); });
}

//==============================================================================
LibraryPanel::LibraryPanel (Shared& s, std::function<void (const juce::File&)> l, std::function<void()> out)
    : shared (s), load (std::move (l)), leave (std::move (out)), back (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xb9  Back")), [this] { leave(); }), keys (s)
{
    setTitle ("Library");
    back.setTitle ("Back to the instrument");
    back.setTooltip ("Back to the instrument (Escape)");
    addAndMakeVisible (back);
    keys.onlyKeys = true;
    addAndMakeVisible (keys);
    auto names = juce::StringArray { "All", "Installed", "My Instruments" };
    names.addArray (Library::groups());
    for (auto& n : names)
    {
        auto* b = buttons.add (new Push (n, [this, n] { pick (n); }));
        b->lit = [this, n] { return chosen == n; };
        addAndMakeVisible (b);
    }
    list.setModel (this);
    list.setRowHeight (30);
    list.setColour (juce::ListBox::backgroundColourId, tone::deep);
    list.setWantsKeyboardFocus (false);
    addAndMakeVisible (list);
    search.setTextToShowWhenEmpty ("Search", tone::soft);
    search.setFont (font (13.5f));
    search.setColour (juce::TextEditor::backgroundColourId, tone::deep);
    search.setColour (juce::TextEditor::textColourId, tone::ink);
    search.setColour (juce::TextEditor::outlineColourId, tone::line);
    search.setColour (juce::TextEditor::focusedOutlineColourId, tone::leaf);
    search.onTextChange = [this] { refresh(); };
    search.onEscapeKey = [this] { if (search.isEmpty()) leave(); else search.clear(); };
    addAndMakeVisible (search);
}

void LibraryPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    back.setBounds (r.removeFromTop (30).removeFromLeft (190));
    r.removeFromTop (8);
    keys.setBounds (r.removeFromBottom (40));
    r.removeFromBottom (6);
    auto left = r.removeFromLeft (190);
    search.setBounds (left.removeFromTop (28));
    left.removeFromTop (6);
    // Todas las familias a la vista: si no caben, más bajas. All e Installed van en la misma línea
    const int step = juce::jlimit (18, 27, (left.getHeight() - 6) / juce::jmax (1, buttons.size() - 1));
    auto first = left.removeFromTop (step).withTrimmedBottom (3);
    buttons[0]->setBounds (first.removeFromLeft (70));
    first.removeFromLeft (4);
    buttons[1]->setBounds (first);
    for (int i = 2; i < buttons.size(); ++i) { buttons[i]->setBounds (left.removeFromTop (step).withTrimmedBottom (3)); if (i == 2) left.removeFromTop (6); }
    r.removeFromLeft (10);
    r.removeFromBottom (22);
    list.setBounds (r);
}

void LibraryPanel::paint (juce::Graphics& g)
{
    panel (g, getLocalBounds().toFloat());
    auto head = getLocalBounds().reduced (12).removeFromTop (30).withTrimmedLeft (204);
    g.setColour (tone::ink);
    g.setFont (font (16.0f, true));
    g.drawText ("Library", head.removeFromLeft (80), juce::Justification::centredLeft, false);
    g.setFont (font (13.0f));
    g.setColour (shared.program().isEmpty() ? tone::soft : tone::leaf);
    g.drawText (shared.program().isEmpty() ? juce::String ("Click an instrument to hear it, then play it on the keys below") : "Now playing: " + shared.program().name, head, juce::Justification::centredLeft, true);
    g.setColour (tone::soft);
    g.setFont (font (11.5f));
    g.drawFittedText ("Click to play, double-click to open. What is not here yet is downloaded from its GitHub page to Documents/" + appFolderName() + "/Chameleon. " + credits(),
                      getLocalBounds().reduced (12).withTrimmedBottom (46).removeFromBottom (18).withTrimmedLeft (200), juce::Justification::centredLeft, 1, 0.7f);
}

/** De quién es el que suena; si no hay ninguno, qué hay aquí. */
juce::String LibraryPanel::credits() const
{
    for (auto& i : Library::catalogue()) if (playing == i.local.getFullPathName()) return i.name + ": " + i.by + ", " + i.license + ".";
    return "All of them are free to use, also in commercial music.";
}

juce::String LibraryPanel::getTooltipForRow (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size()) || shown[(size_t) row].own) return {};
    const auto& i = shown[(size_t) row];
    return i.name + "\nBy " + i.by + " (" + i.set + ")\n" + i.license;
}

void LibraryPanel::refresh()
{
    shown.clear();
    const auto words = juce::StringArray::fromTokens (search.getText().toLowerCase(), " ", {});
    const auto fits = [&words] (const LibraryItem& i) { const auto t = (i.name + " " + i.group + " " + i.set).toLowerCase(); return std::all_of (words.begin(), words.end(), [&t] (auto& w) { return t.contains (w); }); };
    if (chosen == "All" || chosen == "Installed" || chosen == "My Instruments") for (auto& i : Library::own()) if (fits (i)) shown.push_back (i);
    if (chosen != "My Instruments")
        for (auto& i : Library::catalogue())
            if (fits (i) && (chosen == "All" || (chosen == "Installed" ? i.isHere() : i.group == chosen))) shown.push_back (i);
    list.updateContent();
    list.repaint();
    repaint();
}

void LibraryPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& i = shown[(size_t) row];
    const bool here = i.isHere(), now = playing == i.local.getFullPathName();
    if (row % 2 == 1) { g.setColour (tone::panel.withAlpha (0.55f)); g.fillRect (0, 0, w, h); }
    if (now) { g.setColour (tone::leaf.withAlpha (0.18f)); g.fillRect (0, 0, w, h); }
    g.setColour (here ? tone::ink : tone::soft);
    g.setFont (font (13.5f, now));
    g.drawText (i.name, 12, 0, 400, h, juce::Justification::centredLeft, true);
    g.setColour (tone::soft);
    g.setFont (font (12.0f));
    g.drawText (i.own ? juce::String ("My Instruments") : i.group, 420, 0, 170, h, juce::Justification::centredLeft, true);
    g.drawText (i.set, 594, 0, 130, h, juce::Justification::centredLeft, true);
    if (! i.own) g.drawText (juce::String (juce::jmax (1, juce::roundToInt ((double) i.bytes / (1024.0 * 1024.0)))) + " MB", 728, 0, 64, h, juce::Justification::centredRight, false);
    const juce::Rectangle<float> tag ((float) w - 128, 5, 112, (float) h - 10);
    const auto d = i.own ? nullptr : library.find (i);
    const int state = d != nullptr ? d->state.load() : -1;
    if (state == Library::Download::waiting || state == Library::Download::running)
    {
        g.setColour (tone::line);
        g.fillRoundedRectangle (tag, 4);
        g.setColour (tone::sky);
        g.fillRoundedRectangle (tag.withWidth (juce::jmax (6.0f, tag.getWidth() * (float) d->finished.load() / (float) juce::jmax (1, d->total.load()))), 4);
        g.setColour (tone::ink);
        g.drawText (state == Library::Download::waiting ? juce::String ("Waiting") : juce::String (d->finished.load()) + " / " + juce::String (d->total.load()) + "  x", tag, juce::Justification::centred, false);
        return;
    }
    if (here) return;
    g.setColour (state == Library::Download::failed ? tone::coral : tone::line);
    g.drawRoundedRectangle (tag, 4, 1.2f);
    g.setColour (tone::ink);
    g.drawText (state == Library::Download::failed ? "Try Again" : "Download", tag, juce::Justification::centred, false);
}

void LibraryPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) { press (row); return; }
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    juce::PopupMenu m;
    const auto file = shown[(size_t) row].local;
    m.addItem ("Show in Folder", file.existsAsFile(), false, [file] { file.revealToUser(); });
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

/** Dos clics: ese es, a tocarlo. */
void LibraryPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && juce::isPositiveAndBelow (row, (int) shown.size()) && shown[(size_t) row].isHere()) leave();
}

void LibraryPanel::press (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    const auto i = shown[(size_t) row];
    if (i.isHere()) { playing = i.local.getFullPathName(); last.reset(); load (i.local); list.repaint(); return; }
    if (i.own) { refresh(); return; }
    if (auto d = library.find (i); d != nullptr && d->state.load() <= Library::Download::running) { d->stop.store (true); shared.say ("Download cancelled"); return; }
    last = library.start (i);
    list.repaint();
}

void LibraryPanel::tick()
{
    keys.tick();
    if (const auto now = shared.program().name; now != loaded) { loaded = now; repaint(); }
    double sum = 0;
    for (auto& i : shown) if (! i.own) if (auto d = library.find (i)) sum += d->finished.load() + 1000.0 * d->state.load();
    if (sum != seen) { seen = sum; list.repaint(); }
    if (last == nullptr || last->state.load() <= Library::Download::running) return;
    const auto d = std::exchange (last, nullptr);
    if (d->state.load() == Library::Download::done) { playing = d->item.local.getFullPathName(); load (d->item.local); }
    else if (d->error.isNotEmpty() && d->state.load() == Library::Download::failed) shared.say (d->error);
    refresh();
}

//==============================================================================
void Canvas::showMenu()
{
    juce::PopupMenu m;
    auto& s = shared.synth;
    m.addItem (1, "Open Samples...");
    m.addItem (2, "Open Folder...");
    m.addItem (6, "Save Instrument...", ! shared.program().isEmpty());
    m.addSeparator();
    m.addItem (3, "Copy Samples into Project (" + juce::String (juce::jmax (1, juce::roundToInt (s.getMegabytes()))) + " MB in memory)", s.hasExternal() && s.getNumLoading() == 0);
    m.addItem (4, "Locate Missing Samples...", s.getNumMissing() > 0);
    m.addSeparator();
    m.addItem (5, "Clear", ! shared.program().isEmpty());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*openButton), [safe = juce::Component::SafePointer<Canvas> (this)] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& c = *safe;
        if (r == 3) { c.shared.synth.embed(); c.say ("The samples now travel with the project"); return; }
        if (r == 6)
        {
            const auto name = juce::File::createLegalFileName (c.shared.program().name.isNotEmpty() ? c.shared.program().name : juce::String ("Instrument"));
            Chameleon::libraryFolder().createDirectory();
            c.chooser = std::make_unique<juce::FileChooser> ("Save Instrument", Chameleon::libraryFolder().getChildFile (name + Chameleon::extension), juce::String ("*") + Chameleon::extension);
            c.chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [safe] (const juce::FileChooser& f)
            {
                if (safe == nullptr || f.getResult() == juce::File()) return;
                juce::String error;
                const auto file = f.getResult().withFileExtension (Chameleon::extension);
                safe->say (safe->shared.synth.save (file, error) ? "Saved as \"" + file.getFileNameWithoutExtension() + "\"" : error);
                safe->library.refresh();
            });
            return;
        }
        if (r == 5) { c.shared.synth.clearProgram(); c.layoutStrips(); return; }
        using F = juce::FileBrowserComponent;
        c.chooser = std::make_unique<juce::FileChooser> (r == 1 ? "Open Samples" : r == 2 ? "Open Folder" : "Folder with the Missing Samples", juce::File::getSpecialLocation (juce::File::userMusicDirectory), r == 1 ? "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.sfz;*.sf2;*.chameleon" : "");
        c.chooser->launchAsync (F::openMode | (r == 1 ? F::canSelectFiles | F::canSelectMultipleItems : F::canSelectDirectories), [safe, r] (const juce::FileChooser& f)
        {
            const auto files = f.getResults();
            if (safe == nullptr || files.isEmpty()) return;
            if (r == 4) { const int n = safe->shared.synth.locate (files[0]); safe->say (n > 0 ? juce::String (n) + " samples found" : "None of the missing samples are in that folder"); }
            else
            {
                juce::StringArray names;
                for (auto& x : files) names.add (x.getFullPathName());
                safe->filesDropped (names, -1, -1);
            }
        });
    });
}

//==============================================================================
void Canvas::audioOver (juce::Point<int> p, bool over)
{
    const bool onMap = over && ! shared.program().quick && ! shared.program().isEmpty() && map.getBounds().contains (p);
    const int key = onMap ? map.keyAt ((float) (p.x - map.getX())) : -1;
    if (map.dropKey != key) { map.dropKey = key; map.repaint(); }
    if (dropping != over) { dropping = over; repaint(); }
}

bool Canvas::audioDropped (const AudioPiece& piece, juce::Point<int> p, juce::String& error)
{
    const bool onMap = ! shared.program().quick && ! shared.program().isEmpty() && map.getBounds().contains (p);
    const int key = onMap ? map.keyAt ((float) (p.x - map.getX())) : -1;
    audioOver ({}, false);
    const bool good = onMap ? shared.synth.addSample (piece, key, error) : shared.synth.setSample (piece, error);
    if (! good) return false;
    if (onMap) shared.choose ((int) shared.program().zones.size() - 1);
    if (const auto* z = shared.zone(); z != nullptr && ! onMap) say ("\"" + shared.program().name + "\", root " + fx::noteName (z->root));
    layoutStrips();
    return true;
}

bool Canvas::isInterestedInFileDrag (const juce::StringArray& files)
{
    return std::any_of (files.begin(), files.end(), [] (auto& f) { return juce::File (f).isDirectory() || juce::File (f).hasFileExtension ("sfz;sf2;chameleon") || AudioEngine::isAudioFile (juce::File (f)); });
}

void Canvas::filesDropped (const juce::StringArray& names, int x, int y)
{
    audioOver ({}, false);
    juce::Array<juce::File> files;
    for (auto& n : names) if (const juce::File f (n); f.isDirectory() || f.hasFileExtension ("sfz;sf2;chameleon") || AudioEngine::isAudioFile (f)) files.add (f);
    if (files.size() == 1 && files[0].hasFileExtension ("sfz;chameleon")) { openFile (files[0]); return; }
    if (files.size() == 1 && ! files[0].isDirectory() && ! files[0].hasFileExtension ("sf2"))
    {
        audiodrop::dropFiles (*this, { files[0].getFullPathName() }, [x, y] (int) { return juce::Point<int> (x, y); });
        return;
    }
    import (files);
}

//==============================================================================
namespace
{
    /** En la fila de dispositivos: la onda o las zonas y ocho mandos. */
    class RackView final  : public juce::Component, public AudioDropTarget, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        RackView (AudioEngine& a, Chameleon& s)  : shared (a, s), animal (shared), wave (shared), map (shared)
        {
            for (juce::Component* c : std::initializer_list<juce::Component*> { &animal, &wave, &map }) addAndMakeVisible (c);
            for (auto [p, name, centred] : { std::tuple { (int) cutoff, "Cutoff", false }, { (int) resonance, "Res", false }, { (int) ampA, "Attack", false }, { (int) ampD, "Decay", false },
                                             { (int) ampS, "Sustain", false }, { (int) ampR, "Release", false }, { (int) transpose, "Transpose", true }, { (int) volume, "Volume", false } })
                addAndMakeVisible (knobs.add (new Knob (shared, p, name, 30.0f, centred)));
            startTimerHz (25);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 6);
            auto side = r.removeFromRight (252);
            r.removeFromRight (8);
            auto head = r.removeFromTop (34);
            animal.setBounds (head.removeFromLeft (68));
            title = head.reduced (6, 0);
            const bool quick = shared.program().quick;
            map.onlyKeys = quick;
            wave.setVisible (quick);
            if (quick) { map.setBounds (r.removeFromBottom (24)); r.removeFromBottom (3); wave.setBounds (r); }
            else map.setBounds (r);
            for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (side.getX() + side.getWidth() / 4 * (i % 4), side.getY() + side.getHeight() / 2 * (i / 4), side.getWidth() / 4, side.getHeight() / 2);
        }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (tone::back);
            const auto& p = shared.program();
            g.setColour (p.isEmpty() ? tone::soft : tone::leaf);
            g.setFont (font (13.5f, true));
            g.drawFittedText (p.isEmpty() ? juce::String ("Drop a sample here") : p.name, title, juce::Justification::centredLeft, 1, 0.8f);
            if (! dropping) return;
            g.setColour (tone::gold);
            g.drawRect (getLocalBounds(), 2);
        }
        double getMaxSeconds() const override                   { return Chameleon::maxSampleSeconds; }
        void audioOver (juce::Point<int>, bool over) override   { if (std::exchange (dropping, over) != over) repaint(); }
        bool audioDropped (const AudioPiece& piece, juce::Point<int> p, juce::String& error) override
        {
            audioOver ({}, false);
            if (! shared.program().quick && map.getBounds().contains (p)) return shared.synth.addSample (piece, map.keyAt ((float) (p.x - map.getX())), error);
            return shared.synth.setSample (piece, error);
        }
        bool isInterestedInFileDrag (const juce::StringArray& files) override   { return std::any_of (files.begin(), files.end(), [] (auto& f) { return juce::File (f).isDirectory() || AudioEngine::isAudioFile (juce::File (f)); }); }
        void fileDragEnter (const juce::StringArray&, int, int) override        { audioOver ({}, true); }
        void fileDragExit (const juce::StringArray&) override                   { audioOver ({}, false); }
        void filesDropped (const juce::StringArray& names, int x, int y) override
        {
            audioOver ({}, false);
            if (names.size() == 1 && ! juce::File (names[0]).isDirectory()) { audiodrop::dropFiles (*this, names, [x, y] (int) { return juce::Point<int> (x, y); }); return; }
            juce::Array<juce::File> files;
            for (auto& n : names) files.add (juce::File (n));
            shared.synth.import (files, 0, [keep = shared.keep, s = &shared.synth] (Chameleon::ImportResult r)
            {
                if (r.error.isNotEmpty()) audiodrop::showError ("Chameleon", r.error);
                else s->apply (r);
            });
        }

    private:
        void timerCallback() override
        {
            if (! isShowing()) return;
            if (const auto now = shared.program().name + (shared.program().quick ? "q" : "i"); now != last) { last = now; resized(); repaint(); }
            shared.followNotes();
            for (auto* k : knobs) k->sync();
            wave.tick();
            map.tick();
            animal.tick();
        }
        Shared shared;
        Animal animal;
        WaveView wave;
        KeyMap map;
        juce::OwnedArray<Knob> knobs;
        juce::Rectangle<int> title;
        juce::String last;
        bool dropping = false;
    };

    /** La ventana entera a la escala que toque, con su forma fija. Recuerda el tamaño. */
    class Editor final  : public te::Plugin::EditorComponent
    {
    public:
        Editor (AudioEngine& a, Chameleon& s)  : audio (a), keep (&s), canvas (a, s)
        {
            setOpaque (true);
            addAndMakeVisible (canvas);
            const auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            const auto area = screen != nullptr ? screen->userBounds : juce::Rectangle<float> (1600.0f, 1000.0f);
            const float fits = juce::jmin ((float) area.getWidth() / Canvas::width, (float) (area.getHeight() - 40) / Canvas::height);
            const float size = juce::jlimit (smallest, juce::jmax (smallest, fits), (float) audio.getSettings().getDoubleValue ("chameleonSize", 1.0));
            setSize (juce::roundToInt (Canvas::width * size), juce::roundToInt (Canvas::height * size));
            ready = true;
        }
        bool allowWindowResizing() override                                 { return true; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override   { return &limits; }
        void paint (juce::Graphics& g) override                             { g.fillAll (tone::back); }
        void resized() override
        {
            const float wide = (float) getWidth() / (float) Canvas::width, tall = (float) getHeight() / (float) Canvas::height;
            const bool fits = std::abs (wide * Canvas::height - (float) getHeight()) <= 2.0f;
            const float size = fits ? wide : juce::jmin (wide, tall);
            canvas.setTransform (juce::AffineTransform::scale (size).translated (fits ? 0.0f : std::floor (((float) getWidth() - Canvas::width * size) * 0.5f), fits ? 0.0f : std::floor (((float) getHeight() - Canvas::height * size) * 0.5f)));
            if (ready && isShowing()) audio.getSettings().setValue ("chameleonSize", size);
        }

    private:
        static constexpr float smallest = 0.72f;
        AudioEngine& audio;
        te::Plugin::Ptr keep;
        origin2::ui::WindowLimits limits { *this, smallest, 3.0f, Canvas::width, Canvas::height };
        Canvas canvas;
        bool ready = false;
    };
}

std::unique_ptr<juce::Component> createRackView (AudioEngine& a, Chameleon& s)      { return std::make_unique<RackView> (a, s); }
}

namespace valley::chameleon
{
std::unique_ptr<te::Plugin::EditorComponent> Chameleon::createEditor()
{
    if (owner == nullptr) return {};
    return std::make_unique<ui::Editor> (*owner, *this);
}
}
