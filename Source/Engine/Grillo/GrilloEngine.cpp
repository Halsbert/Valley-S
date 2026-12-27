#include "GrilloEngine.h"

#include <algorithm>
#include <utility>

namespace valley::grillo
{
//==============================================================================
// Nombres de los mandos de efectos y moduladores
namespace
{
    struct ParamNames
    {
        static constexpr int maxNames = 128;

        std::vector<std::string_view> names;
        int8_t fx[numFxTypes][maxNames], mod[numModTypes][maxNames];

        ParamNames()
        {
            std::memset (fx, -1, sizeof (fx));
            std::memset (mod, -1, sizeof (mod));
            for (int t = 0; t < numFxTypes; ++t)  addList (fxTypes[t].params, fx[t]);
            for (int t = 0; t < numModTypes; ++t) addList (modTypes[t].params, mod[t]);
        }

        int find (std::string_view name) const
        {
            for (size_t i = 0; i < names.size(); ++i)
                if (names[i] == name)
                    return (int) i;

            return -1;
        }

        static const ParamNames& get()                  { static const ParamNames n; return n; }

    private:
        void addList (const ParamList& list, int8_t* row)
        {
            for (int p = 0; p < list.n; ++p)
            {
                int i = find (list[p].id);
                if (i < 0) { i = (int) names.size(); names.push_back (list[p].id); }
                if (i < maxNames) row[i] = (int8_t) p;
            }
        }
    };

    constexpr int chords[8][5] = { { 1, 0 }, { 2, 0, 12 }, { 2, 0, 7 }, { 3, 0, 4, 7 }, { 3, 0, 3, 7 }, { 4, 0, 4, 7, 11 }, { 4, 0, 3, 7, 10 }, { 3, 0, 5, 7 } };   // cuántas notas y cuáles

    inline double fraction (double x)                   { return std::fmod (std::fmod (x, 1) + 1, 1); }
}

int paramNameIndex (std::string_view name)              { return ParamNames::get().find (name); }

ParamId parseParamId (std::string_view text, bool master)
{
    ParamId id;

    // f3.mix · m2.rate
    if (text.size() > 3 && (text[0] == 'f' || text[0] == 'm') && text[1] >= '0' && text[1] <= '9')
    {
        size_t i = 1;
        int owner = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9' && i < 10) owner = owner * 10 + (text[i++] - '0');

        if (i < text.size() && text[i] == '.')
        {
            const int name = paramNameIndex (text.substr (i + 1));
            if (name >= 0) { id.kind = text[0] == 'f' ? ParamId::fx : ParamId::mod; id.name = (uint8_t) name; id.owner = owner; }
        }

        return id;
    }

    const int p = (master ? masterParams : soundParams).indexOf (text);
    if (p >= 0) { id.kind = ParamId::sound; id.name = (uint8_t) p; }
    return id;
}

//==============================================================================
Sound::Sound (bool isMaster)  : master (isMaster), params (isMaster ? masterParams : soundParams)
{
    for (int i = 0; i < params.n; ++i)
        base[i] = (float) pNorm (params[i], params[i].def);

    primeValues();
}

void Sound::primeValues()
{
    std::memcpy (cur, base, sizeof (cur));

    for (auto& m : mods)
    {
        std::memcpy (m.cur, m.base, sizeof (m.cur));
        for (int i = 0; i < m.params().n; ++i) { m.val[i] = (float) pDen (m.params()[i], m.base[i]); m.lastSum[i] = m.base[i]; }
    }

    for (auto& f : fx)
    {
        std::memcpy (f.cur, f.base, sizeof (f.cur));
        for (int i = 0; i < f.params().n; ++i) { f.ne[i] = f.base[i]; f.val[i] = (float) pDen (f.params()[i], f.base[i]); f.lastSum[i] = f.base[i]; }
    }
}

void Sound::takeStateFrom (Sound& old)
{
    for (auto& m : mods)
        for (auto& o : old.mods)
            if (o.id == m.id && o.type == m.type)
            {
                m.s = o.s;
                std::memcpy (m.acc, o.acc, sizeof (m.acc));
                std::memcpy (m.accNext, o.accNext, sizeof (m.accNext));
                break;
            }

    for (auto& f : fx)
        if (f.fx == nullptr)
            for (auto& o : old.fx)
                if (o.id == f.id && o.type == f.type && o.fx != nullptr) { f.fx = std::move (o.fx); break; }

    std::memcpy (acc, old.acc, sizeof (acc));
    std::memcpy (shown, old.shown, sizeof (shown));
    level = old.level; peak = old.peak; silent = old.silent; lastVelocity = old.lastVelocity; volume = old.volume; lastNote = old.lastNote;
}

bool Sound::resolve (const ParamId& id, Route& r) const
{
    r = { (ParamId::Kind) id.kind, 0, id.name, 0 };

    if (id.kind == ParamId::sound)
        return id.name < params.n;

    if (id.kind == ParamId::fx)
    {
        for (size_t i = 0; i < fx.size(); ++i)
            if (fx[i].id == id.owner) { r.index = (int) i; r.param = ParamNames::get().fx[fx[i].type][id.name]; return r.param >= 0; }
    }
    else if (id.kind == ParamId::mod)
    {
        for (size_t i = 0; i < mods.size(); ++i)
            if (mods[i].id == id.owner) { r.index = (int) i; r.param = ParamNames::get().mod[mods[i].type][id.name]; return r.param >= 0; }
    }

    return false;
}

void Sound::setCurrent (ParamId::Kind kind, int index, int param, float value)
{
    if (kind == ParamId::sound)     cur[param] = value;
    else if (kind == ParamId::fx)   fx[(size_t) index].cur[param] = value;
    else                            mods[(size_t) index].cur[param] = value;
}

void Sound::route (const Route& r, double amount)
{
    const double d = r.depth * amount;
    if (r.kind == ParamId::sound)     acc[r.param] = (float) (acc[r.param] + d);
    else if (r.kind == ParamId::fx)   { auto& a = fx[(size_t) r.index].acc[r.param]; a = (float) (a + d); }
    else                              { auto& a = mods[(size_t) r.index].accNext[r.param]; a = (float) (a + d); }
}

//==============================================================================
Engine::Engine (double sr)  : sampleRate (sr), punch (sr)
{
    ParamNames::get();
    events.resize ((size_t) maxEvents);
    recL.resize (recSize); recR.resize (recSize);

    for (int i = 0; i < numVoices; ++i)
    {
        voices.push_back (std::make_unique<Voice>());
        voices.back()->prepare (sr, filterMemory.core (i * 2), filterMemory.core (i * 2 + 1));
    }

    for (auto& s : sounds)      s = new Sound (false);
    master = new Sound (true);
    for (auto& p : patterns)    p = new Pattern();
    for (auto& v : hostVolume)  v = -1;
    for (auto& v : hostMacro)   v = -1;
}

Engine::~Engine()
{
    voices.clear();                                     // antes que los sonidos, que son los dueños de las muestras
    for (auto* s : sounds) delete s;
    delete master;
    for (auto* p : patterns) delete p;
    for (int i = 0; i < numRetired; ++i) delete retired[(size_t) i];
    delete changes;
    Garbage g;
    while (takeGarbage (g)) g.destroy();
}

//==============================================================================
// Datos
void Engine::discard (const Garbage& g)
{
    const auto w = garbageWrite.load (std::memory_order_relaxed);
    if (w - garbageRead.load (std::memory_order_acquire) >= garbageSize) { Garbage (g).destroy(); return; }   // nadie recoge: mejor borrar aquí que perder memoria
    garbage[w % garbageSize] = g;
    garbageWrite.store (w + 1, std::memory_order_release);
}

bool Engine::takeGarbage (Garbage& g)
{
    const auto r = garbageRead.load (std::memory_order_relaxed);
    if (r == garbageWrite.load (std::memory_order_acquire)) return false;
    g = garbage[r % garbageSize];
    garbageRead.store (r + 1, std::memory_order_release);
    return true;
}

void Engine::setSound (int track, Sound* s)
{
    auto*& slot = track < 0 ? master : sounds[(size_t) track];
    s->takeStateFrom (*slot);
    Garbage old;
    old.sound = slot;
    discard (old);
    slot = s;

    for (auto& f : s->fx)
        if (f.fx != nullptr) f.fx->setTempo (bpm);
}

void Engine::setPattern (int index, Pattern* p)
{
    std::swap (patterns[(size_t) index], p);
    retirePattern (p);
}

void Engine::setPatternChanges (std::vector<PatternChange>* c)
{
    std::swap (changes, c);

    if (c != nullptr)
    {
        Garbage old;
        old.changes = c;
        discard (old);
    }

    if (playing && hostDriven)
        locate (runBase + (t - (rtOn ? rtOrig : runT)) / spStep());
}

/** Un patrón cambiado puede tener todavía bloqueos en uso: espera a que no quede ninguno. */
void Engine::retirePattern (Pattern* p)
{
    if (p == nullptr) return;

    if (numRetired == (int) retired.size())             // no debería pasar: se quedan sin bloqueos
    {
        for (int i = 0; i < numEvents; ++i) { events[(size_t) i].locks = nullptr; events[(size_t) i].numLocks = 0; events[(size_t) i].pattern = nullptr; }
        for (auto& k : trk) { k.arp.locks = nullptr; k.arp.numLocks = 0; k.arp.pattern = nullptr; }
        releaseRetired();
    }

    retired[(size_t) numRetired++] = p;
    releaseRetired();
}

void Engine::releaseRetired()
{
    for (int i = 0; i < numRetired;)
    {
        const auto* p = retired[(size_t) i];
        bool used = false;
        for (int j = 0; j < numEvents && ! used; ++j) used = events[(size_t) j].pattern == p;
        for (auto& k : trk) used = used || (k.arp.on && k.arp.pattern == p);

        if (used) { ++i; continue; }

        Garbage old;
        old.pattern = retired[(size_t) i];
        discard (old);
        retired[(size_t) i] = retired[(size_t) --numRetired];
    }
}

void Engine::notify (Notice n)
{
    const auto w = noticeWrite.load (std::memory_order_relaxed);
    if (w - noticeRead.load (std::memory_order_acquire) >= noticeSize) return;
    notices[w % noticeSize] = n;
    noticeWrite.store (w + 1, std::memory_order_release);
}

bool Engine::takeNotice (Notice& n)
{
    const auto r = noticeRead.load (std::memory_order_relaxed);
    if (r == noticeWrite.load (std::memory_order_acquire)) return false;
    n = notices[r % noticeSize];
    noticeRead.store (r + 1, std::memory_order_release);
    return true;
}

//==============================================================================
// Transporte
void Engine::updateDelayTempo()
{
    for (auto* s : sounds) for (auto& f : s->fx) if (f.fx != nullptr) f.fx->setTempo (bpm);
    for (auto& f : master->fx) if (f.fx != nullptr) f.fx->setTempo (bpm);
}

void Engine::setTempo (double newBpm)
{
    if (! (newBpm > 0) || newBpm == bpm) return;

    const double pos = (t - runT) / spStep(), original = (t - rtOrig) / spStep();
    bpm = newBpm;
    if (playing) { runT = t - pos * spStep(); if (rtOn) rtOrig = t - original * spStep(); }
    updateDelayTempo();
}

void Engine::setGlobal (const Global& g, bool first)
{
    swing = g.swing;
    numChain = imax (1, imin (g.numChain, (int) chain.size()));
    for (int i = 0; i < numChain; ++i) chain[(size_t) i] = imax (0, imin (g.chain[i], numPatterns - 1));
    const int wanted = imax (0, imin (g.current, numPatterns - 1));

    if (first)
    {
        if (g.bpm > 0) bpm = g.bpm;
        updateDelayTempo();
        chainMode = g.chainMode;
        if (! playing) cur = wanted;
        return;
    }

    if (! hostDriven) setTempo (g.bpm);

    const bool was = chainMode;
    chainMode = g.chainMode;
    if (chainMode && ! was && playing) chainIdx = -1;

    if (! chainMode)
    {
        if (playing) pend = wanted != cur ? wanted : -1;
        else cur = wanted;
    }
}

void Engine::play()
{
    if (playing) return;
    playing = true; runT = t; runBase = 0; numEvents = 0; pend = -1; ++playCount;
    for (auto& k : trk) { k.next = 0; k.cur = -1; }
    if (chainMode) { chainIdx = 0; cur = chain[0]; }
    notify ({ Notice::patternChanged, cur, chainIdx });
}

void Engine::stop()
{
    playing = false; numEvents = 0; pend = -1; rtOn = false;
    for (auto& v : voices) if (v->active && v->gate > 0) v->release();
    for (auto& k : trk) { k.cur = -1; if (k.arp.end >= 0) k.arp.on = false; }
    for (auto* s : sounds) s->numLocked = 0;
}

void Engine::followHost (bool nowPlaying, double steps, double newBpm, double loopEndSteps)
{
    hostDriven = true;
    loopEnd = loopEndSteps;
    const double oldRunT = runT, oldStep = spStep();
    setTempo (newBpm);

    if (! nowPlaying)
    {
        if (playing) stop();
        return;
    }

    if (! playing)
    {
        play();
        locate (steps);
        return;
    }

    double& origin = rtOn ? rtOrig : runT;
    const double expected = runBase + (t - origin) / spStep();

    // Un salto (el bucle, o el ratón) o solo lo que se ha movido por un cambio de tempo
    if (std::abs (steps - expected) > 0.25) { locate (steps); return; }
    const double fix = (t - (steps - runBase) * spStep()) - origin;
    if (std::abs (fix) > 0.01) { runT += fix; if (rtOn) rtOrig += fix; }

    // Los pasos que ya estaban preparados se mueven con el tempo
    if (runT != oldRunT || spStep() != oldStep)
        for (int i = 0; i < numEvents; ++i)
            events[(size_t) i].T = runT + (events[(size_t) i].T - oldRunT) / oldStep * spStep();
}

double Engine::patternLength (int index) const          { return patterns[(size_t) index]->length; }

/** El cambio que manda en esa posición y dónde llega el siguiente. */
const PatternChange& Engine::changeAt (double steps, double& nextFrom) const
{
    size_t i = 0;
    while (i + 1 < changes->size() && (*changes)[i + 1].from <= steps + 1e-6) ++i;
    nextFrom = i + 1 < changes->size() ? (*changes)[i + 1].from : INFINITY;
    return (*changes)[i];
}

/** Se coloca en una posición de Valley: el mismo sitio suena siempre igual, venga de donde venga. */
void Engine::locate (double steps)
{
    const int before = cur, beforeIdx = chainIdx;
    double base = 0;
    numEvents = 0; rtOn = false;

    if (hasChanges())
    {
        double next;
        const auto& c = changeAt (steps, next);
        cur = c.pattern; base = jmax (0, c.from); pend = -1;
    }
    else if (chainMode)
    {
        double total = 0;
        for (int i = 0; i < numChain; ++i) total += patternLength (chain[(size_t) i]);
        double p = steps > 0 ? std::fmod (steps, total) : 0;
        base = steps > 0 ? steps - p : 0;
        chainIdx = 0;

        while (chainIdx + 1 < numChain && p >= patternLength (chain[(size_t) chainIdx]) - 1e-6)
        {
            const double len = patternLength (chain[(size_t) chainIdx]);
            p -= len; base += len; ++chainIdx;
        }

        cur = chain[(size_t) chainIdx];
    }
    else if (pend >= 0) { cur = pend; pend = -1; }

    runBase = base;
    runT = t - (steps - base) * spStep();
    located = true;

    for (int i = 0; i < numTracks; ++i)
    {
        const double pos = (steps - base) * SPEEDS[patterns[(size_t) cur]->tracks[(size_t) i].speed];
        trk[(size_t) i].next = pos > 1 ? (int64_t) std::floor (pos) - 1 : 0;
    }

    if (cur != before || chainIdx != beforeIdx) notify ({ Notice::patternChanged, cur, chainIdx });
}

/** REDISPARO: mientras se mantiene, el patrón vuelve al paso 1 en cada pulso; al soltar recupera su sitio. */
void Engine::retrigger()
{
    const bool want = punchId == 20;
    const double sp = spStep();

    if (want && ! rtOn)
    {
        const double k = std::ceil ((t - runT) / sp - 1e-6);
        rtOrig = runT; rtOn = true; runT += k * sp;
        for (auto& tk : trk) tk.next = 0;
    }
    else if (want)
    {
        while (t - runT >= 4 * sp) { runT += 4 * sp; for (auto& tk : trk) tk.next = 0; }
    }
    else if (rtOn)
    {
        rtOn = false; runT = rtOrig;
        if (hostDriven) { locate (runBase + (t - runT) / sp); return; }

        for (int i = 0; i < numTracks; ++i)
        {
            const double sd = sp / SPEEDS[patterns[(size_t) cur]->tracks[(size_t) i].speed];
            trk[(size_t) i].next = (int64_t) jmax (0, std::ceil ((t - runT) / sd - 0.5));
        }
    }
}

//==============================================================================
// Secuenciador
void Engine::schedule (double T1)
{
    const double sp = spStep();

    for (int guard = 0; guard < 6; ++guard)
    {
        const auto& pat = *patterns[(size_t) cur];
        const double PL = pat.length * sp;
        const bool byChanges = hasChanges() && hostDriven;
        double nextFrom = INFINITY;
        if (byChanges && ! rtOn) changeAt (runBase + (t - runT) / sp, nextFrom);

        const bool switching = byChanges ? nextFrom < INFINITY : chainMode || pend >= 0;
        const double loops = jmax (0, std::floor ((t - runT) / PL));
        const double runEnd = byChanges ? runT + (nextFrom - runBase) * sp : runT + (loops + 1) * PL;

        for (int i = 0; i < numTracks; ++i)
        {
            auto& ts = trk[(size_t) i];
            const double sd = sp / SPEEDS[pat.tracks[(size_t) i].speed];

            for (;;)
            {
                const auto k = ts.next;
                const double nominal = runT + (double) k * sd;
                if (nominal - 0.5 * sd >= T1) break;
                if (switching && nominal >= runEnd - 0.5) break;
                if (runBase + (nominal - runT) / sp >= loopEnd - 0.001) break;     // eso ya será la vuelta siguiente
                ++ts.next;
                scheduleStep (i, pat, k, nominal, sd);
            }
        }

        // Con el margen, porque changeAt da por pasado un cambio que está a 1e-6 semicorcheas
        if (switching && runEnd <= T1 + 2e-6 * sp)
        {
            if (byChanges)
            {
                double after;
                cur = changeAt (nextFrom, after).pattern;
                runBase = nextFrom;
            }
            else
            {
                if (chainMode)       { chainIdx = (chainIdx + 1) % numChain; cur = chain[(size_t) chainIdx]; }
                else if (pend >= 0)  { cur = pend; pend = -1; }
                runBase += (runEnd - runT) / sp;
            }

            runT = runEnd;
            for (auto& ts : trk) ts.next = 0;
            notify ({ Notice::patternChanged, cur, chainIdx });
            continue;
        }

        break;
    }

    located = false;
}

void Engine::scheduleStep (int i, const Pattern& pat, int64_t k, double nominal, double sd)
{
    const auto& tr = pat.tracks[(size_t) i];
    const int idx = (int) (k % tr.length);
    const auto& st = tr.steps[(size_t) idx];

    if (st.numNotes == 0) return;
    if (! conditionOk (st.condition, k / tr.length)) return;
    if (st.probability < 1 && random.next() >= st.probability) return;

    double time = nominal + (k & 1 ? (hostSwing >= 0 ? (double) hostSwing : swing) * 0.5 * sd : 0) + st.shift * sd;

    // Al empezar en mitad del patrón, los pasos que ya habrían sonado no suenan (con 1 ms de margen)
    const double late = located ? t - 0.001 * sampleRate : -INFINITY;
    if (located && nominal >= late && time < t) time = t;
    if (! located && time < t) time = t;

    const int r = imax (1, st.repeats);
    const double gate = jmax (32, jsRound ((r > 1 ? jmin (st.length, 1) / r * 0.85 : st.length) * sd));

    for (int j = 0; j < r; ++j)
    {
        const double T = time + (j * sd) / r;
        if (T < late || numEvents >= maxEvents) continue;

        auto& e = events[(size_t) numEvents++];
        e.T = jmax (T, located ? t : -INFINITY); e.track = i; e.step = idx; e.numNotes = st.numNotes;
        std::memcpy (e.notes, st.notes, sizeof (st.notes));
        e.vel = st.velocity * (j > 0 ? 0.85 : 1); e.gate = gate;
        e.pattern = &pat; e.locks = pat.locks.data() + st.firstLock; e.numLocks = st.numLocks;
    }
}

void Engine::fireEvents (double T1, int n)
{
    if (numEvents == 0) return;

    // Por orden, sin mover los que coinciden (como Array.sort)
    for (int i = 1; i < numEvents; ++i)
    {
        if (events[(size_t) i - 1].T <= events[(size_t) i].T) continue;
        const Event e = events[(size_t) i];
        int j = i;
        for (; j > 0 && events[(size_t) j - 1].T > e.T; --j) events[(size_t) j] = events[(size_t) j - 1];
        events[(size_t) j] = e;
    }

    int kept = 0;

    for (int j = 0; j < numEvents; ++j)
    {
        const auto& e = events[(size_t) j];
        // El margen es para que el redondeo no adelante una muestra lo que cae justo en ella
        if (e.T < T1 - 1e-6) fire (e, imax (0, imin (n - 1, (int) std::floor (e.T - t + 1e-6))));
        else { if (kept != j) events[(size_t) kept] = e; ++kept; }
    }

    numEvents = kept;
}

void Engine::fire (const Event& e, int offset)
{
    auto& cs = *sounds[(size_t) e.track];
    auto& ts = trk[(size_t) e.track];
    ts.cur = e.step; ++ts.trig;

    cs.numLocked = 0;
    double arp = cs.cur[si::arp_on];

    for (int i = 0; i < e.numLocks; ++i)
    {
        const auto& lk = e.locks[i];
        Route r;
        if (! cs.resolve (lk.id, r)) continue;
        if (r.kind == ParamId::sound) { if (r.param == si::arp_on) arp = lk.value; }
        else if (cs.numLocked < Sound::maxLocked) cs.locked[(size_t) cs.numLocked++] = { r.kind, r.index, r.param, lk.value };
    }

    if (arp > 0.5)
    {
        int notes[maxStepNotes];
        std::copy_n (e.notes, e.numNotes, notes);
        arpStart (e.track, notes, e.numNotes, e.vel, e.T, e.gate, &e);
    }
    else
        for (int i = 0; i < e.numNotes; ++i)
            startNote (e.track, e.notes[i], e.vel, e.gate, offset, e.locks, e.numLocks);
}

//==============================================================================
// Voces
const Zone* Engine::pickZone (const Sound& cs, int note, double vel) const
{
    const double vv = jsRound (vel * 127);
    const Zone* first = nullptr;

    for (auto& z : cs.zones)
    {
        if (z.sample == nullptr) continue;
        if (first == nullptr) first = &z;
        if (note >= z.lo && note <= z.hi && vv >= z.vlo && vv <= z.vhi) return &z;
    }

    return first;
}

Voice& Engine::allocate()
{
    for (auto& v : voices)
        if (! v->active) return *v;

    Voice* best = nullptr;

    for (auto& v : voices)
    {
        if (best == nullptr) { best = v.get(); continue; }
        const bool a = v->kill > 0, b = best->kill > 0;
        if ((a && ! b) || (a == b && v->age < best->age)) best = v.get();
    }

    return *best;
}

void Engine::startNote (int i, int n, double vel, double gate, int offset, const Lock* locks, int numLocks)
{
    auto& cs = *sounds[(size_t) i];
    const int note = cs.chop ? 60 : n, slice = cs.chop ? imax (0, n) : 0;
    const Zone* const z = pickZone (cs, note, vel);

    double poly = cs.cur[si::poly];
    for (int j = 0; j < numLocks; ++j)
        if (locks[j].id.kind == ParamId::sound && locks[j].id.name == si::poly) poly = locks[j].value;

    const bool mono = poly < 0.5;
    int count = 0;
    Voice* oldest = nullptr;

    for (auto& v : voices)
        if (v->active && v->sound == i && v->kill == 0)
        {
            if (mono) v->kill = 96;
            else { ++count; if (oldest == nullptr || v->age < oldest->age) oldest = v.get(); }
        }

    if (! mono && count >= 8 && oldest != nullptr) oldest->kill = 96;

    auto& v = allocate();
    v.start (++voiceAge, i, note, vel, gate < 0 ? -1 : jmax (1, jsRound (gate)), offset, z, slice);

    for (int j = 0; j < numLocks; ++j)
        if (locks[j].id.kind == ParamId::sound) v.lock[locks[j].id.name] = locks[j].value;

    initVoice (v, cs);
    cs.lastNote = note; cs.lastVelocity = vel;
}

void Engine::initVoice (Voice& v, Sound& cs)
{
    for (auto& m : cs.mods)
    {
        if (! m.perVoice || m.voiceIndex < 0) continue;
        double* const s = v.ms + m.voiceIndex * 8;
        if (m.type == modEnv)        { s[0] = 1; s[1] = 0; }
        else if (m.type == modRand)  s[2] = random.next() * 2 - 1;
        else if (m.type == modLfo)   { s[0] = -1e9; s[1] = 0; s[2] = 0; s[3] = random.next() * 2 - 1; s[4] = 0; s[5] = 0; }
    }

    voiceMods (v, cs, 0);
    v.computeParams (cs);
    v.engine = iround (v.pe[si::engine]);
    v.computeRegion (cs);
    const bool rev = v.pe[si::rev] > 0.5 && v.engine <= 2;
    v.pos = rev ? v.rb - 1 : v.ra; v.sp = v.pos;
    v.fadeIn = v.ra < 1 && ! rev ? 999 : 0;
    if (v.engine == 6) std::memset (v.ks, 0, sizeof (v.ks));
}

void Engine::voiceMods (Voice& v, Sound& cs, int n)
{
    std::memset (v.acc, 0, sizeof (v.acc));
    const double sr = sampleRate;

    for (auto& m : cs.mods)
    {
        if (! m.perVoice || ! m.active || m.voiceIndex < 0) continue;
        double* const s = v.ms + m.voiceIndex * 8;
        const float* const val = m.val;
        double out = 0;

        switch (m.type)
        {
            case modEnv:
                if (v.rel && s[0] > 0 && s[0] < 3) s[0] = 3;
                if (s[0] == 1)       { s[1] += n / (jmax (1e-4, val[0]) * sr); if (s[1] >= 1) { s[1] = 1; s[0] = 2; } }
                else if (s[0] == 2)  s[1] = val[2] + (s[1] - val[2]) * std::exp ((-4.6 * n) / (jmax (1e-4, val[1]) * sr));
                else if (s[0] == 3)  s[1] *= std::exp ((-4.6 * n) / (jmax (1e-4, val[3]) * sr));
                if (std::isnan (s[1])) s[1] = 0;
                out = s[1] * val[4];
                break;

            case modRand:   out = (val[1] > 0.5f ? (s[2] + 1) / 2 : s[2]) * val[0]; break;
            case modVel:    out = v.velocity * val[0]; break;
            case modKey:    out = (cs.chop ? (v.slice / 15.0) * 2 - 1 : clamp ((v.note - 60) / 24.0, -1, 1)) * val[0]; break;

            case modLfo:
            {
                // NOTA: la fase arranca con cada nota · UNA VEZ: recorre un ciclo y se queda al final
                const double rate = val[2] > 0 ? bpm / 60 / LFO_B[(int) val[2]] : val[1];
                double ph = s[2] + (rate * n) / sr;
                if (val[5] > 1.5f && ph > 0.99999) ph = 0.99999;
                s[2] = ph;
                const double x = lfoShape ((int) val[0], ph + val[4], s, m);
                v.lfoPhase[m.voiceIndex] = (float) std::fmod (ph + val[4], 1);
                s[4] += n / sr;
                out = lfoPost (val, x, s[4], s[5], n);
                break;
            }

            default: break;
        }

        v.modOut[m.voiceIndex] = (float) out;
        for (auto& r : m.routes) if (r.kind == ParamId::sound) v.acc[r.param] = (float) (v.acc[r.param] + r.depth * out);
    }
}

//==============================================================================
// Arpegiador
void Engine::arpStart (int i, const int* notes, int numNotes, double vel, double T, double dur, const Event* from)
{
    const auto& cs = *sounds[(size_t) i];
    auto& a = trk[(size_t) i].arp;
    const int* chord = chords[(int) pDen (soundParams[si::arp_chord], cs.cur[si::arp_chord])];
    const int octaves = cs.chop ? 1 : (int) pDen (soundParams[si::arp_oct], cs.cur[si::arp_oct]);
    const bool byChord = ! cs.chop && numNotes <= 1;
    const int numBase = byChord ? chord[0] : numNotes;
    const bool wasHeld = a.on && a.end < 0 && dur < 0;

    a.count = 0;
    for (int o = 0; o < octaves; ++o)
        for (int j = 0; j < numBase && a.count < (int) std::size (a.list); ++j)
            a.list[a.count++] = (byChord ? notes[0] + chord[1 + j] : notes[j]) + 12 * o;

    std::sort (a.list, a.list + a.count);
    a.vel = vel; a.on = true; a.end = dur > 0 ? T + dur : -1;
    a.pattern = from != nullptr ? from->pattern : nullptr;
    a.locks = from != nullptr ? from->locks : nullptr;
    a.numLocks = from != nullptr ? from->numLocks : 0;
    if (! wasHeld) { a.idx = -1; a.dir = 1; a.next = jmax (T, t); }
}

void Engine::arpRun (double T1, int n)
{
    const double sp = spStep();

    for (int i = 0; i < numTracks; ++i)
    {
        auto& a = trk[(size_t) i].arp;
        if (! a.on || a.count == 0) continue;
        const auto& cur_ = sounds[(size_t) i]->cur;
        const int mode = (int) pDen (soundParams[si::arp_mode], cur_[si::arp_mode]);
        const double rate = jmax (16, ARP_B[(int) pDen (soundParams[si::arp_rate], cur_[si::arp_rate])] * 4 * sp);
        const double gate = jmax (32, jsRound (rate * pDen (soundParams[si::arp_gate], cur_[si::arp_gate])));

        for (int guard = 0; a.on && a.next < T1 && guard < 64; ++guard)
        {
            if (a.end >= 0 && a.next >= a.end - 1) { a.on = false; break; }
            const int off = imax (0, imin (n - 1, (int) std::floor (a.next - t))), N = a.count;

            if (mode == 4)
                for (int j = 0; j < N; ++j) startNote (i, a.list[j], a.vel, gate, off, a.locks, a.numLocks);
            else
            {
                if (mode == 0)       a.idx = (a.idx + 1) % N;
                else if (mode == 1)  a.idx = a.idx < 0 ? N - 1 : (a.idx - 1 + N) % N;
                else if (mode == 2)
                {
                    if (N == 1) a.idx = 0;
                    else { a.idx += a.dir; if (a.idx >= N - 1) { a.idx = N - 1; a.dir = -1; } else if (a.idx <= 0) { a.idx = 0; a.dir = 1; } }
                }
                else a.idx = (int) std::floor (random.next() * N);

                startNote (i, a.list[imax (0, imin (a.idx, N - 1))], a.vel, gate, off, a.locks, a.numLocks);
            }

            ++trk[(size_t) i].trig;
            a.next += rate;
        }
    }
}

void Engine::arpFromHeld (int i, double vel, double T)
{
    auto& ts = trk[(size_t) i];
    int sorted[maxHeldNotes];
    std::copy_n (ts.held, ts.numHeld, sorted);
    std::sort (sorted, sorted + ts.numHeld);
    arpStart (i, sorted, ts.numHeld, vel, T, -1, nullptr);
}

//==============================================================================
// Notas en directo
void Engine::noteOn (int i, int n, double v, int offset)
{
    auto& ts = trk[(size_t) i];

    if (sounds[(size_t) i]->cur[si::arp_on] > 0.5f)
    {
        if (std::find (ts.held, ts.held + ts.numHeld, n) == ts.held + ts.numHeld && ts.numHeld < maxHeldNotes) ts.held[ts.numHeld++] = n;
        arpFromHeld (i, v, t + offset);
    }
    else startNote (i, n, v, -1, offset, nullptr, 0);

    ++ts.trig;
    if (recArm && playing) recordLive (i, n, v, offset);
}

void Engine::noteOff (int i, int n, int offset)
{
    auto& ts = trk[(size_t) i];

    for (auto& v : voices)
        if (v->active && v->sound == i && v->gate < 0 && (sounds[(size_t) i]->chop ? v->slice : v->note) == n)
        {
            if (offset > v->delay) v->gate = offset - v->delay;     // termina en su muestra
            else v->release();
        }

    if (auto* const end = ts.held + ts.numHeld, *const k = std::find (ts.held, end, n); k != end)
    {
        std::copy (k + 1, end, k);
        --ts.numHeld;
    }

    if (ts.arp.on && ts.arp.end < 0)
    {
        if (ts.numHeld == 0) ts.arp.on = false;
        else arpFromHeld (i, ts.arp.vel, t + offset);
    }
}

void Engine::allNotesOff()
{
    for (auto& v : voices) if (v->active && v->gate < 0) v->release();
    for (auto& k : trk) { k.numHeld = 0; if (k.arp.end < 0) k.arp.on = false; }
}

void Engine::panic()
{
    for (auto& v : voices) v->finish();
    for (auto& k : trk) { k.arp.on = false; k.numHeld = 0; }
    numEvents = 0;
}

void Engine::recordLive (int i, int n, double v, int offset)
{
    auto& tr = patterns[(size_t) cur]->tracks[(size_t) i];
    const double sd = spStep() / SPEEDS[tr.speed];
    const auto k = (int64_t) jsRound ((t + offset - runT) / sd);
    const int idx = (int) (((k % tr.length) + tr.length) % tr.length);
    auto& st = tr.steps[(size_t) idx];

    // Suena ya en la vuelta siguiente; el proyecto se entera por el aviso
    if (st.numNotes == 0) { st = {}; st.velocity = v; }
    if (std::find (st.notes, st.notes + st.numNotes, (int16_t) n) == st.notes + st.numNotes && st.numNotes < maxStepNotes) st.notes[st.numNotes++] = (int16_t) n;
    notify ({ Notice::stepRecorded, cur, i, idx, n, v });
}

//==============================================================================
// Moduladores
double Engine::lfoShape (int shape, double ph, double* st, const Modulator& m)
{
    const double cyc = std::floor (ph), f = ph - cyc;

    switch (shape)
    {
        case 0: return fsin (f);
        case 1: return f < 0.25 ? f * 4 : f < 0.75 ? 2 - f * 4 : f * 4 - 4;
        case 2: return 2 * f - 1;
        case 3: return 1 - 2 * f;
        case 4: return f < 0.5 ? 1 : -1;

        case 5: case 6:
        {
            if (cyc != st[0]) { st[0] = cyc; st[1] = st[3]; st[3] = random.next() * 2 - 1; }
            if (shape == 5) return st[3];
            const double x = (1 - std::cos (PI * f)) / 2;
            return st[1] + (st[3] - st[1]) * x;
        }

        case 7:
        {
            const int N = (int) m.points.size();
            if (N == 0) return 0;
            const double x = f * N;
            const int i = (int) std::floor (x);
            const double a = m.points[(size_t) (i % N)];
            return a + (m.points[(size_t) ((i + 1) % N)] - a) * (x - i);
        }

        case 8:
        {
            if (m.table.empty()) return 0;
            const double x = f * SHP_N;
            const auto i = (size_t) x;
            const double a = m.table[i];
            return a + ((double) m.table[i + 1] - a) * (x - (double) i);
        }

        default: return 0;
    }
}

/** Polaridad, retardo, subida, cantidad y suavizado de un LFO. */
double Engine::lfoPost (const float* val, double x, double el, double& smooth, int n) const
{
    double env = 1;
    if (val[8] > 0.0015 || val[7] > 0.0015) env = el < val[8] ? 0 : jmin (1, (el - val[8]) / jmax (1e-4, val[7]));
    double o = (val[6] > 0.5f ? (x + 1) / 2 : x) * env * val[3];

    if (val[9] > 0.001)
    {
        const double tau = 0.001 + (double) val[9] * val[9] * 0.5;
        smooth += (o - smooth) * (1 - std::exp (-n / (tau * sampleRate)));
        return smooth;
    }

    smooth = o;
    return o;
}

void Engine::evalMod (Modulator& m, Sound& cs, int ti, int n)
{
    const auto& P = m.params();
    float* const val = m.val;

    for (int p = 0; p < P.n; ++p)
    {
        const double x = (double) m.cur[p] + m.acc[p];
        if (x != m.lastSum[p]) { m.lastSum[p] = x; val[p] = (float) pDen (P[p], x); }
    }

    if (m.perVoice) return;

    auto& s = m.s;
    double out = 0;

    switch (m.type)
    {
        case modLfo:
        {
            double ph;

            if (val[2] > 0)
            {
                const double per = LFO_B[(int) val[2]];
                if (playing) ph = beats() / per; else { s.ph += ((bpm / 60 / per) * n) / sampleRate; ph = s.ph; }
            }
            else { s.ph += ((double) val[1] * n) / sampleRate; ph = s.ph; }

            if (s.ph > 1e6) s.ph -= std::floor (s.ph);
            const double x = lfoShape ((int) val[0], ph + val[4], s.st, m);
            s.phs = fraction (ph + val[4]);
            // RETARDO y SUBIDA se reinician con cada nota de la pista (en el máster, al empezar a sonar)
            const int64_t tg = ti >= 0 ? (int64_t) trk[(size_t) ti].trig : playCount;
            if (tg != s.trigger) { s.trigger = tg; s.el = 0; }
            s.el += n / sampleRate;
            out = lfoPost (val, x, s.el, s.smooth, n);
            break;
        }

        case modStep:
        {
            const double N = jmax (1, val[1]);
            double idx = val[0] == 0 ? (ti >= 0 ? jmax (0, trk[(size_t) ti].cur) : std::floor (beats() * 4)) : std::floor (beats() / STEP_B[(int) val[0]]);
            idx = std::fmod (std::fmod (idx, N) + N, N);
            s.idx = (int) idx;
            const double tg = m.values.empty() ? 0 : m.values[(size_t) s.idx % m.values.size()], gl = val[2];
            s.lev = gl > 0.001 ? s.lev + (tg - s.lev) * (1 - std::exp (-n / (gl * gl * 0.5 * sampleRate))) : tg;
            out = s.lev * val[3];
            break;
        }

        case modFollow:
        {
            const int src = (int) val[0];
            const double x = src == 0 ? cs.level : src == 1 ? inLev : src == 2 ? mLev : src - 3 < numTracks ? sounds[(size_t) (src - 3)]->level : 0;
            const double c = x > s.lev ? 1 - std::exp (-n / (val[1] * sampleRate)) : 1 - std::exp (-n / (val[2] * sampleRate));
            s.lev += (x - s.lev) * c;
            out = clamp (s.lev * val[3], 0, 1) * val[4];
            break;
        }

        case modMacro: out = (double) val[0] * val[1]; break;

        case modScript:
            if (m.script.isValid())
            {
                const double b = beats();
                const double r = m.script.evaluate ({ t / sampleRate, b, ti >= 0 ? (double) trk[(size_t) ti].cur : 0, std::fmod (b / 4, 1), (double) cs.lastNote, cs.lastVelocity, val[0], val[1] }, random);
                out = std::isnan (r) ? 0 : clamp (r, -1, 1) * val[2];
            }
            break;

        default: break;
    }

    s.out = out;
}

void Engine::setHostValues (const HostValue* values, int num)
{
    hostValues = values;
    numHostValues = num;
    hostSwing = -1;

    if (std::exchange (hostSwitches, false))
    {
        const auto restore = [] (Sound& s)
        {
            s.muted = s.mute; s.soloed = s.solo;
            for (auto& m : s.mods) m.active = m.on;
            for (auto& f : s.fx)   f.active = f.on;
        };

        for (auto* s : sounds) restore (*s);
        restore (*master);
    }

    for (int i = 0; i < num; ++i)
    {
        const auto& h = values[i];
        auto& cs = h.sound < 0 ? *master : *sounds[(size_t) h.sound];
        const bool on = h.value >= 0.5f;

        switch (h.what)
        {
            case HostValue::swing:  hostSwing = h.value; break;
            case HostValue::mute:   cs.muted = on;  hostSwitches = true; break;
            case HostValue::solo:   cs.soloed = on; hostSwitches = true; break;

            case HostValue::active:
                if (h.id.kind == ParamId::fx) { for (auto& f : cs.fx)   if (f.id == h.id.owner) f.active = on; }
                else                          { for (auto& m : cs.mods) if (m.id == h.id.owner) m.active = on; }
                hostSwitches = true;
                break;

            case HostValue::param:
            {
                // prepareMods lo repite en cada bloque, pero va después de que empiecen las notas, y hay mandos que solo
                // cuentan ahí (INICIO, ARPEGIO…). Si Grillo tiene un carril para lo mismo, manda el suyo
                const auto& pat = *patterns[(size_t) cur];
                const auto& lanes = h.sound < 0 ? pat.masterLanes : pat.tracks[(size_t) h.sound].lanes;
                const auto same = [&h] (const Lane& l) { return l.id.kind == h.id.kind && l.id.name == h.id.name && l.id.owner == h.id.owner; };
                Route r;
                if (! (playing && std::any_of (lanes.begin(), lanes.end(), same)) && cs.resolve (h.id, r)) cs.setCurrent (r.kind, r.index, r.param, h.value);
                break;
            }
        }
    }
}

void Engine::prepareMods (Sound& cs, int ti, int n, const std::vector<Lane>* lanes)
{
    std::memcpy (cs.cur, cs.base, sizeof (cs.cur));
    for (auto& m : cs.mods) std::memcpy (m.cur, m.base, sizeof (m.cur));
    for (auto& f : cs.fx)   std::memcpy (f.cur, f.base, sizeof (f.cur));

    // Lo que mueve Valley hace de mando
    if (const float v = hostVolume[ti >= 0 ? ti : numTracks]; v >= 0) cs.cur[ti >= 0 ? (int) si::vol : 0] = v;
    for (auto& m : cs.mods) if (m.hostMacro >= 0 && hostMacro[m.hostMacro] >= 0) m.cur[0] = hostMacro[m.hostMacro];

    for (int i = 0; i < numHostValues; ++i)
    {
        const auto& h = hostValues[i];
        Route r;
        if (h.what == HostValue::param && h.sound == ti && cs.resolve (h.id, r)) cs.setCurrent (r.kind, r.index, r.param, h.value);
    }

    if (playing && lanes != nullptr)
    {
        const double pos = (t - runT) / spStep();

        for (auto& ln : *lanes)
        {
            Route r;
            if (ln.points.empty() || ! cs.resolve (ln.id, r)) continue;
            const double v = laneValue (ln.points.data(), (int) ln.points.size(), ln.length, pos);
            if (v >= 0) cs.setCurrent (r.kind, r.index, r.param, (float) v);
        }
    }

    for (int i = 0; i < cs.numLocked; ++i) { const auto& lk = cs.locked[(size_t) i]; cs.setCurrent (lk.kind, lk.index, lk.param, lk.value); }

    std::memset (cs.acc, 0, sizeof (cs.acc));
    for (auto& f : cs.fx)   std::memset (f.acc, 0, sizeof (f.acc));
    for (auto& m : cs.mods) std::memset (m.accNext, 0, sizeof (m.accNext));

    for (auto& m : cs.mods)
    {
        if (! m.active) { m.s.out = 0; continue; }
        evalMod (m, cs, ti, n);
        if (m.perVoice) continue;
        for (auto& r : m.routes) cs.route (r, m.s.out);
    }
}

//==============================================================================
// Audio
FxContext Engine::fxContext()
{
    FxContext e;
    e.bpm = bpm; e.spStep = spStep(); e.t = t; e.runT = runT; e.playing = playing;
    e.trackLevels = trackLevels; e.seed = &fxSeed;
    return e;
}

void Engine::runFx (Sound& cs, float* L, float* R, int n)
{
    auto context = fxContext();

    for (auto& f : cs.fx)
    {
        const auto& FP = f.params();

        for (int p = 0; p < FP.n; ++p)
        {
            const double x = clamp ((double) f.cur[p] + f.acc[p], 0, 1);
            if (x != f.lastSum[p]) { f.lastSum[p] = x; f.ne[p] = (float) x; f.val[p] = (float) pDen (FP[p], x); }
        }

        if (f.active && f.fx != nullptr) f.fx->process (L, R, n, f.val, context);
    }
}

/** ¿Hay algo que no es un número o que se ha disparado? */
static bool isBroken (const float* L, const float* R, int n)
{
    double sum = 0;
    for (int j = 0; j < n; ++j) sum += (double) L[j] + R[j];
    return ! (sum <= 1e9 && sum >= -1e9);
}

/** Reinicia los efectos (y las voces) de un sonido que ha dado un valor no numérico. */
void Engine::heal (Sound& cs, int i)
{
    for (auto& f : cs.fx) if (f.fx != nullptr) f.fx->clear();
    if (i >= 0) for (auto& v : voices) if (v->active && v->sound == i) v->finish();
    if (! healed) { healed = true; notify ({ Notice::soundHealed, i }); }
}

void Engine::processTrack (int i, int n, bool anySolo)
{
    auto& cs = *sounds[(size_t) i];
    prepareMods (cs, i, n, &patterns[(size_t) cur]->tracks[(size_t) i].lanes);

    float *const L = tL, *const R = tR;
    std::memset (tL, 0, sizeof (tL));
    std::memset (tR, 0, sizeof (tR));
    Voice* newest = nullptr;
    bool any = false;
    const VoiceContext vc { sampleRate, &random };

    for (auto& p : voices)
    {
        auto& v = *p;
        if (! v.active || v.sound != i) continue;
        any = true;
        voiceMods (v, cs, n); v.computeParams (cs);
        if (newest == nullptr || v.age > newest->age) newest = &v;
        v.render (vc, cs, L, R, n);
    }

    if (newest != nullptr)
        for (auto& m : cs.mods)
            if (m.perVoice && m.active && m.voiceIndex >= 0)
                for (auto& r : m.routes)
                    if (r.kind != ParamId::sound) cs.route (r, newest->modOut[m.voiceIndex]);

    if (i == selected)
        for (int p = 0; p < cs.params.n; ++p)
            cs.shown[p] = newest != nullptr ? newest->ne[p] : (float) clamp ((double) cs.cur[p] + cs.acc[p], 0, 1);

    for (auto& m : cs.mods)
    {
        std::memcpy (m.acc, m.accNext, sizeof (m.acc));
        if (! m.perVoice) continue;
        const bool has = newest != nullptr && m.voiceIndex >= 0;
        m.s.out = has ? newest->modOut[m.voiceIndex] : 0;
        m.s.phs = has ? newest->lfoPhase[m.voiceIndex] : -1;
    }

    if (any) cs.silent = 0; else cs.silent += n;

    if (! cs.fx.empty() && cs.silent < sampleRate * 12) runFx (cs, L, R, n);
    else for (auto& f : cs.fx) for (int p = 0; p < f.params().n; ++p) f.ne[p] = (float) clamp ((double) f.cur[p] + f.acc[p], 0, 1);

    if (! any && cs.silent >= sampleRate * 12) { cs.level *= 0.9; trackLevels[i] = cs.level; return; }

    if (isBroken (L, R, n))
    {
        std::memset (tL, 0, sizeof (tL));
        std::memset (tR, 0, sizeof (tR));
        heal (cs, i);
    }

    const bool audible = ! cs.muted && (! anySolo || cs.soloed);
    float peak = 0;

    for (int j = 0; j < n; ++j)
    {
        const float a = std::abs (L[j]), b = std::abs (R[j]);
        if (a > peak) peak = a;
        if (b > peak) peak = b;
        if (audible) { mL[j] += L[j]; mR[j] += R[j]; }
    }

    if (peak > 1e-5) cs.silent = 0;
    cs.level = peak; trackLevels[i] = cs.level;
    if (peak > cs.peak) cs.peak = peak;
}

void Engine::processMaster (int n)
{
    auto& cs = *master;
    auto& pat = *patterns[(size_t) cur];
    prepareMods (cs, -1, n, &pat.masterLanes);
    for (auto& m : cs.mods) std::memcpy (m.acc, m.accNext, sizeof (m.acc));
    for (int p = 0; p < cs.params.n; ++p) cs.shown[p] = (float) clamp ((double) cs.cur[p] + cs.acc[p], 0, 1);

    float *const L = mL, *const R = mR;
    if (! cs.fx.empty()) runFx (cs, L, R, n);

    if (isBroken (L, R, n))
    {
        std::memset (mL, 0, sizeof (mL));
        std::memset (mR, 0, sizeof (mR));
        heal (cs, -1);
    }

    // Punch-in. Con REDISPARO, su carril sigue la línea de tiempo original
    const double base = rtOn ? rtOrig : runT;
    const auto laneStep = [&] { return (int) std::fmod (jmax (0, std::floor ((t - base) / spStep())), jmax (1, jmin (stepsPerTrack, std::ceil (pat.length)))); };
    int id = livePunch > 0 ? livePunch : 0;

    if (livePunch == 0)
    {
        if (hostPunch > 0)  id = hostPunch;
        else if (playing)   id = pat.punch[(size_t) laneStep()];
    }
    else if (recArm && playing)
    {
        const int k = laneStep(), v = imax (0, livePunch);
        if (pat.punch[(size_t) k] != v) { pat.punch[(size_t) k] = v; notify ({ Notice::punchRecorded, cur, k, v }); }
    }

    punchId = id;
    auto context = fxContext();
    punch.process (L, R, n, id, context);

    // Volumen y limitador suave
    const double g1 = dbg (pDen (masterParams[0], cs.shown[0]));
    if (cs.volume < 0) cs.volume = g1;
    const double dg = (g1 - cs.volume) / n;
    double g = cs.volume, peak = 0;

    const auto limit = [&peak] (double x)
    {
        const double a = std::abs (x);
        if (a > 0.85) x = std::copysign (0.85 + 0.15 * std::tanh ((a - 0.85) / 0.15), x);
        if (std::isnan (x)) x = 0;
        if (a > peak) peak = a;
        return (float) x;
    };

    for (int i = 0; i < n; ++i)
    {
        const double l = L[i] * g, r = R[i] * g;
        g += dg;
        L[i] = limit (l); R[i] = limit (r);
    }

    cs.volume = g1; mLev = peak;
}

void Engine::process (const float* inL, const float* inR, float* outL, float* outR, int n)
{
    const double T1 = t + n;
    double ip = 0;

    if (inL != nullptr)
        for (int i = 0; i < n; ++i)
            ip = jmax (ip, jmax (std::abs (inL[i]), std::abs (inR != nullptr ? inR[i] : inL[i])));

    inLev = ip;
    if (ip > inPk) inPk = ip;

    if (playing) { retrigger(); schedule (T1); }
    fireEvents (T1, n);
    arpRun (T1, n);
    if (numRetired > 0) releaseRetired();

    std::memset (mL, 0, sizeof (mL));
    std::memset (mR, 0, sizeof (mR));
    bool anySolo = false;
    for (auto* s : sounds) anySolo = anySolo || s->soloed;
    for (int i = 0; i < numTracks; ++i) processTrack (i, n, anySolo);
    processMaster (n);

    if (monitor && inL != nullptr)
        for (int i = 0; i < n; ++i) { mL[i] += inL[i]; mR[i] += inR != nullptr ? inR[i] : inL[i]; }

    if (rec.on) { if (rec.fromOutput) runSampling (mL, mR, n); else runSampling (inL, inR, n); }

    for (int i = 0; i < n; ++i)
    {
        outL[i] = mL[i]; outR[i] = mR[i];
        pkL = jmax (pkL, std::abs (mL[i])); pkR = jmax (pkR, std::abs (mR[i]));
    }

    t = T1;
    if (! playing) freeBeats += n / spStep() / 4;
}

void Engine::reset()
{
    stop();
    panic();
    for (auto* s : sounds) { s->level = 0; s->peak = 0; s->silent = 1e9; s->volume = -1; for (auto& f : s->fx) if (f.fx != nullptr) f.fx->clear(); for (auto& m : s->mods) m.s = {}; }
    { auto& s = *master; s.volume = -1; for (auto& f : s.fx) if (f.fx != nullptr) f.fx->clear(); for (auto& m : s.mods) m.s = {}; }
    punch.clear(); punchId = 0;
    t = 0; runT = 0; freeBeats = 0; playCount = 0;
    for (auto& k : trk) k.trig = 0;
    random = {}; fxSeed = 22222;
    inLev = mLev = 0;
    releaseRetired();
}

//==============================================================================
// Grabación de muestras
void Engine::startSampling (bool fromOutput, double threshold, double maxSeconds)
{
    rec.on = true; rec.wait = threshold > 0; rec.fromOutput = fromOutput; rec.thr = threshold;
    rec.max = maxSeconds * sampleRate; rec.len = 0;
    preW = 0; preCount = 0;
}

void Engine::stopSampling()
{
    if (! rec.on) return;
    rec.on = false;
    notify ({ Notice::recordingEnded, 0, 0, 0, 0, rec.len });
}

void Engine::runSampling (const float* xl, const float* xr, int n)
{
    auto w = recWritten.load (std::memory_order_relaxed);
    const auto limit = recRead.load (std::memory_order_acquire) + recSize;
    const auto store = [&] (float l, float r) { if (w < limit) { recL[w % recSize] = l; recR[w % recSize] = r; ++w; rec.len += 1; } };

    for (int i = 0; i < n && rec.on; ++i)
    {
        const float l = xl != nullptr ? xl[i] : 0, r = xr != nullptr ? xr[i] : l;

        if (rec.wait)
        {
            if (jmax (std::abs (l), std::abs (r)) < rec.thr)
            {
                preL[preW] = l; preR[preW] = r; preW = (preW + 1) & 511; preCount = imin (preCount + 1, 480);
                continue;
            }

            rec.wait = false;       // con lo que sonaba justo antes (10 ms)
            for (int j = preCount; j > 0; --j) store (preL[(preW - j + 512) & 511], preR[(preW - j + 512) & 511]);
        }

        store (l, r);
        if (rec.len >= rec.max) { recWritten.store (w, std::memory_order_release); stopSampling(); return; }
    }

    recWritten.store (w, std::memory_order_release);
}

int Engine::readSampled (float* L, float* R, int max)
{
    const auto r = recRead.load (std::memory_order_relaxed);
    const int n = (int) std::min<uint64_t> (recWritten.load (std::memory_order_acquire) - r, (uint64_t) max);
    for (int i = 0; i < n; ++i) { L[i] = recL[(r + (uint64_t) i) % recSize]; R[i] = recR[(r + (uint64_t) i) % recSize]; }
    recRead.store (r + (uint64_t) n, std::memory_order_release);
    return n;
}

//==============================================================================
void Engine::fillStatus (Status& s)
{
    const auto& cs = selected >= 0 ? *sounds[(size_t) selected] : *master;

    s.time = t; s.playing = playing; s.position = currentPosition(); s.beats = beats();
    s.pattern = cur; s.chainIndex = chainIdx; s.punch = punchId; s.selected = selected;
    s.recording = rec.on ? (rec.wait ? 1 : 2) : 0; s.recordedSeconds = rec.on ? rec.len / sampleRate : 0;
    s.masterL = (float) pkL; s.masterR = (float) pkR; s.input = (float) inPk;
    pkL = pkR = inPk = 0;

    for (int i = 0; i < numTracks; ++i)
    {
        s.steps[i] = trk[(size_t) i].cur; s.triggers[i] = trk[(size_t) i].trig;
        s.levels[i] = (float) sounds[(size_t) i]->peak; sounds[(size_t) i]->peak = 0;
    }

    s.numVoices = s.numHeads = s.numGrains = 0;

    for (auto& p : voices)
    {
        const auto& v = *p;
        if (! v.active) continue;
        ++s.numVoices;
        if (v.sound != selected || v.sample == nullptr) continue;
        if (const double h = v.head(); h >= 0 && s.numHeads < Status::maxHeads) s.heads[s.numHeads++] = (float) h;
        if (v.engine == 1 || v.engine == 2)
            for (int k = 0; k < v.numGrains && s.numGrains < Status::maxGrains; ++k) s.grains[s.numGrains++] = (float) (v.gP[k] / v.sample->length());
    }

    s.numParams = cs.params.n;
    std::memcpy (s.params, cs.shown, sizeof (s.params));
    s.numMods = imin ((int) cs.mods.size(), Status::maxMods);
    s.numFx = imin ((int) cs.fx.size(), Status::maxFx);

    for (int i = 0; i < s.numMods; ++i)
    {
        const auto& m = cs.mods[(size_t) i];
        s.modOut[i] = (float) m.s.out; s.modStep[i] = m.s.idx; s.modPhase[i] = m.type == modLfo ? (float) m.s.phs : -1;
    }

    for (int i = 0; i < s.numFx; ++i)
    {
        const auto& f = cs.fx[(size_t) i];
        std::memcpy (s.fx[i], f.ne, sizeof (f.ne));
        s.gainReduction[i] = f.fx != nullptr ? (float) f.fx->gainReduction() : 0;
    }
}
}
