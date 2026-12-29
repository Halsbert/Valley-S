#pragma once

#include "ChameleonMap.h"

#include <map>

/*
    Poner cada grabación en su sitio: qué nota es, con qué fuerza se tocó, qué toma, y dónde empieza cada golpe de un ritmo. Sin JUCE.
*/
namespace valley::chameleon
{
    struct Pitch
    {
        double hz = 0;                          // 0: no tiene una nota clara
        double clarity = 0;                     // de 0 a 1
        double note() const;                    // en semitonos MIDI, con decimales
    };
    /** De 25 Hz a 4,2 kHz, en varios sitios después del ataque. */
    Pitch findPitch (const std::vector<float>& left, const std::vector<float>& right, double rate);

    /** Lo que dice el nombre de un archivo: «Steinway_Sus_F#3_vl2_rr1.wav». */
    struct NameParts
    {
        int note = -1;                          // con C4 = 60; −1: no lo dice
        int layer = -1;                         // de más floja a más fuerte (v1, vl2, soft, mf…)
        int take = -1;                          // rr1, RR_2, var3…
        int number = -1;                        // un número suelto que podría ser una nota MIDI
        std::string stem;                       // lo que queda: la articulación o el instrumento
    };
    NameParts readName (const std::string& fileName);

    struct ImportFile
    {
        std::string name;                       // con su carpeta, relativo a la que se ha soltado
        double heard = -1;                      // la nota que suena, si se ha medido (con decimales); −1: no se sabe
    };
    struct Imported
    {
        std::vector<Zone> zones;                // sample: el número del archivo
        std::vector<std::string> stems;         // las articulaciones que hay, de más a menos archivos
        std::vector<int> files;                 // cuántos tiene cada una
        bool pitched = false;                   // falso: una muestra por tecla, desde C1 (36)
        int layers = 1, takes = 1;              // las que más tiene una tecla
        Switches switches;                      // con todas las articulaciones a la vez
        std::map<int, std::string> switchNames;
        int whole = 0;                          // cuántas de las primeras son formas de tocar; las demás, ruidos y sonidos de soltar
    };
    /** Reparte los archivos por el teclado. chosen: qué articulación (su sitio en stems). Los que se quedan fuera no salen en zones. */
    Imported arrange (const std::vector<ImportFile>&, int chosen = 0);
    /** Todas las articulaciones en el mismo instrumento, cada una con su tecla de cambio, fuera de donde se toca. */
    Imported arrangeAll (const std::vector<ImportFile>&);
    std::vector<int> toListenAll (const std::vector<ImportFile>&);
    /** Cuáles conviene escuchar para saber la nota: todos si los nombres no la dicen, unos pocos si la dicen (para saber si su C4 es 60 o es 72). */
    std::vector<int> toListen (const std::vector<ImportFile>&, int chosen = 0);

    /** Dónde empieza cada golpe, en muestras; el primero siempre está. sensitivity: de 0 a 1. */
    std::vector<int> findHits (const std::vector<float>& left, const std::vector<float>& right, double rate, double sensitivity);
    /** El cruce por cero más cercano, como mucho a esa distancia. */
    int nearestZero (const Sample&, int at, int reach);
    /** Un bucle que se note poco cerca de esos puntos: mueve el final hasta donde la onda más se parece a la del principio. Da la correlación. */
    double fitLoop (const Sample&, int start, int& end, int reach);
}
