#pragma once

#include "Common.h"

/**
    Comping tipo Logic («Quick Swipe Comping») para las carpetas de tomas, de MIDI y de audio.

    Un comp es una lista de secciones seguidas, sin huecos, que cubre todo el clip; cada sección
    dice qué toma suena en ese trozo (o silencio). Se guarda en el clip (VALLEYCOMPS) y se «realiza»
    para que el clip suene así:
      - Audio: se calcula un archivo con las secciones y fundidos cruzados en cada unión
        (potencia constante, lineal o en S; 10 ms por defecto) y el clip pasa a leer ese archivo.
      - MIDI: las notas que empiezan dentro de cada sección se copian a una toma oculta del clip.

    Unidades de las secciones: en audio, segundos desde el principio de la carpeta; en MIDI,
    tiempos (beats) en las coordenadas de las notas del clip.
*/
namespace valley::comp
{
    enum class Curve { equalPower = 0, linear, sCurve };

    struct Section
    {
        int take = 0;            // toma que suena (-1 = silencio)
        double start = 0.0, end = 0.0;
    };

    struct Settings
    {
        double xfadeMs = 10.0;
        Curve curve = Curve::equalPower;
        bool quickSwipe = true;
    };

    //==============================================================================
    bool isMidi (te::Clip&);
    /** Tramo que cubren los comps (en las unidades del clip). */
    juce::Range<double> getRange (te::Clip&);
    /** Paso a tiempos absolutos del proyecto (para dibujar) y vuelta. */
    double unitToBeat (te::Clip&, double unit);
    double beatToUnit (te::Clip&, double beat);

    // Comps
    int getNumComps (te::Clip&);
    /** Comp que suena (-1 = suena una toma entera). */
    int getActiveComp (te::Clip&);
    juce::String getCompName (te::Clip&, int);
    /** Crea un comp a partir de la toma actual y lo deja sonando. */
    int createComp (te::Clip&);
    int duplicateComp (te::Clip&, int);
    void renameComp (te::Clip&, int, const juce::String&);
    void deleteComp (te::Clip&, int);
    void setActiveComp (te::Clip&, int);
    /** Se llama al elegir una toma entera: el clip deja de sonar como comp. */
    void deactivate (te::Clip&);

    std::vector<Section> getSections (te::Clip&);
    void setSections (te::Clip&, std::vector<Section>);
    /** Ordena, junta y ajusta al tramo: secciones seguidas sin huecos. */
    std::vector<Section> normalise (std::vector<Section>, juce::Range<double> range);

    // Edición (si no hay comp, se crea uno)
    void swipe (te::Clip&, int take, double a, double b);
    void selectSectionAt (te::Clip&, int take, double t);
    void setSectionTake (te::Clip&, int section, int take);
    /** Borde entre la sección boundary-1 y boundary. */
    void moveBoundary (te::Clip&, int boundary, double t);
    /** Mueve una sección entera (las vecinas se adaptan; la primera y la última no se mueven). */
    void moveSection (te::Clip&, int section, double newStart);
    int findSection (const std::vector<Section>&, double t);

    // Ajustes de la carpeta
    Settings getSettings (te::Clip&);
    void setSettings (te::Clip&, const Settings&);

    /** Recorte de una toma (con Quick Swipe apagado). */
    juce::Range<double> getTakeTrim (te::Clip&, int take);
    void setTakeTrim (te::Clip&, int take, juce::Range<double>);
    /** Tramo con audio de una toma (audio: dónde empieza y acaba su archivo). */
    juce::Range<double> getTakeExtent (te::Clip&, int take);

    //==============================================================================
    /** Hace que el clip suene como el comp activo (si hace falta). */
    void realise (te::Clip&);
    bool needsRealise (te::Clip&);
    /** Mientras se arrastra no se recalcula el audio (se hace al soltar). */
    void setEditing (bool);
    bool isEditing();

    /** Toma MIDI oculta donde suena el comp (-1 si no hay). */
    int getMidiCompList (te::MidiClip&);

    /** Calcula el audio de un comp (lo usa realise; también la autoprueba). */
    bool renderAudio (te::Clip&, const std::vector<Section>&, const Settings&, juce::AudioBuffer<float>& out, double& sampleRate);

    /** Archivo de audio de una toma. */
    juce::File getTakeFile (te::Clip&, int take);

    /** Si se ha movido el clip de audio (sin cambiar su largo), las tomas lo acompañan. */
    void followClipMove (te::Clip&);

    /** Se olvidan los comps (al aplanar o dejar una sola toma). */
    void removeAll (te::Clip&);
    /** Quita una toma de la carpeta y arregla los comps (sus secciones pasan a silencio). */
    void takeRemoved (te::Clip&, int take);
}
