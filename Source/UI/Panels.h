#pragma once

#include "Engine/AudioEngine.h"
#include "UI/Icons.h"
#include "UI/Widgets.h"

namespace valley
{
    /** Franja superior: logo, menús (Archivo, Edición, Pista...), proyecto y CPU. */
    class MenuStrip  : public juce::Component,
                       private juce::Timer
    {
    public:
        MenuStrip (AudioEngine&, juce::MenuBarModel&);
        ~MenuStrip() override;
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        AudioEngine& audio;
        juce::MenuBarComponent menuBar;
        std::unique_ptr<juce::Drawable> logo;
        float cpu = 0.0f;
        juce::String project;
        void timerCallback() override;
    };

    /** Barra de estado (abajo): motor de audio, frecuencia, búfer, entrada y guardado. */
    class StatusBar  : public juce::Component,
                       private juce::Timer
    {
    public:
        explicit StatusBar (AudioEngine&);
        ~StatusBar() override;
        void paint (juce::Graphics&) override;

    private:
        AudioEngine& audio;
        juce::String left, right;
        bool running = false;
        int xruns = -1;
        void timerCallback() override;
    };

    /**
        Inspector (izquierda, como en Logic): la pista seleccionada con su entrada y salida,
        instrumento, efectos, envíos y su canal (fader, vúmetro, panorama, mute y solo).
    */
    class InspectorPanel  : public juce::Component,
                            private juce::Timer
    {
    public:
        explicit InspectorPanel (AudioEngine&);
        ~InspectorPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void rebuild();
        void clear();

        /** Abrir los dispositivos de la pista (al pulsar el instrumento o un efecto). */
        std::function<juce::String()> selectionSummary;
        std::function<void()> onShowDevices;
        /** «+ Efecto»: el menú de efectos del panel de dispositivos. */
        std::function<void (juce::Component&)> onAddEffect;
        /** Cambiar el instrumento (menú). */
        std::function<void (juce::Component&)> onChangeInstrument;

        struct Row;
        struct Channel;

    private:
        AudioEngine& audio;
        te::EditItemID trackID;
        juce::OwnedArray<juce::Component> rows;
        juce::Array<juce::Component*> effectRows;   // filas de efectos, para arrastrarlas
        int dragEffect = -1, dropEffect = -1;
    public:
        void paintOverChildren (juce::Graphics&) override;
    private:
        std::unique_ptr<Channel> channel, channel2;   // la pista y, al lado, su Aux o su destino (como Logic)
        int focusBus = -1;                           // Aux elegido al pulsar un envío
        te::AudioTrack* getSecondTrack (te::AudioTrack&);
        juce::Label nameLabel;
        juce::String signature;
        int contentHeight = 0;

        void timerCallback() override;
        juce::String computeSignature();
        te::AudioTrack* getTrack();

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InspectorPanel)
    };

    /**
        Navegador (derecha, como en Ableton): busca y añade instrumentos, efectos, plugins,
        samples y proyectos. Doble clic: a la pista seleccionada.
    */
    class BrowserPanel  : public juce::Component,
                          private juce::ListBoxModel
    {
    public:
        explicit BrowserPanel (AudioEngine&);
        ~BrowserPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void refresh();

        std::function<void (const juce::File&)> onOpenProject;
        std::function<void (const juce::File&)> onImportSample;

    private:
        enum class Category { instruments, effects, plugins, samples, projects };

        struct Item
        {
            juce::String name, detail;
            juce::String xmlType;              // efecto (o instrumento, con isValleySynth) de Valley S.
            juce::PluginDescription plugin;    // plugin externo
            bool isPlugin = false, isValleySynth = false;
            juce::File file;
            juce::String key;                  // para favoritos
            bool isHeader = false, favourite = false;
            int effectGroup = -1;
            bool expanded = false;
        };

        // Favoritos (instrumentos, efectos y plugins), guardados en los ajustes
        juce::StringArray favourites;
        void toggleFavourite (const juce::String& key);
        void sortFavouritesFirst();

        AudioEngine& audio;
        juce::TextEditor search;
        juce::OwnedArray<juce::Button> categoryButtons;
        juce::ListBox list;

        struct Content  : public juce::Component
        {
            std::function<void (juce::Graphics&)> onPaint;
            void paint (juce::Graphics& g) override   { if (onPaint) onPaint (g); }
        };

        struct Scroller  : public juce::Viewport
        {
            std::function<void()> onMoved;
            void visibleAreaChanged (const juce::Rectangle<int>&) override   { if (onMoved) onMoved(); }
        };

        Content content;       // categorías y lista, que se deslizan juntas
        Scroller viewport;
        int listTop = 0;
        void paintContent (juce::Graphics&);
        void placeList();
        Category category = Category::effects;
        juce::Array<Item> items;
        juce::BigInteger expandedEffectGroups;
        bool toggleEffectGroup (int row);
        juce::Array<juce::File> sampleCache;
        bool samplesScanned = false;
        juce::Rectangle<int> librarySection, listSection;

        void setCategory (Category);
        void rebuildItems();
        int countFor (Category);
        void activate (int row);

        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        void returnKeyPressed (int row) override;
        void selectedRowsChanged (int) override;
        juce::String getTooltipForRow (int row) override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BrowserPanel)
    };
}
