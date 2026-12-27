#pragma once

#include "Engine/AudioEngine.h"
#include "UI/ParameterBox.h"
#include "Engine/Comping.h"
#include "Engine/Fades.h"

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
        /** Congela o descongela la pista (con el cursor de espera); si no se puede, lo explica. */
        static void toggleFreeze (AudioEngine&, te::Track&);

        explicit TrackArea (AudioEngine&);
        ~TrackArea() override;

        void rebuild();
        juce::String selectionSummary() const
        {
            if (selectedClips.size() > 1)
                return juce::String (selectedClips.size()) + txt (" clips seleccionados");
            if (! selectedClips.isEmpty())
                if (auto* clip = findClip (selectedClips[0]))
                    return txt (dynamic_cast<te::MidiClip*> (clip) ? "MIDI · " : "Audio · ") + clip->getName();
            return {};
        }

        void clearThumbnails()    { thumbnails.clear(); thumbnailsEdit = nullptr; }
        /** Suelta las cabeceras de pista (antes de cerrar el proyecto: sujetan sus pistas). */
        void clearTracks();

        /** Doble clic en un clip MIDI: abrir el piano roll. */
        std::function<void (te::MidiClip&)> onClipDoubleClicked;
        /** Doble clic en un clip de audio: abrir su editor (warp, tono...). */
        std::function<void (te::WaveAudioClip&)> onAudioClipDoubleClicked;
        std::function<void (te::Clip&)> onClipClicked;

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
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    private:
        AudioEngine& audio;

        static constexpr int headerWidth = 248;
        static constexpr int overviewHeight = 28;   // vista general: la canción como una cordillera
        static constexpr int rulerHeight = 58;      // vista general + regla
        static constexpr int cycleZoneHeight = 12;  // franja del ciclo (debajo de la vista general)
        static constexpr int trackHeight = 58;
        static constexpr int laneHeight = 34;
        static constexpr int compBarHeight = 20;   // barra del comp (encima de las tomas)
        static constexpr int scrollBarSize = 12;
        static constexpr int autoMainHeight = 100;   // alto de la pista en modo automatización
        static constexpr int autoLaneHeight = 56;    // carriles extra de automatización

        int getMainHeight() const    { return audio.isAutomationMode() ? juce::jmax (autoMainHeight, rowHeight) : rowHeight; }
        int rowHeight = trackHeight;   // alto de las pistas (zoom vertical)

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

        //==============================================================================
        // Pista Máster en el arreglo y menú de pistas nuevas (TrackAreaMaster.cpp)
    public:
        /** Menú «Nueva pista» (también la Máster y las pistas ocultas). afterID: dónde colocarla. */
        void showNewTrackMenu (juce::Component* target, te::EditItemID afterID = {});
        void addNewTrack (int kind, te::EditItemID afterID);   // 1 instrumento, 2 audio, 3 Aux, 4 Máster (mostrar/ocultar)
        static void addNewTrackItems (juce::PopupMenu&, int base);
    private:
        struct MasterHeader;
        std::unique_ptr<juce::Component> masterHeader;   // un MasterHeader
        static constexpr int masterMainHeight = 72;
        struct MasterLane { juce::String id; juce::Rectangle<int> area; bool isMain; };
        int getMasterHeight() const;
        int getMasterTop() const;
        juce::Array<MasterLane> getMasterLanes() const;
        bool isInMasterArea (juce::Point<int>) const;
        void layoutMasterHeader();
        void syncMasterHeader();
        void showMasterLaneMenu (int lane, juce::Rectangle<int> target);
        void paintMasterRow (juce::Graphics&);
        void paintTempoLane (juce::Graphics&, juce::Rectangle<int>);
        juce::Range<double> getTempoDisplayRange() const;
        float bpmToY (double bpm, juce::Rectangle<int>) const;
        double yToBpm (float y, juce::Rectangle<int>) const;
        int tempoPointAt (juce::Rectangle<int>, juce::Point<int>) const;
        bool handleTempoMouseDown (const juce::MouseEvent&);
        void handleTempoDrag (const juce::MouseEvent&);
        void editTempoPointValue (int index);
        int tempoDragIndex = -1, selectedTempoPoint = -1;
        double tempoDragStartBeat = 0.0, tempoDragStartBpm = 120.0;
        juce::Range<double> tempoDragRange;
        juce::Rectangle<int> tempoDragArea;
        int laneAt (juce::Point<int>) const;
        int getLanesTop (int trackIndex) const;   // y donde empiezan los carriles extra de esa pista

        struct SelPoint { te::AutomatableParameter* param; double time; float value; float curve = 0.0f; };
        int curveIndex = -1, curveStartY = 0;   // Alt + arrastrar: curvar un tramo
        float curveStart = 0.0f;
        juce::Array<SelPoint> selectedPoints;
        std::vector<SelPoint> movingPoints;
        int dragLane = -1;
        juce::Rectangle<int> autoRubber;
        juce::Rectangle<int> clipRubber;               // recuadro para seleccionar varios clips
        juce::Array<te::EditItemID> rubberStartSelection;
        bool loopStarted = false;
    public:
        /** Para las autopruebas: dónde están las asas de un fundido, y la x de un tiempo. */
        juce::Point<float> getFadeHandlePosition (te::AudioClipBase&, fades::Side, bool curve) const;
        float getXForBeat (double beat) const   { return beatToX (beat); }
        float getRowCentre (te::AudioTrack& t) const   { return (float) getRowTop (audio.getTracks().indexOf (&t)) + (float) getRowHeight (t) * 0.4f; }
        /** Bucle (como Logic): el clip repite su contenido. Si no lo hacía, su contenido actual pasa a ser el bucle. */
        static bool makeClipLoop (te::Clip&);
        /** Activa o desactiva los clips seleccionados (tecla 0, como en Ableton). */
        void toggleSelectedClipsActive();
        /** Une en cada pista el tramo marcado o los clips seleccionados (Ctrl+J): MIDI en un clip MIDI, audio en un archivo. */
        void joinSelectedClips();
        bool canJoin() const;
        /** Divide en el punto o en los bordes del tramo marcado (Ctrl+E); si no hay nada marcado, en el cursor. */
        void splitAtSelection();
    private:
        //==============================================================================
        // Dividir y unir (TrackAreaEdit.cpp): punto o tramo de tiempo marcado en unas pistas, como en Ableton
        struct TimeSelection
        {
            double start = 0.0, end = 0.0;           // tiempos; iguales = un punto
            juce::Array<te::EditItemID> tracks;      // vacío = nada marcado
            bool isRange() const   { return ! tracks.isEmpty() && end - start > 1.0e-4; }
        };
        TimeSelection timeSelection;
        juce::Array<te::AudioTrack*> getTimeSelectionTracks() const;
        void setTimeSelection (double start, double end, const juce::Array<te::EditItemID>& tracks);
        bool isInTimeSelection (te::Clip&, double beat) const;
        void updateRubberTimeSelection (juce::Point<int>);
        void paintTimeSelection (juce::Graphics&);
        juce::Array<te::EditItemID> splitClips (juce::Array<te::Clip*>, const juce::Array<double>& beats);
        te::Clip* joinClips (te::AudioTrack&, const juce::Array<te::Clip*>&, double start, double end, juce::String& error);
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
        juce::TextButton clearSoloButton { "S" }, clearMuteButton { "M" }, clearArmButton { "R" };   // quitar todos
        juce::ScrollBar hScroll { false }, vScroll { true };

        // Selección y carpetas de tomas desplegadas
        juce::Array<te::EditItemID> selectedClips, expandedClips;
        te::EditItemID editedClip;

        // Portapapeles (copias del estado de los clips)
        struct ClipboardItem { te::ClipCopy copy; double beatOffset; int trackOffset;
                               te::EditItemID sourceTrack; te::BeatRange sourceRange; te::EditItemID sourceClip; };
        std::vector<ClipboardItem> clipboard;
        std::vector<fades::Pair> clipboardPairs;   // crossfades entre los clips copiados

        // Arrastre en curso
        enum class Drag { none, moveClips, resizeClips, loopClips, clipRubber, newCycle, moveCycle, cycleStart, cycleEnd, scrub, fade, trimStart, autoPoints, autoRubber, autoCurve,
                          compSwipe, compBoundary, compSection, takeTrimStart, takeTrimEnd, overview, tempoPoint };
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
        te::Clip* getExpandedClipOn (te::AudioTrack&) const;

        // Selección
        juce::Array<te::Clip*> getSelectedClips() const;
        bool isSelected (te::Clip& c) const    { return selectedClips.contains (c.itemID); }
        void selectOnly (te::Clip*);
        te::Clip* findClip (te::EditItemID) const;

        struct Hit
        {
            enum Type { nothing, ruler, clipBody, clipStart, clipEdge, clipLoop, takeBadge, takeLane, compBar, emptyTrack } type = nothing;
            int trackIndex = -1;
            te::Clip* clip = nullptr;
            int takeIndex = -1;
            int compButton = 0;   // barra del comp: 1 = menú de comps, 2 = Quick Swipe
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
    public:
        // Zoom como en Logic: Z ajusta a la selección o a toda la canción (y otra Z vuelve atrás);
        // Ctrl+flechas: horizontal y vertical
        void zoomToFit();
        void zoomVertical (double factor);
        void zoomHorizontal (double factor);
    private:
        struct ZoomState { double pixelsPerBeat, scrollBeats; int rowHeight, scrollY; };
        std::optional<ZoomState> zoomBeforeFit;
        void nudgeSelected (int direction);
        void updateScrollBars();

        // Dibujo
        void paintRuler (juce::Graphics&);
        void paintOverview (juce::Graphics&);
        juce::Range<double> getOverviewRange() const;   // beats que abarca la vista general
        void paintClip (juce::Graphics&, te::Clip&, juce::Rectangle<int>);
        void paintWaveform (juce::Graphics&, te::WaveAudioClip&, juce::Rectangle<int>, juce::Colour);
        void importFilesAt (const juce::Array<juce::File>&, int trackIndex, double beat);
        std::map<juce::String, std::unique_ptr<te::SmartThumbnail>> thumbnails;   // por archivo

        // Enrutado (TrackAreaRouting.cpp)
        juce::Array<te::EditItemID> selectedTrackIDs;   // varias pistas (Ctrl/Mayús + clic en la cabecera)
        void repaintHeaders();

        //==============================================================================
        // Arrastrar pistas por la cabecera: reordenar y meter o sacar de un Track Stack (TrackAreaDrag.cpp)
        struct TrackDrop
        {
            bool valid = false;
            te::AudioTrack* after = nullptr;   // detrás de qué pista (nullptr: la primera)
            te::AudioTrack* stack = nullptr;   // dentro de qué Track Stack (nullptr: fuera)
            int lineY = 0;                     // dónde se pinta la línea
            juce::Rectangle<int> into;         // soltar encima de un stack: su cabecera, resaltada
        };
        struct TrackDrag
        {
            juce::Array<te::EditItemID> tracks;   // las que se arrastran
            juce::Point<int> start, mouse;
            bool active = false;                  // ya se ha movido lo suficiente
        };
        std::optional<TrackDrag> trackDrag;
        TrackDrop getTrackDropAt (int y) const;
        bool isBeingDragged (te::AudioTrack&) const;
        void headerPressed (TrackHeader&, juce::Point<int>, bool canDrag);
        void headerDragged (juce::Point<int>);
        void headerReleased (te::EditItemID, const juce::ModifierKeys&);
        void autoScrollTrackDrag();
        void paintTrackDrag (juce::Graphics&);
        void showHeaderMenu (te::EditItemID);

        // La cabecera pulsada sigue viva aunque se rehagan las demás (al elegir otra pista): recibe el resto del gesto
        TrackHeader* pressedHeader = nullptr;
        std::unique_ptr<TrackHeader> retiredHeader;
        void addRoutingMenuItems (juce::PopupMenu&, te::AudioTrack&);
        void handleRoutingMenu (int result, te::EditItemID trackID);
        void paintBusRow (juce::Graphics&, te::AudioTrack&, int trackIndex);
        void showBounceDialog (te::AudioTrack&);
        te::SmartThumbnail* getFileThumbnail (const juce::File&);
        te::Edit* thumbnailsEdit = nullptr;
        te::SmartThumbnail* getThumbnail (te::WaveAudioClip&);
        juce::Point<int> dropPosition { -1, -1 };
        void paintNotes (juce::Graphics&, te::MidiClip&, te::MidiList&, juce::Rectangle<int>, juce::Colour);
        void paintTakeLanes (juce::Graphics&, te::Clip&, int rowTop);

        //==============================================================================
        // Fundidos y crossfades (TrackAreaFades.cpp)
        struct FadeHandle
        {
            enum Kind { none, length, curve } kind = none;
            te::EditItemID clip;
            fades::Side side = fades::Side::in;
        };
        struct FadeShape   // un fundido en pantalla
        {
            bool crossed = false, hasCurveHandle = false;
            float x1 = 0.0f, x2 = 0.0f, top = 0.0f, bottom = 0.0f;
            juce::Point<float> lengthHandle, curveHandle;
        };
        struct FadeStart   // cómo estaba todo al empezar a arrastrar un asa
        {
            double length = 0.0, neighbourLength = 0.0, head = 0.0, tail = 0.0;
            bool crossed = false;
            fades::Shape shape;
            te::EditItemID neighbour;
            juce::Point<int> mouse;
        };
        FadeHandle hoverFade, selectedFade;
        FadeStart fadeStart;
        te::EditItemID hoverClip;
        te::AudioClipBase* getFadeClip (const FadeHandle&) const;
        FadeShape getFadeShape (te::AudioClipBase&, fades::Side, int trackIndex) const;
        bool canShowFades (te::AudioClipBase&, int trackIndex) const;
        FadeHandle fadeHandleAt (juce::Point<int>) const;
        bool handleFadeMouseDown (const juce::MouseEvent&);
        void handleFadeDrag (const juce::MouseEvent&);
        void resetFade (const FadeHandle&);
        void showFadeMenu (const FadeHandle&);
        void addFadeMenuItems (juce::PopupMenu&, te::Clip&);
        bool handleFadeMenu (int result);
        void createFadesForSelection();
        void splitAtPlayhead();
        void paintFades (juce::Graphics&, te::AudioTrack&, int trackIndex);
        void updateFadeHover (juce::Point<int>);

        // Mover, recortar o copiar los clips elegidos: entre medias, sin crossfades
        bool clipEditActive = false;
        std::vector<fades::Pair> editPairs;
        void beginClipEdit();
        void clipsCopied (const std::map<te::EditItemID, te::EditItemID>& copies);   // original -> copia
        void endClipEdit (bool edgesChanged);
        void cancelClipEdit();   // el proyecto se cierra a mitad de un gesto

        //==============================================================================
        // Llevar un clip de audio a Kickopotamus, Suricaja, Percuspín o Grillo (TrackAreaDrop.cpp)
        struct DropLabel;

        struct ClipDrop
        {
            ClipDrop();
            ~ClipDrop();

            te::EditItemID clip, trackBefore;                   // la pista elegida antes de pulsar el clip
            juce::Array<ClipStart> originals;                   // cómo estaba todo al pulsar
            juce::Array<te::EditItemID> selected;
            juce::Component::SafePointer<juce::Component> target;   // un AudioDropTarget
            te::EditItemID header;                              // o la cabecera de una pista
            juce::uint32 headerSince = 0;
            bool over = false, masterBefore = false;
            std::unique_ptr<DropLabel> label;
        };

        std::unique_ptr<ClipDrop> clipDrop;
        te::Plugin* getDropInstrument (te::AudioTrack*) const;
        void prepareClipDrop (te::Clip&, te::AudioTrack* trackBefore);
        void setDropOver (juce::Component* target, juce::Point<int> screen, te::EditItemID header);
        bool handleClipDrop (const juce::MouseEvent&);
        void updateClipDrop();
        void returnClips();
        bool finishClipDrop (const juce::MouseEvent&);
        void paintClipDrop (juce::Graphics&);

        //==============================================================================
        // Comping (TrackAreaComp.cpp)
        int getFolderHeight (te::Clip&) const;
        juce::Range<int> getFolderXRange (te::Clip&) const;
        juce::Rectangle<int> getCompBarBounds (te::Clip&, int rowTop) const;
        juce::Rectangle<int> getTakeLaneBounds (te::Clip&, int rowTop, int take) const;
        float unitToX (te::Clip&, double unit) const;
        double xToUnit (te::Clip&, float x) const;
        double snapUnit (te::Clip&, double unit, bool allowSnap) const;
        void paintCompBar (juce::Graphics&, te::Clip&, int rowTop);
        void paintTakeContent (juce::Graphics&, te::Clip&, int take, juce::Rectangle<int>, juce::Colour);
        int compBoundaryAt (te::Clip&, float x) const;   // borde entre secciones bajo el ratón (-1 si no hay)
        bool handleCompMouseDown (const juce::MouseEvent&, const Hit&);
        void handleCompDrag (const juce::MouseEvent&);
        void handleCompMouseUp (const juce::MouseEvent&);
        void showCompMenu (te::Clip&, int take);
        void addCompMenuItems (juce::PopupMenu&, te::Clip&, int take, int base);
        void handleCompMenuResult (int result, te::EditItemID clipID, int take, int base);
        void showSectionMenu (te::Clip&, int section);
        void mouseDoubleClickOnTake (te::Clip&, int take);
        juce::String compCursorHint (const Hit&, juce::Point<int>) const;

        te::EditItemID compClip;
        int compTake = -1, compIndex = -1, compRowTop = 0;
        double compStartUnit = 0.0;
        std::vector<comp::Section> compOriginal;
        juce::Range<double> trimOriginal;

        void timerCallback() override;
        void scrollBarMoved (juce::ScrollBar*, double) override;
        float lastPlayheadX = -1.0f;
        double recordStartBeat = -1.0;
        int lastTrackCount = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackArea)
    };
}
