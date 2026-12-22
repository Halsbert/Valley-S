#pragma once

#include "Engine/AudioEngine.h"

/*
    Curvas de automatización (como Ableton): Alt + arrastrar un tramo lo curva,
    Alt + doble clic lo deja recto. Lo usan las pistas, el piano roll y las
    envolventes de clip.

    En Tracktion la curva vive en el punto donde empieza el tramo (-1..1, 0 = recta).
*/
namespace valley::AutomationCurves
{
    /** Curva con la que nace un punto: recta, salvo en los mandos que van por números enteros, que saltan de uno a otro. */
    inline float startingCurve (const te::AutomatableParameter& p)      { return p.isDiscrete() ? 1.0f : 0.0f; }

    /** Tramo (índice de su primer punto) que contiene el instante t, o -1. */
    inline int segmentAt (const te::AutomationCurve& curve, te::TimePosition t)
    {
        const int n = curve.getNumPoints();

        for (int i = 0; i + 1 < n; ++i)
            if (t >= curve.getPointTime (i) && t < curve.getPointTime (i + 1))
                return i;

        return -1;
    }

    /** Un tramo plano no se puede curvar (no hay subida ni bajada). */
    inline bool canBend (const te::AutomationCurve& curve, int i)
    {
        return i >= 0 && i + 1 < curve.getNumPoints()
                && std::abs (curve.getPointValue (i) - curve.getPointValue (i + 1)) > 1.0e-6f;
    }

    /** Curva nueva al arrastrar: dyUp = lo que ha subido el ratón, en alturas de carril.
        Subir el ratón siempre abomba el tramo hacia arriba. */
    inline float bend (const te::AutomationCurve& curve, int i, float startCurve, float dyUp)
    {
        const bool rising = curve.getPointValue (i + 1) > curve.getPointValue (i);
        return juce::jlimit (-0.95f, 0.95f, startCurve + (rising ? -1.0f : 1.0f) * dyUp);   // una altura de carril = curva entera
    }
}
