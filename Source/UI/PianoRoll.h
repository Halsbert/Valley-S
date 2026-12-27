#pragma once

#include "Engine/AudioEngine.h"
#include "UI/ParameterBox.h"

namespace valley
{
    /**
        Editor de notas de un clip MIDI.

        - Notas: doble clic crea / borra, arrastrar mueve, borde derecho alarga,
          Alt + arrastrar copia, recuadro para seleccionar varias.
        - Carril de velocidad debajo de las notas.
        - Carril de automatización al estilo Ableton: eliges un parámetro y dibujas
          puntos (clic añade, arrastrar mueve, doble clic borra).
        - Menú «Funciones MIDI» como en Logic: cuantizar, humanizar, transponer,
          velocidad, legato, invertir...
    */
    class PianoRoll  : public juce::Component,
                       private juce::Timer
    {
    public:
        explicit PianoRoll (AudioEngine&);
        ~PianoRoll() override;

        void setClip (te::MidiClip*);
        te::MidiClip* getClip() const;

        /** Atajos del editor. Devuelve true si se ha usado la tecla. */
        bool handleKey (const juce::KeyPress&);

        /** Se llama cuando se hace clic en el editor (para dirigir los atajos aquí). */
        std::function<void()> onActivated;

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
        te::EditItemID clipID;

        // Barra de herramientas
        juce::Label titleLabel;
        juce::ComboBox gridBox;
        juce::TextButton toolButton;
        juce::TextButton functionsButton { valley::txt ("Funciones MIDI ▾") };
        juce::TextButton clipButton { valley::txt ("Clip ▾") };
        juce::TextButton automationButton { valley::txt ("Automatización") };
        ParameterBox paramBox;
        te::AutomatableParameter::Ptr automationParam;
        juce::String automationParamID, automationPluginType;   // para elegir el mismo al abrir otro clip

        // Vista
        static constexpr int toolbarHeight = 34;
        static constexpr int rulerHeight = 20;
        static constexpr int keysWidth = 58;
        static constexpr int velocityHeight = 64;
        static constexpr int automationHeight = 96;
        double pixelsPerBeat = 80.0;
        double scrollBeats = 0.0;
        float rowHeight = 12.0f;
        double topNote = 84.0;   // nota más alta visible
        double centreNote = -1.0;  // nota a centrar en cuanto el editor tenga tamaño
        int lastNotesHeight = 0;
        void centreOn (double note);

        // Herramientas (como en Logic: Esc abre el menú de herramientas)
        enum class Tool { pointer, pencil, eraser, scissors, glue, velocity, mute, brush };
        Tool tool = Tool::pointer;
        void setTool (Tool);
        void showToolMenu (bool atMouse);
        static juce::String getToolName (Tool);

        // Como en Logic: la nota nueva usa la duración y la velocidad de la última tocada
        double lastLength = 0.25;
        int lastVelocity = 100;
        void rememberNote (te::MidiNote&);

        // Ajustes del clip (cuantización no destructiva, swing, escala) y de la edición
        void showClipPanel();
        bool snapLengthToGrid() const    { return snapLength; }
        bool snapLength = false;
        void extendClipToNotes();
        int getScaleRoot() const;
        int getScaleIndex() const;

        // Etiqueta de ayuda que se ve al arrastrar (como en Logic)
        juce::String helpText;
        juce::Point<int> helpPos;
        void setHelpForNote (te::MidiNote&, juce::Point<int>);
        juce::String formatPosition (double absoluteBeat) const;
        juce::String formatLength (double beats) const;

        // Selección (por estado, para que sobreviva a deshacer/rehacer)
        juce::Array<juce::ValueTree> selected;

        struct NoteData { int pitch; double start, length; int velocity; };
        std::vector<NoteData> clipboard;

        // Arrastre
        enum class Drag { none, moveNotes, resizeNotes, rubberBand, velocity, autoPoint, autoCurve, keys, ruler,
                          createNote, erase, velocityTool, brush };
        Drag drag = Drag::none;
        struct Original { juce::ValueTree state; int pitch; double start, length; int velocity; };
        std::vector<Original> originals;
        double dragStartBeat = 0.0;
        int dragStartPitch = 60, lastPreviewPitch = -1, autoPointIndex = -1;
        int curveIndex = -1, curveStartY = 0;   // Alt + arrastrar: curvar un tramo
        float curveStart = 0.0f;
        bool dragCopied = false;
        double brushLastBeat = -1.0;
        juce::Rectangle<int> rubberBand;
        juce::Array<juce::ValueTree> selectionBeforeRubberBand;

        //==============================================================================
        // Geometría
        juce::Rectangle<int> getRulerArea() const;
        juce::Rectangle<int> getNotesArea() const;
        juce::Rectangle<int> getKeysArea() const;
        juce::Rectangle<int> getVelocityArea() const;
        juce::Rectangle<int> getAutomationArea() const;
        bool showAutomation() const    { return automationButton.getToggleState(); }

        float beatToX (double absoluteBeat) const;
        double xToBeat (float x) const;
        float pitchToY (int pitch) const;
        int yToPitch (float y) const;
        double getGrid() const;
        double snap (double beat, bool allow = true) const;
        double getContentStart() const;
        juce::Rectangle<float> getNoteBounds (te::MidiNote&) const;

        // Notas
        te::MidiList* getList() const;
        te::MidiNote* noteForState (const juce::ValueTree&) const;
        te::MidiNote* noteAt (juce::Point<int>) const;
        juce::Array<te::MidiNote*> getSelectedNotes() const;
        juce::Array<te::MidiNote*> getTargetNotes() const;    // seleccionadas, o todas si no hay selección
        bool isSelected (te::MidiNote& n) const    { return selected.contains (n.state); }
        juce::UndoManager* um() const;
        void beginTransaction (const juce::String& name);

        void previewNote (int pitch, int velocity = 100);
        void stopPreview();

        // Acciones
        void deleteSelected();
        void copySelected();
        void paste();
        void duplicateSelected();
        void moveSelected (double beats, int semitones);
        void showFunctionsMenu();
        void showFunctionPanel (int functionID);
        void applyFunction (const juce::String& undoName, std::function<void (const juce::Array<te::MidiNote*>&)>);

        // Automatización
        void refreshParameterList();
        std::vector<ParameterBox::Group> getParameterGroups();
        void setAutomationParam (te::AutomatableParameter*);
        te::AutomatableParameter* getAutomationParam() const;
        float automationValueToY (te::AutomatableParameter&, float value) const;
        float yToAutomationValue (te::AutomatableParameter&, float y) const;
        int automationPointAt (juce::Point<int>) const;

        // Dibujo
        void paintKeys (juce::Graphics&);
        void paintGrid (juce::Graphics&);
        void paintNotes (juce::Graphics&);
        void paintRuler (juce::Graphics&);
        void paintVelocity (juce::Graphics&);
        void paintAutomation (juce::Graphics&);

        void timerCallback() override;
        float lastPlayheadX = -1.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
    };
}
