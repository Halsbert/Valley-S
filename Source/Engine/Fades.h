#pragma once

#include "../Common.h"

namespace valley
{
    /**
        Fundidos y crossfades de los clips de audio, como en el Arrangement de Ableton Live.

        - Cada clip tiene un fundido de entrada y otro de salida: duración y forma (inclinación y pendiente).
        - Un crossfade une dos clips pegados. Empieza «head» tiempos antes del corte y acaba «tail» después; no hace falta
          que sea simétrico. Necesita audio más allá del corte: no puede pasar del principio o el final del archivo, ni
          del borde del bucle, ni pisar el otro fundido de cada clip.

        Por dentro, los dos clips se alargan de verdad para solaparse (así Tracktion los mezcla) y cada uno guarda cuánto:
        valleyXIn en el de la derecha y valleyXOut en el de la izquierda, en tiempos. La interfaz trabaja con los bordes
        lógicos (getLogicalRange), que son los del corte.
    */
    namespace fades
    {
        enum class Side { in, out };

        //==============================================================================
        // Forma: skew (inclinación) adelanta o atrasa la curva y slope (pendiente) la hace más o menos en S; de -1 a 1
        struct Shape { float skew = 0.0f, slope = 0.0f; };

        te::AudioFadeCurve::Type makeCurve (Shape);
        Shape getShape (te::AudioFadeCurve::Type);
        te::AudioFadeCurve::Type getCurve (te::AudioClipBase&, Side);
        void setCurve (te::AudioClipBase&, Side, te::AudioFadeCurve::Type);
        /** Posición (0-1) en la que la curva llega a esa ganancia, y la inclinación que la lleva a una posición. */
        float positionForGain (Shape, float gain);
        float skewForPosition (float slope, float gain, float position);

        //==============================================================================
        /** Bordes del clip sin lo que se alarga por sus crossfades. */
        te::BeatRange getLogicalRange (te::Clip&);
        /** Los clips con tomas o comps no llevan crossfade (primero hay que aplanarlos); los fundidos normales, sí. */
        bool canCrossfade (te::Clip*);

        /** El clip de audio pegado a ese lado (con o sin crossfade), y el que comparte crossfade con él. */
        te::AudioClipBase* getNeighbour (te::AudioClipBase&, Side);
        te::AudioClipBase* getPartner (te::AudioClipBase&, Side);

        /** Cuánto audio hay más allá del borde lógico, en tiempos (hasta el fin del archivo o el borde del bucle). */
        double getRoom (te::AudioClipBase&, Side);

        /** Trozo (en tiempos, dentro del clip) que ocupa el fundido de ese lado. */
        double getInnerFade (te::AudioClipBase&, Side);

        //==============================================================================
        // Fundido normal, en segundos. No puede pisar el del otro lado. En un lado con crossfade no hace nada.
        double getFade (te::AudioClipBase&, Side);
        double getMaxFade (te::AudioClipBase&, Side);
        void setFade (te::AudioClipBase&, Side, double seconds);

        //==============================================================================
        struct Pair
        {
            te::EditItemID left, right;
            double head = 0.0, tail = 0.0;   // tiempos antes y después del corte
        };

        double getHead (te::AudioClipBase& right);
        double getTail (te::AudioClipBase& left);
        double getMaxHead (te::AudioClipBase& left, te::AudioClipBase& right);
        double getMaxTail (te::AudioClipBase& left, te::AudioClipBase& right);

        /** Crea o cambia el crossfade (recortado a lo posible). false si no se puede o si queda a cero (y entonces se quita). */
        bool setCrossfade (te::AudioClipBase& left, te::AudioClipBase& right, double headBeats, double tailBeats);
        /** Lo quita: cada clip vuelve a su corte. Se quedan con el trozo de fundido que tenían dentro (o sin fundido). */
        void removeCrossfade (te::AudioClipBase& left, te::AudioClipBase& right, bool keepInnerFades);

        //==============================================================================
        // Antes de mover, recortar o copiar clips se separan sus crossfades; después, los que siguen pegados se rehacen
        std::vector<Pair> findPairs (const juce::Array<te::Clip*>&, bool bothSelected);
        std::vector<Pair> detach (const juce::Array<te::Clip*>&);
        void reattach (te::Edit&, const std::vector<Pair>&, const std::map<te::EditItemID, te::EditItemID>& renamed = {});
        /** Dos clips que ya se solapan y se funden (p. ej. al aplanar un comp) pasan a ser un crossfade con el corte ahí. */
        bool adopt (te::AudioClipBase& left, te::AudioClipBase& right, te::BeatPosition cut);
        /** Un clip copiado: vuelve a sus bordes lógicos y pierde el crossfade. */
        void detachCopy (te::Clip&);

        /** Como en Ableton: el audio que se coloca encima de otro en la misma pista recorta lo que tapa. Devuelve los recortados. */
        juce::Array<te::EditItemID> trimOverlapped (te::ClipTrack&, const juce::Array<te::Clip*>& placed);

        /** Divide el clip (audio o MIDI) y devuelve la mitad derecha. Sus crossfades siguen donde estaban. */
        te::Clip* split (te::Clip&, te::BeatPosition);
        /** Mueve el borde izquierdo sin mover el contenido (audio: hasta donde haya material). */
        void trimStart (te::Clip&, te::BeatPosition);

        /** Fundidos de 4 ms en los cortes (opción de Ableton «Create Fades on Clip Edges»): solo donde el corte cae a mitad
            del audio; el ataque de un sonido entero no se toca. Entre dos trozos pegados, un crossfade de 4 ms. */
        void addEdgeFades (te::Edit&, const juce::Array<te::EditItemID>&);
        bool areEdgeFadesOn (te::Engine&);
        void setEdgeFadesOn (te::Engine&, bool);

        /** Ctrl+Alt+F: crossfade donde los clips elegidos se tocan y fundidos en los demás bordes que no tengan. */
        void createForSelection (const juce::Array<te::Clip*>&);
        void removeFromSelection (const juce::Array<te::Clip*>&);

        //==============================================================================
        /** Deshace los crossfades que ya no cuadran (clip borrado, movido por otra vía, cambio de tempo). true si cambia algo. */
        bool validate (te::Edit&);
        /** Mientras dura un arrastre, validate no toca nada. */
        void setEditing (bool);
        bool isEditing();

        constexpr double edgeFadeSeconds = 0.004;
        constexpr double tolerance = 1.0e-4;   // en tiempos: dos clips más cerca que esto están pegados
    }
}
