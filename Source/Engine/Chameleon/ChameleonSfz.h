#pragma once

#include "ChameleonMap.h"

#include <functional>
#include <map>
#include <set>

/*
    Leer instrumentos SFZ: un texto que dice qué archivo suena en cada tecla. Sin JUCE.

    Se entiende lo que hace falta para tocar las librerías de zonas (docs/CHAMELEON.md): teclas, fuerza, tomas, bucles, afinación, envolvente de volumen,
    grupos que se callan, sonidos de soltar y cambios de articulación por tecla. De lo que depende de un mando MIDI se toma lo que suena con el mando en su sitio.
    Lo que no se entiende se apunta en ignored: nunca se queda callado.
*/
namespace valley::chameleon
{
    struct SfzFile
    {
        struct Item { std::string path; };                      // relativo a la carpeta del SFZ, con barras normales
        std::vector<Item> samples;
        std::vector<Zone> zones;                                // sample: su sitio en samples
        std::vector<bool> loopFromFile;                         // por zona: el SFZ no dice nada del bucle; manda el que traiga el archivo
        Switches switches;
        std::map<int, std::string> switchNames;
        std::set<std::string> ignored;                          // lo que pedía y no se hace
        int skipped = 0;                                        // regiones que no se pueden tocar (osciladores, mandos)
        std::string error;
    };
    /** read: da el texto de un archivo, por su ruta relativa a la carpeta del SFZ. name: el SFZ. */
    SfzFile readSfz (const std::string& name, const std::function<bool (const std::string&, std::string&)>& read);
}
