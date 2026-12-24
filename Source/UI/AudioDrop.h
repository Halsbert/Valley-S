#pragma once

#include "Engine/AudioEngine.h"
#include "Engine/ClipAudio.h"

/*
    Soltar audio en Kickopotamus, Suricaja, Percuspín y Grillo. El módulo de la fila de dispositivos y la ventana de cada uno son
    un AudioDropTarget. Los clips del arreglo los trae TrackArea (TrackAreaDrop.cpp); los archivos de Windows, el
    propio módulo (y en las ventanas, la página).
*/
namespace valley
{
    class AudioDropTarget
    {
    public:
        virtual ~AudioDropTarget() = default;

        /** Lo que cabe, en segundos (0: sin límite). */
        virtual double getMaxSeconds() const                                    { return 0.0; }
        /** Hay audio encima (en coordenadas del componente), o ya no. */
        virtual void audioOver (juce::Point<int>, bool over) = 0;
        /** Se ha soltado. Falso si no se puede, y por qué. */
        virtual bool audioDropped (const AudioPiece&, juce::Point<int>, juce::String& error) = 0;
    };

    namespace audiodrop
    {
        /** El componente de Valley (en cualquiera de sus ventanas) que recibe audio en ese punto de la pantalla. */
        juce::Component* findTargetAt (juce::Point<int> screenPosition);

        /** Los instrumentos a los que se les puede dar audio. */
        bool canTakeAudio (te::Plugin*);
        double getMaxSeconds (te::Plugin&);
        /** Le da audio a un instrumento sin elegir dónde: una capa nueva (en Percuspín, del pad elegido), o el sonido elegido de Grillo. */
        bool give (te::Plugin&, const AudioPiece&, juce::String& error);

        /** Archivos de Windows soltados en un módulo. */
        bool hasAudioFiles (const juce::StringArray&);
        /** Cada archivo con audioDropped; at da el punto de cada uno. */
        void dropFiles (AudioDropTarget&, const juce::StringArray&, std::function<juce::Point<int> (int)> at);

        void showError (const juce::String& instrument, const juce::String& message);
    }
}
