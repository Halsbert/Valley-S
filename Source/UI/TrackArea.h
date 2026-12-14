#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    /**
        Zona central: cabeceras de pista a la izquierda y timeline a la derecha.

        - Regla con ciclo (parte de arriba) y cursor (parte de abajo)
        - Clips MIDI: crear (doble clic), mover, alargar, copiar (Alt+arrastrar), borrar
        - Carpetas de tomas: desplegar y elegir qué toma suena
        - Zoom (Ctrl + rueda) y desplazamiento
    */
    class TrackArea  : public juce::Component,
                       private juce::Timer,
                       public juce::FileDragAndDropTarget,
                       private juce::ScrollBar::Listener
    {
    public:
        explicit TrackArea (AudioEngine&);
        ~TrackArea() override;

        void rebuild();
        void clearThumbnails()    { thumbnails.clear(); thumbnailsEdit = nullptr; }

        /** Doble clic en un clip MIDI: abrir el piano roll. */
        std::function<void (te::MidiClip&)> onClipDoubleClicked;
        /** Doble clic en un clip de audio: abrir su editor (warp, tono...). */
        std::function<void (te::WaveAudioClip&)> onAudioClipDoubleClicked;

        // Arrastrar archivos de audio desde el explorador
        bool isInterestedInFileDrag (const juce::StringArray&) override;
        void fileDragEnter (const juce::StringArray&, int, int) override;
        void fileDragMove (const juce::StringArray&, int, int) override;
        void fileDragExit (const juce::StringArray&) override;
        void filesDropped (const juce::StringArray&, int x, int y) override;

        /** Importa archivos de audio en la pista seleccionada (o en una nueva), en el cursor. */
        void importFiles (const juce::Array<juce::File>&);
        /** Se llama al hacer clic en el timeline (para dirigir los atajos aquí). */
        std::function<void()> onActivated;
        /** Marca el clip que se está editando en el piano roll. */
        void setEditedClip (te::EditItemID id)    { editedClip = id; repaint(); }

        /** Atajos de teclado del timeline. Devuelve true si se ha usado la tecla. */
        bool handleKey (const juce::KeyPress&);

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    private:
        AudioEngine& audio;

        static constexpr int headerWidth = 220;
        static constexpr int rulerHeight = 30;
        static constexpr int cycleZoneHeight = 13;
        static constexpr int trackHeight = 72;
        static constexpr int laneHeight = 34;
        static constexpr int scrollBarSize = 12;
        static constexpr int autoMainHeight = 100;   // alto de la pista en modo automatización
        static constexpr int autoLaneHeight = 56;    // carriles extra de automatización

        int getMainHeight() const    { return audio.isAutomationMode() ? autoMainHeight : trackHeight; }

        //==============================================================================
        // Automatización en las pistas (como el Arrangement de Ableton)
    public:
        te::AutomatableParameter* getShownParam (te::AudioTrack&);
        void setShownParam (te::AudioTrack&, te::AutomatableParameter*);
        void addLane (te::AudioTrack&, te::AutomatableParameter*);
        void removeLane (te::AudioTrack&, int laneIndex);
        juce::Array<te::AutomatableParameter*> getExtraLanes (te::AudioTrack&) const;
        /** Ya no hay ningún carril (ni parámetro mostrado) que apunte al proyecto anterior. */
        void clearAutomationState()   { shownParam.clear(); extraLanes.clear(); selectedPoints.clear(); }
        void automationModeChanged();
    private:
        std::map<te::EditItemID, te::AutomatableParameter::Ptr> shownParam;
        std::map<te::EditItemID, juce::Array<te::AutomatableParameter::Ptr>> extraLanes;

        struct AutoLane { te::AudioTrack* track; te::AutomatableParameter* param; juce::Rectangle<int> area; bool isMain; };
        juce::Array<AutoLane> getAutomationLanes() const;
        int laneAt (juce::Point<int>) const;
        int getLanesTop (int trackIndex) const;   // y donde empiezan los carriles extra de esa pista

        struct SelPoint { te::AutomatableParameter* param; double time; float value; float curve = 0.0f; };
        int curveIndex = -1, curveStartY = 0;   // Alt + arrastrar: curvar un tramo
        float curveStart = 0.0f;
        juce::Array<SelPoint> selectedPoints;
        std::vector<SelPoint> movingPoints;
        int dragLane = -1;
        juce::Rectangle<int> autoRubber;
        juce::Point<int> autoDragStart;

        float autoValueToY (te::AutomatableParameter&, float, juce::Rectangle<int>) const;
        float autoYToValue (te::AutomatableParameter&, float, juce::Rectangle<int>) const;
        int autoPointAt (const AutoLane&, juce::Point<int>) const;
        bool isPointSelected (te::AutomatableParameter*, double time) const;
        void paintAutomationLane (juce::Graphics&, const AutoLane&);
        bool handleAutomationMouseDown (const juce::MouseEvent&);
        void deleteSelectedPoints();

        double pixelsPerBeat = 28.0;
        double scrollBeats = 0.0;   // primer tiempo visible
        int scrollY = 0;

        struct TrackHeader;
        juce::OwnedArray<TrackHeader> headers;
        juce::TextButton addTrackButton { valley::txt ("+ Pista") };
        juce::ScrollBar hScroll { false }, vScroll { true };

        // Selección y carpetas de tomas desplegadas
        juce::Array<te::EditItemID> selectedClips, expandedClips;
        te::EditItemID editedClip;

        // Portapapeles (copias del estado de los clips)
        struct ClipboardItem { te::ClipCopy copy; double beatOffset; int trackOffset;
                               te::EditItemID sourceTrack; te::BeatRange sourceRange; };
        std::vector<ClipboardItem> clipboard;

        // Arrastre en curso
        enum class Drag { none, moveClips, resizeClips, newCycle, moveCycle, cycleStart, cycleEnd, scrub, autoPoints, autoRubber, autoCurve };
        Drag drag = Drag::none;
        double dragStartBeat = 0.0;
        int dragStartTrack = 0;
        bool dragCopied = false, dragMoved = false;
        struct ClipStart { te::EditItemID id; double startBeat, endBeat; int trackIndex; };
        juce::Array<ClipStart> dragOriginals;
        te::BeatRange cycleAtDragStart;

        //==============================================================================
        // Geometría
        juce::Rectangle<int> getTimelineBounds() const;      // zona de pistas (sin regla ni barras)
        float beatToX (double beat) const;
        /** Borde del ciclo bajo el ratón en la regla: -1 inicio, 1 final, 0 ninguno. */
        int cycleEdgeAt (juce::Point<int>) const;
        double xToBeat (float x) const;
        double snapBeat (double beat, bool allowSnap = true) const;
        double getSnapSize() const;
        int getBeatsPerBar() const;

        int getRowHeight (te::AudioTrack&) const;
        int getRowTop (int trackIndex) const;                 // en coordenadas del componente
        int getTotalRowsHeight() const;
        int getTrackIndexAt (int y) const;
        juce::Rectangle<int> getClipBounds (te::Clip&, int trackIndex) const;
        te::MidiClip* getExpandedClipOn (te::AudioTrack&) const;

        // Selección
        juce::Array<te::Clip*> getSelectedClips() const;
        bool isSelected (te::Clip& c) const    { return selectedClips.contains (c.itemID); }
        void selectOnly (te::Clip*);
        te::Clip* findClip (te::EditItemID) const;

        struct Hit
        {
            enum Type { nothing, ruler, clipBody, clipEdge, takeBadge, takeLane, emptyTrack } type = nothing;
            int trackIndex = -1;
            te::Clip* clip = nullptr;
            int takeIndex = -1;
        };
        Hit hitTest (juce::Point<int>) const;

        // Acciones
        void deleteSelected();
        void copySelected();
        void paste();
        void duplicateSelected();
        void createClipAt (int trackIndex, double beat);
        void showClipMenu (te::Clip&);
        void toggleExpanded (te::Clip&);
        void showRenameEditor (te::Clip&, juce::Rectangle<int> headerBounds);
        std::unique_ptr<juce::TextEditor> renameEditor;
        te::AudioTrack* findTrack (te::EditItemID) const;
        void zoomAround (float x, double factor);
        void updateScrollBars();

        // Dibujo
        void paintRuler (juce::Graphics&);
        void paintClip (juce::Graphics&, te::Clip&, juce::Rectangle<int>);
        void paintWaveform (juce::Graphics&, te::WaveAudioClip&, juce::Rectangle<int>, juce::Colour);
        void importFilesAt (const juce::Array<juce::File>&, int trackIndex, double beat);
        std::map<te::EditItemID, std::unique_ptr<te::SmartThumbnail>> thumbnails;
        te::Edit* thumbnailsEdit = nullptr;
        te::SmartThumbnail* getThumbnail (te::WaveAudioClip&);
        juce::Point<int> dropPosition { -1, -1 };
        void paintNotes (juce::Graphics&, te::MidiClip&, te::MidiList&, juce::Rectangle<int>, juce::Colour);
        void paintTakeLanes (juce::Graphics&, te::MidiClip&, int rowTop);

        void timerCallback() override;
        void scrollBarMoved (juce::ScrollBar*, double) override;
        float lastPlayheadX = -1.0f;
        double recordStartBeat = -1.0;
        int lastTrackCount = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackArea)
    };
}
