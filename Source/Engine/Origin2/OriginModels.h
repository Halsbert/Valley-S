#pragma once

#include "OriginOscillator.h"

#include <atomic>
#include <complex>
#include <string>

/*
    Los modelos de los filtros: cómo se llama cada uno, a qué familia pertenece, qué mueve en él Morph, desde dónde conviene empezar y cuánto cuesta. Y sus cuentas,
    menos las de los catorce primeros, que siguen en OriginFilter.cpp. Sin JUCE.

    Cada modelo nuevo tiene tres partes, y las tres salen de los mismos números:
      - aimModel, una vez por tramo y voz: del corte, la resonancia y Morph a los mandos de su núcleo, que van en línea recta hasta el siguiente;
      - runModel, en cada muestra (OriginKernels.cpp): lo que suena;
      - ModelCurve: lo que se dibuja. Las pruebas comparan lo que suena con esto (Tests/Origin/medir_filtros.py).

    Ninguno copia a otro sintetizador: son las estructuras conocidas de cada circuito (docs/ORIGIN_2.md, §14), hechas aquí, con la media exacta en todo lo que satura.
*/
namespace valley::origin2
{
    enum class Family { ladder, analog, lowpass, highpass, band, morph, dual, eq, voice, comb, flanger, phaser, space, digital, numFamilies };
    /** Con qué cuentas se hace. early: los catorce primeros. */
    enum class Kernel { early, sections, ota, diode, state, sallen, scream, strings, dirty, flanger, phaser, diffusor, tank, modal, ring, shifter, hold };
    /** Lo que mueve Morph, para escribirlo y leerlo. */
    enum class Morphs { fat, percent, stops, vowels, talk, octaves, semitones, gain, width, stages, taps, chord, material, spread, bits, slope };

    /** Por dónde tiene sentido que esté el corte: fuera de ahí, al elegir el modelo no se oiría nada, y se lleva a su sitio. */
    enum class Place { lowpass, highpass, middle, low, high, note, throat, room, centre };
    struct PlaceRange { float start, low, high; };
    PlaceRange rangeOf (Place);

    struct ModelInfo
    {
        const char* name;                       // entero, como sale en la automatización
        const char* brief;                      // dentro de su familia, en el menú
        Family family;
        Kernel kernel;
        Morphs morphs;
        const char* morph;                      // cómo se llama Morph en este modelo
        const char* help;                       // y qué hace
        const char* stops;                      // Morphs::stops: lo que hay a cada lado y en medio, separado por barras
        Place place;
        float res, start;                       // la resonancia con la que se oye lo que hace (0: cualquiera) y el Morph con el que empieza
        float cost;                             // lo que cuesta en una voz, como costFixed en el motor
    };
    const ModelInfo& modelInfo (int model);
    /** Los de una familia, en el orden del menú. */
    std::vector<int> byFamily (Family);
    /** De la misma familia y con los mandos diciendo lo mismo: se cambia uno por otro y el sonido sigue siendo el que era. */
    bool areKin (int a, int b);
    /** Los nombres de todos, en su orden: las opciones del parámetro. */
    std::vector<std::string> modelNames();
    const char* familyName (Family);
    const char* familyHelp (Family);

    /** Lo que dice la tabla de un modelo, en JSON: para las pruebas. */
    std::string describeModel (int model);
    /** El valor de Morph (0–100) como se lee en ese modelo, y al revés: false si no se entiende. */
    std::string morphText (int model, float value);
    bool morphValue (int model, const std::string& text, float& value);

    /** Lo que se le pide a un modelo: el corte en Hz; la resonancia y Morph, de 0 a 1. */
    struct Tuning { float hz = 1000, res = 0, morph = 0; };

    /** Un filtro dibujado: hasta cuatro puntos, cada uno una sección de dos polos, puestos dos veces. Morph va de la primera a la segunda, y Cutoff los mueve a todos. */
    struct FilterDrawing
    {
        enum Kind { none, bell, lowpass, highpass, lowShelf, highShelf, numKinds };
        static constexpr int most = 4;
        static constexpr float reach = 5.0f, lowest = -36.0f, highest = 24.0f;      // octavas a cada lado del corte, y decibelios
        /** Dónde está respecto al corte y a qué altura: lo que sube o baja o, en los pasos bajo y alto, su nivel en ese punto (la resonancia). */
        struct Place { float octaves = 0, dB = 0; bool operator== (const Place&) const = default; };
        struct Node { int kind = none; Place at[2]; bool operator== (const Node&) const = default; };
        Node nodes[most];
        bool operator== (const FilterDrawing&) const = default;
        /** Entre las dos, con Morph de 0 a 1. */
        Place place (int node, float morph) const   { const auto &a = nodes[node].at[0], &b = nodes[node].at[1]; return { a.octaves + (b.octaves - a.octaves) * morph, a.dB + (b.dB - a.dB) * morph }; }
        /** El de serie: dos picos que se cruzan delante de un paso bajo que se abre. */
        static FilterDrawing initial();
        /** Como se guarda: por cada punto, su clase y, en milésimas, dónde está en A y en B. false si no se entiende. */
        std::string text() const;
        bool read (const std::string&);
        static const char* kindName (int kind);
    };

    /** El dibujo, de la ventana al audio sin esperas, como LfoCurveBox: si le pilla a medias, sigue con el que tenía. */
    class FilterDrawingBox
    {
    public:
        void write (const FilterDrawing&);
        void read (FilterDrawing& into, unsigned& seen) const;

    private:
        std::atomic<unsigned> version { 0 };
        std::array<std::array<std::atomic<float>, 5>, FilterDrawing::most> data {};
    };

    /** Los mandos de un modelo en un tramo: qué es cada uno lo sabe su núcleo. Solo se copian los que usa. */
    struct ModelMoves
    {
        static constexpr int most = 22;
        ModelMoves() = default;
        ModelMoves (const ModelMoves& o)        { *this = o; }
        ModelMoves& operator= (const ModelMoves& o)
        {
            used = o.used;
            for (int i = 0; i < used; ++i) r[i] = o.r[i];
            return *this;
        }
        /** Los de otra voz, quietos donde acaban: para la que no suena a su lado. */
        void still (const ModelMoves& o)        { used = o.used; for (int i = 0; i < used; ++i) r[i].jump (o.r[i].target); }
        int used = 0;
        Ramp r[most];
    };

    /** La línea de retardo de un filtro: estéreo y trenzada. filled: lo escrito desde que se enciende; más atrás no hay nada, y así no hace falta borrarla.
        eased: si se enciende con la nota puesta, cuánto hace. Lo que entra lo hace poco a poco: si no, el corte volvería en cada vuelta.
        owner: de qué modelo es lo que hay en ella (−1: de nadie). */
    struct CombLine
    {
        static constexpr int always = 1 << 24;
        float* data = nullptr;
        int at = 0, filled = 0, eased = always, owner = -1;
        void empty()                            { at = filled = eased = 0; }
        /** El que llega se la encuentra vacía. Los dos signos de un comb son el mismo dueño: se la pasan sonando. */
        void take (int model)                   { if (isComb (model)) model = combPlus; if (owner != model) { if (owner >= 0) empty(); owner = model; } }
    };

    /** Las constantes que dependen de la frecuencia a la que se calcula: la red de desfase que separa las dos bandas laterales. */
    struct PhaseNetwork
    {
        static constexpr int poles = 6;
        float rate = 0;
        f4 a[poles] {}, b[poles] {};
        void prepare (float highRate);
    };

    /** Lo que hace falta para calcular un modelo durante n muestras. Dos voces a la vez: { izquierda y derecha de una, izquierda y derecha de la otra }. */
    struct ModelCall
    {
        int model = 0, n = 0;
        f4* memory = nullptr;                   // lo que recuerda: statesOf (model)
        const f4* in = nullptr;
        f4* out = nullptr;
        f4 k;                                   // por dónde va cada voz en su tramo; avanza de medio en medio
        const ModelMoves *p = nullptr, *q = nullptr;
        CombLine* lines[2] {};
        int lineLength = 0, tankLength = 0;     // de cada cuerda, y de todo lo que hay, en muestras de aquí
        float easing = 1;                       // cuánto entra en cada muestra lo que se enciende a medias
        const PhaseNetwork* network = nullptr;
    };

    /** El más grave que cabe en una línea. */
    inline constexpr float lowestComb = 32.0f;
    /** Cuántas líneas como la de un comb hacen falta, como mucho, para un modelo. */
    inline constexpr int mostStrings = 4;

    /** Diffusor: la primera línea mide un periodo del corte; las demás, partes que no casan. */
    inline constexpr int mostSmears = 8;
    inline constexpr float smearRatios[mostSmears] = { 1.0f, 0.7821f, 0.6180f, 0.4836f, 0.3819f, 0.3027f, 0.2360f, 0.1843f };

    /** Los modelos que tienen dentro una línea de retardo: solo puede haber uno a la vez en cada filtro. */
    bool usesLine (int model);
    /** Los que doblan hacia abajo lo que les llegue por encima de lo que se oye: saturan por dentro, toman muestras o van a menos frecuencia. */
    bool foldsHighs (int model);
    /** Los que se dibujan: los demás no son una curva (un ring, un desplazador, una sala). */
    bool hasCurve (int model);
    constexpr bool isLadder (int model)         { return model <= ladderHigh24 || (model >= ladderLow6 && model <= ladderDirty); }
    /** Los SVF de siempre: con Fat a cero, suenan como siempre; con él, son secciones como las demás. */
    constexpr bool wasPlain (int model)         { return model >= svfLow12 && model <= svfNotch; }
    /** A los que Morph les empuja la resonancia dentro de la cadena (OriginFilter.cpp). */
    constexpr bool isPushed (int model)         { return isLadder (model) || wasPlain (model); }
    /** Los que son secciones de dos polos: cuántas, cuáles empiezan otra vez desde la entrada (un bit cada una) y a cuáles les afecta Fat. */
    struct SectionShape { int count = 1; unsigned fresh = 0, fat = 1; };
    SectionShape sectionShape (int model);
    /** Lo que recuerda de una muestra a otra. */
    int statesOf (int model);

    /** seconds: lo que ha pasado desde la última vez (0: la voz empieza). jump: sin rampa. drawing: para el que se dibuja (null: el de serie). */
    void aimModel (int model, const Tuning&, float highRate, ModelMoves&, float perStep, float seconds, bool jump, const FilterDrawing* drawing = nullptr);
    void runModel (const ModelCall&);
    /** Lo que da cada frecuencia en un modelo con los mandos en un sitio, sin saturar, calculado a 192 kHz. Se prepara una vez y se pregunta por cada punto. */
    class ModelCurve
    {
    public:
        ModelCurve (int model, const Tuning&, const FilterDrawing* = nullptr);
        std::complex<float> at (float hz) const;

    private:
        struct Part { float turn = 1, k = 1, m0 = 0, m1 = 0, m2 = 0; };         // una sección; turn: la tangente de su corte
        int model, count = 0;
        unsigned fresh = 0;
        float dry = 0;
        Tuning t;
        Part parts[8];
        ModelMoves moves;
    };
    /** Lo que está haciendo, en una línea: dónde cae el segundo filtro, qué notas tiene el acorde, cuánto dura la sala… Vacío si la curva ya lo dice todo. */
    std::string modelCaption (int model, const Tuning&);
    /** Los que tienen tantos dientes que hay que dibujarlos punto a punto. */
    bool isDense (int model);

    /** El Morph de un acorde o de un material está quieto alrededor de cada parada y pasa de una a otra deprisa: así se afina sin buscarlo. */
    float settled (float x);
}
