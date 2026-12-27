#pragma once

#include "GrilloFx.h"
#include "GrilloScript.h"

#include <array>
#include <atomic>

// El motor de Grillo: 16 sonidos, 64 voces, moduladores, secuenciador, efectos y punch-in.
//
// Los datos (sonidos, patrones, muestras) se preparan fuera del hilo de audio (GrilloProject.h) y aquí solo se
// cambian de sitio: lo que se deja de usar vuelve por takeGarbage() para borrarlo también fuera.
namespace valley::grillo
{
    constexpr int numTracks = 16, numPatterns = 16, stepsPerTrack = 64, numVoices = 64;
    constexpr int maxStepNotes = 24, maxHeldNotes = 128;
    constexpr int NMV = 16;                             // moduladores por voz
    constexpr int maxHostMacros = 16;                   // macros que Valley puede automatizar

    //==============================================================================
    // Datos ya preparados

    struct Sample
    {
        std::string id;
        std::vector<float> left, right;                 // right vacío: los dos canales son iguales
        double sampleRate = 48000;
        int waveFrames = 0;                             // posiciones de la tabla de ondas
        std::vector<float> wave;                        // waveFrames × WT_LV × WT_S
        std::vector<float> partials;                    // waveFrames × 32

        int length() const                              { return (int) left.size(); }
        const float* L() const                          { return left.data(); }
        const float* R() const                          { return right.empty() ? left.data() : right.data(); }
        bool isMono() const                             { return right.empty(); }

        /** Voces que lo están tocando: no se puede borrar mientras queden. */
        mutable std::atomic<int> voices { 0 };
    };

    using SamplePtr = std::shared_ptr<const Sample>;

    /** Un mando escrito como en los proyectos («cut», «f3.mix», «m2.rate»), sin texto. */
    struct ParamId
    {
        enum Kind : uint8_t { sound, fx, mod, none };
        uint8_t kind = none;
        uint8_t name = 0;                               // del sonido: su número; de efectos y moduladores: su nombre
        int32_t owner = 0;                              // id del efecto o del modulador
    };

    struct Route    { ParamId::Kind kind; int index, param; double depth; };
    struct Zone     { SamplePtr sample; double root = 60, cents = 0; int lo = 0, hi = 127, vlo = 0, vhi = 127; };

    struct Modulator
    {
        int id = 0, type = 0, voiceIndex = -1;
        int hostMacro = -1;                             // la automatiza Valley con este número
        bool on = true, perVoice = false;
        bool active = true;                             // como «on», pero lo puede cambiar Valley mientras suena
        float base[maxModParams] {}, cur[maxModParams] {}, acc[maxModParams] {}, accNext[maxModParams] {}, val[maxModParams] {};
        double lastSum[maxModParams];                   // con qué se calculó val (para no repetir la cuenta)
        std::vector<double> points, values;             // LFO «DIBUJO» y modulador PASOS
        std::vector<float> table;                       // LFO «PUNTOS»
        std::vector<Route> routes;
        Script script;

        struct State
        {
            double out = 0, ph = 0, st[4] { -1e9, 0, 0, 0 }, lev = 0, el = 0, phs = 0, smooth = 0;
            int idx = 0;
            int64_t trigger = -1;
        } s;

        const ParamList& params() const                 { return modTypes[type].params; }
    };

    struct FxSlot
    {
        int id = 0, type = 0;
        bool on = true, active = true;
        float base[maxFxParams] {}, cur[maxFxParams] {}, acc[maxFxParams] {}, ne[maxFxParams] {};
        double val[maxFxParams] {}, lastSum[maxFxParams];
        std::unique_ptr<Effect> fx;                     // vacío si el motor ya tiene uno con este id y tipo

        const ParamList& params() const                 { return fxTypes[type].params; }
    };

    struct LockedParam  { ParamId::Kind kind; int index, param; float value; };

    /** Un sonido (o el máster) con todo lo que necesita para sonar. */
    struct Sound
    {
        explicit Sound (bool isMaster);

        bool master, chop = false, mute = false, solo = false;
        bool muted = false, soloed = false;             // como los dos de antes, pero los puede cambiar Valley mientras suena
        const ParamList& params;
        float base[maxParams] {}, cur[maxParams] {}, acc[maxParams] {}, shown[maxParams] {};
        std::vector<Modulator> mods;
        std::vector<FxSlot> fx;
        std::vector<Zone> zones;
        std::vector<double> slices { 0.0 };

        static constexpr int maxLocked = 256;
        std::array<LockedParam, maxLocked> locked;
        int numLocked = 0;

        double level = 0, peak = 0, silent = 1e9, lastVelocity = 0.8, volume = -1;
        int lastNote = 60;

        /** Valores listos para sonar desde el primer bloque. Se llama al terminar de prepararlo. */
        void primeValues();
        /** Se queda con lo que estaba en marcha en el anterior: efectos, fases de los moduladores… */
        void takeStateFrom (Sound& old);
        bool resolve (const ParamId&, Route& out) const;
        void setCurrent (ParamId::Kind, int index, int param, float value);
        void route (const Route&, double amount);
    };

    struct Lock     { ParamId id; float value; };

    /** Un mando cualquiera que lleva Valley, de 0 a 1. De encender o apagar: desde 0,5, encendido. */
    struct HostValue
    {
        enum What : uint8_t { param, mute, solo, active, swing };
        What what = param;
        int8_t sound = -1;                              // -1: el máster
        ParamId id;                                     // en «active», de qué efecto o modulador (su nombre no cuenta)
        float value = 0;
    };

    struct Lane     { ParamId id; double length = 16; std::vector<Point> points; };

    struct Step
    {
        int numNotes = 0;                               // 0: paso vacío
        int16_t notes[maxStepNotes] {};
        double velocity = 0.8, length = 1, probability = 1, shift = 0;
        int repeats = 1, condition = 0, firstLock = 0, numLocks = 0;
    };

    struct Track    { int length = 16, speed = 3; std::array<Step, stepsPerTrack> steps; std::vector<Lane> lanes; };

    struct Pattern
    {
        double length = 16;                             // en semicorcheas
        std::array<Track, numTracks> tracks;
        std::vector<Lane> masterLanes;
        std::array<int, stepsPerTrack> punch {};
        std::vector<Lock> locks;
    };

    /** Nombres de los mandos de efectos y moduladores, numerados para no comparar textos al sonar. */
    int paramNameIndex (std::string_view name);
    ParamId parseParamId (std::string_view text, bool master);

    //==============================================================================
    class Engine;

    struct VoiceContext { double sr; Random* rng; };

    class Voice
    {
    public:
        ~Voice()                                        { finish(); }

        void prepare (double sampleRate, float* memL, float* memR)  { flt.prepare (sampleRate, memL, memR); }

        void start (int64_t age, int sound, int note, double velocity, double gate, int offset, const Zone*, int slice);
        void release();
        /** Se calla de golpe y suelta su muestra. */
        void finish();
        void computeParams (const Sound&);
        void computeRegion (const Sound&);
        void render (const VoiceContext&, const Sound&, float* outL, float* outR, int n);
        /** Posición de lectura (0..1) para la pantalla; -1 si no tiene. */
        double head() const;

        bool active = false, rel = false;
        int sound = -1, note = 60, slice = 0, engine = 0, kill = 0;
        int64_t age = 0;
        double velocity = 1, gate = 0;
        const Sample* sample = nullptr;                 // el que cuenta en Sample::voices
        float lock[maxParams] {}, acc[maxParams] {}, ne[maxParams] {}, pe[maxParams] {};
        double ms[NMV * 8] {};
        float modOut[NMV] {}, lfoPhase[NMV] {};
        double pos = 0, sp = 0, ra = 0, rb = 0;
        int fadeIn = 0, numGrains = 0;
        static constexpr int maxGrains = 64;
        double gP[maxGrains] {};
        float ks[8192] {};

    private:
        double lastSum[maxParams];
        bool sumsValid = false;
        bool done = false, fresh = false, ended = false, mono = false, hasZone = false;
        double zoneRoot = 60, zoneCents = 0;
        int delay = 0;
        int aS = 0, fS = 0;
        double aL = 0, fL = 0, pg = -1, pl = 0, pr = 0, pcn = -1;
        double ph = 0, oph = 0, cph = 0, mph = 0, mprev = 0, scan = 0, gNext = 0;
        double ksLP = 0, dcx = 0, dcy = 0, exc = 0, vph = 0;
        int ksW = 0;

        float bL[BS] {}, bR[BS] {}, AE[BS] {}, FE[BS] {};
        float gI[maxGrains] {}, gL[maxGrains] {}, gR[maxGrains] {};
        int gA[maxGrains] {}, gN[maxGrains] {}, gO[maxGrains] {};
        float aPh[32] {}, aAm[32] {}, aTg[32] {}, aInc[32] {};
        float vs[64] {}, ve[16] {}, vcm[48] {}, vcc[48] {};
        StereoFilter flt;

        void spawn (double position, double inc, double len, double off, double gl, double gr, double age);
        void renderGrains (const Sample&, int n);
        void sampler (const VoiceContext&, int s0, int n, double ratio);
        void stretch (const VoiceContext&, int s0, int n, double ratio);
        void granular (const VoiceContext&, int s0, int n, double ratio);
        void wavetable (const VoiceContext&, int s0, int n, double f0);
        void fm (const VoiceContext&, int s0, int n, double f0);
        void additive (const VoiceContext&, int s0, int n, double f0);
        void physical (const VoiceContext&, int s0, int n, double f0);
        void vocoder (const VoiceContext&, int s0, int n, double f0);
        void oscillator (const VoiceContext&, int s0, int n, double f0);
        void post (const VoiceContext&, int s0, int n, float* outL, float* outR);

        friend class Engine;
    };

    //==============================================================================
    /** Los 32 efectos punch-in del máster. */
    class Punch
    {
    public:
        explicit Punch (double sampleRate);
        void process (float* L, float* R, int n, int id, FxContext&);
        void clear();

    private:
        static constexpr int N = 1 << 19, M = N - 1;
        double sr;
        std::vector<float> hl, hr;
        int64_t w = 0;
        int id = 0, k = 0;
        double mix = 0, seg = 0, len = 1, rp = 0, rate = 1, d = 0, env = 0, tt = 0, ch = 0, cl = 0, cr = 0, pg = 0;
        SimpleSvf f1;
        int eN, ew = 0;
        std::vector<float> el, er;
        double eg = 0, elp = 0, erp = 0, eHold = 0;
        float tmpL[BS] {}, tmpR[BS] {};
        PitchShift ugL { 1 << 14 }, ugR { 1 << 14 };
        FreezeFx fz;
        VinylFx vy, vr, tp;
        MultibandFx ot;
        std::unique_ptr<Effect> pn, sf, rm;
        double vFreeze[maxFxParams], vPan[maxFxParams], vVinyl[maxFxParams], vRadio[maxFxParams], vShift[maxFxParams], vRing[maxFxParams], vCrush[maxFxParams], vTape[maxFxParams];

        struct Send { int id; std::unique_ptr<Effect> fx; double v[maxFxParams]; double g = 0, hold = 0; bool on = false; float bl[BS] {}, br[BS] {}; };
        std::array<Send, 2> sends;

        void begin (int newId, const FxContext&);
        double read (const std::vector<float>& b, double p) const    { return ringRead (b.data(), M, p); }
    };

    //==============================================================================
    /** Cambios de patrón a lo largo del tema (automatización de Valley): desde «from» (en semicorcheas) suena «pattern». */
    struct PatternChange { double from; int pattern; };

    /** Avisos del motor para la interfaz. */
    struct Notice
    {
        enum Type { patternChanged, stepRecorded, punchRecorded, recordingEnded, soundHealed };
        Type type;
        int a = 0, b = 0, c = 0, d = 0;
        double value = 0;
    };

    /** Lo que enseña la interfaz (unas 55 veces por segundo). */
    struct Status
    {
        static constexpr int maxMods = 64, maxFx = 64, maxHeads = 8, maxGrains = 48;

        double time = 0, position = -1, beats = 0, recordedSeconds = 0;
        bool playing = false;
        int pattern = 0, chainIndex = 0, recording = 0, numVoices = 0, punch = 0, selected = 0;
        int steps[numTracks] {};
        uint32_t triggers[numTracks] {};
        float levels[numTracks] {}, masterL = 0, masterR = 0, input = 0;
        int numParams = 0, numMods = 0, numFx = 0, numHeads = 0, numGrains = 0;
        float params[maxParams] {}, modOut[maxMods] {}, modPhase[maxMods] {}, fx[maxFx][maxFxParams] {}, gainReduction[maxFx] {}, heads[maxHeads] {}, grains[maxGrains] {};
        int modStep[maxMods] {};
    };

    class Engine
    {
    public:
        explicit Engine (double sampleRate);
        ~Engine();

        const double sampleRate;
        Random random;

        //==============================================================================
        // Datos. Todo esto se llama desde el hilo que procesa.
        void setSound (int track, Sound*);              // -1: máster. El motor se queda con él
        void setPattern (int index, Pattern*);
        void setPatternChanges (std::vector<PatternChange>*);

        struct Global { double bpm = 120, swing = 0; bool chainMode = false; int numChain = 1, current = 0; int chain[256] {}; };
        /** first: al cargar un proyecto (no espera al final del patrón ni recoloca nada). */
        void setGlobal (const Global&, bool first);

        /** Lo que ya no se usa, para borrarlo desde otro hilo. Devuelve false si no queda nada. */
        struct Garbage
        {
            Sound* sound = nullptr;
            Pattern* pattern = nullptr;
            std::vector<PatternChange>* changes = nullptr;
            Global* global = nullptr;
            std::vector<double>* times = nullptr;

            void destroy()                              { delete sound; delete pattern; delete changes; delete global; delete times; *this = {}; }
        };
        bool takeGarbage (Garbage&);
        void discard (const Garbage&);

        //==============================================================================
        // Transporte y notas
        void play();
        void stop();
        /** Valley manda: antes de cada bloque, si suena, en qué semicorchea va, a qué tempo y dónde acaba el bucle. */
        void followHost (bool playing, double steps, double bpm, double loopEndSteps = INFINITY);
        bool isPlaying() const                          { return playing; }

        void noteOn (int track, int note, double velocity, int offset = 0);
        void noteOff (int track, int note, int offset = 0);
        void allNotesOff();
        void panic();
        /** Lo deja como recién creado, sin perder los sonidos ni los patrones. */
        void reset();

        /** 0: el del patrón; 1..32: ese; -1: ninguno (y al grabar, borra). */
        void setPunch (int id)                          { livePunch = id; }
        /** El que pide la automatización de Valley (0: ninguno). No se graba en el patrón. */
        void setHostPunch (int id)                      { hostPunch = id; }
        void setSelected (int track)                    { selected = track; }
        void setRecording (bool on)                     { recArm = on; }
        void setMonitoring (bool on)                    { monitor = on; }
        /** Mandos que lleva Valley (0..1); negativo: el del propio Grillo. Volumen 16: máster. */
        void setHostVolume (int track, float n)         { hostVolume[track] = n; }
        void setHostMacro (int index, float n)          { hostMacro[index] = n; }
        /** Los demás mandos que lleva Valley ahora mismo. Antes de cada bloque y de sus notas: las que empiecen ya salen
            con esos valores. La lista tiene que seguir ahí hasta la siguiente llamada. */
        void setHostValues (const HostValue*, int num);

        //==============================================================================
        /** Como mucho BS muestras. La entrada puede ser nula. */
        void process (const float* inL, const float* inR, float* outL, float* outR, int n);

        /** Grabación de muestras: de la entrada o de la salida de Grillo. */
        void startSampling (bool fromOutput, double threshold, double maxSeconds);
        void stopSampling();
        /** Lee lo grabado (desde otro hilo). */
        int readSampled (float* L, float* R, int max);

        bool takeNotice (Notice&);                      // desde otro hilo
        void fillStatus (Status&);

        double currentPosition() const                  { return playing ? (t - runT) / spStep() : -1; }
        int currentPattern() const                      { return cur; }
        const Sound& soundAt (int track) const          { return track < 0 ? *master : *sounds[(size_t) track]; }
        double time() const                             { return t; }

    private:
        double t = 0;                                   // reloj del motor, en muestras
        double runT = 0;                                // cuándo empezó el patrón que suena
        double runBase = 0;                             // en qué semicorchea de Valley empezó
        double loopEnd = INFINITY;                      // fin del bucle de Valley, en semicorcheas
        bool located = false;                           // recién colocado: lo que ya pasó no suena
        int64_t voiceAge = 0;
        std::array<Sound*, numTracks> sounds {};
        Sound* master = nullptr;
        std::array<Pattern*, numPatterns> patterns {};
        std::vector<PatternChange>* changes = nullptr;
        std::vector<std::unique_ptr<Voice>> voices;
        FilterMemory filterMemory { numVoices * StereoFilter::coresNeeded };

        struct Arp
        {
            bool on = false;
            int list[maxHeldNotes * 4] {}, count = 0, idx = -1, dir = 1;
            double next = 0, end = -1, vel = 1;
            const Pattern* pattern = nullptr;           // de quién son los bloqueos
            const Lock* locks = nullptr;
            int numLocks = 0;
        };

        struct TrackState { int64_t next = 0; int cur = -1; uint32_t trig = 0; int held[maxHeldNotes] {}, numHeld = 0; Arp arp; };
        std::array<TrackState, numTracks> trk;

        struct Event { double T; int track, step, numNotes; int16_t notes[maxStepNotes]; double vel, gate; const Pattern* pattern; const Lock* locks; int numLocks; };
        static constexpr int maxEvents = 1024;
        std::vector<Event> events;                      // reservado al crear el motor
        int numEvents = 0;

        double bpm = 120, swing = 0;
        bool chainMode = false;
        std::array<int, 256> chain {};
        int numChain = 1, cur = 0, pend = -1, chainIdx = 0;
        bool playing = false, recArm = false, monitor = false, hostDriven = false;
        double freeBeats = 0;
        int selected = 0, livePunch = 0, hostPunch = 0, punchId = 0;
        int64_t playCount = 0;
        bool rtOn = false;
        double rtOrig = 0;
        Punch punch;
        double inLev = 0, mLev = 0, pkL = 0, pkR = 0, inPk = 0;
        double trackLevels[numTracks] {};
        float hostVolume[numTracks + 1], hostMacro[maxHostMacros], hostSwing = -1;
        const HostValue* hostValues = nullptr;
        int numHostValues = 0;
        bool hostSwitches = false;                      // Valley ha encendido o apagado algo
        uint32_t fxSeed = 22222;
        bool healed = false;

        float tL[BS] {}, tR[BS] {}, mL[BS] {}, mR[BS] {}, preL[512] {}, preR[512] {};
        int preW = 0, preCount = 0;

        // Muestreo
        struct { bool on = false, wait = false, fromOutput = false; double thr = 0, max = 0, len = 0; } rec;
        std::vector<float> recL, recR;                  // circular, lo vacía otro hilo
        std::atomic<uint64_t> recWritten { 0 }, recRead { 0 };
        static constexpr uint32_t recSize = 1 << 18;    // más de 5 segundos de margen para vaciarlo
        void runSampling (const float* l, const float* r, int n);

        // Basura y avisos
        static constexpr uint32_t garbageSize = 1024, noticeSize = 256;
        std::array<Garbage, garbageSize> garbage;
        std::atomic<uint32_t> garbageWrite { 0 }, garbageRead { 0 };
        std::array<Pattern*, 64> retired {};
        int numRetired = 0;
        void retirePattern (Pattern*);
        void releaseRetired();

        std::array<Notice, noticeSize> notices;
        std::atomic<uint32_t> noticeWrite { 0 }, noticeRead { 0 };
        void notify (Notice);

        double spStep() const                           { return (sampleRate * 60) / bpm / 4; }
        double beats() const                            { return playing ? (t - runT) / spStep() / 4 : freeBeats; }
        void setTempo (double newBpm);
        void updateDelayTempo();
        void locate (double steps);
        bool hasChanges() const                         { return changes != nullptr && ! changes->empty(); }
        const PatternChange& changeAt (double steps, double& nextFrom) const;
        double patternLength (int index) const;
        void retrigger();
        void schedule (double T1);
        void scheduleStep (int track, const Pattern&, int64_t k, double nominal, double sd);
        void fireEvents (double T1, int n);
        void fire (const Event&, int offset);
        void startNote (int track, int note, double vel, double gate, int offset, const Lock* locks, int numLocks);
        const Zone* pickZone (const Sound&, int note, double vel) const;
        Voice& allocate();
        void initVoice (Voice&, Sound&);
        void voiceMods (Voice&, Sound&, int n);
        void arpStart (int track, const int* notes, int numNotes, double vel, double T, double dur, const Event* from);
        void arpFromHeld (int track, double vel, double T);
        void arpRun (double T1, int n);
        void recordLive (int track, int note, double vel, int offset);
        void evalMod (Modulator&, Sound&, int track, int n);
        double lfoShape (int shape, double phase, double* state, const Modulator&);
        double lfoPost (const float* val, double x, double el, double& smooth, int n) const;
        void prepareMods (Sound&, int track, int n, const std::vector<Lane>*);
        void runFx (Sound&, float* L, float* R, int n);
        void processTrack (int track, int n, bool anySolo);
        void heal (Sound&, int track);
        void processMaster (int n);
        FxContext fxContext();
    };
}
