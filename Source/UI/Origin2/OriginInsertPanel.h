#pragma once

#include "OriginControls.h"

/** Un efecto de la biblioteca metido en la cadena de ORIGIN, en su página FX: con su propia cara, la misma que en la pista, y al lado lo que es de la cadena. */
namespace valley::origin2::ui
{
    /** El menú de un mando de fuera: su valor de serie, lo que lo modula y con qué modularlo. */
    void showGuestMenu (Shared&, int insert, te::AutomatableParameter&, juce::Component& where);

    /** Los mandos de un VST3, que no tiene cara nuestra: en dos columnas, con un buscador. Se arrastran, se les sueltan moduladores encima, y el último que se toca en la
        ventana del plugin se pone a la vista. Con el teclado: arriba y abajo eligen, a los lados mueven, Supr al valor de serie. */
    class ControlList  : public juce::Component, private juce::ScrollBar::Listener
    {
    public:
        ControlList (Shared&, int insert, te::Plugin&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void tick();
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override       { if (std::exchange (hover, -1) != -1) repaint(); }
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override             { if (cursor < 0 && ! shown.empty()) cursor = 0; repaint(); }
        void focusLost (FocusChangeType) override               { finish(); repaint(); }
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
        /** El mando de esa fila, o nada. */
        te::AutomatableParameter* paramAt (juce::Point<int>) const;
        juce::Rectangle<int> areaOf (const te::AutomatableParameter&) const;
        /** Lo pone a la vista. */
        void reveal (const te::AutomatableParameter&);
        juce::TextEditor field;
        int getNumShown() const                                 { return (int) shown.size(); }

    private:
        static constexpr int rowHeight = 27, top = 38;
        void filter();
        juce::Rectangle<int> rowArea (int row) const;
        int rowAt (juce::Point<int>) const;
        int lines() const                                       { return ((int) shown.size() + 1) / 2; }
        void scrollBarMoved (juce::ScrollBar*, double) override { repaint(); }
        te::AutomatableParameter* rowParam (int row) const      { return row >= 0 && row < (int) shown.size() ? items[(size_t) shown[(size_t) row]].param.get() : nullptr; }
        void grab (int row);
        void finish();

        Shared& shared;
        int insert;
        te::Plugin::Ptr plugin;
        struct Item { te::AutomatableParameter::Ptr param; juce::String name, text; float value = -1; };
        std::vector<Item> items;
        std::vector<int> shown;                 // los que pasan el buscador
        juce::ScrollBar bar { true };
        int hover = -1, held = -1, cursor = -1;                 // cursor: el de las flechas
        juce::uint32 keyAt = 0;                                 // la última flecha: una tanda es un solo paso de deshacer
        float start = 0, before = 0;
        te::AutomatableParameter* touched = nullptr;
        juce::uint32 touchedAt = 0;
        unsigned seenVersion = 0;
    };

    class InsertPanel  : public juce::Component
    {
    public:
        explicit InsertPanel (Shared&);
        ~InsertPanel() override;
        /** −1: ninguno. */
        void show (int insert);
        int getShown() const                    { return insert; }
        void tick();
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        /** El mando que se puede modular en ese punto, o nada. */
        te::AutomatableParameter* paramAt (juce::Point<int>);
        /** Dónde se ve ese mando (vacío si no se ve). */
        juce::Rectangle<int> areaOf (const te::AutomatableParameter&) const;
        std::function<void (juce::Component&)> onReplace;
        std::function<void()> onRemove;

        faces::Face* getFace() const            { return face; }
        ControlList* getList() const             { return list; }
        Knob mix;
        Push replace, remove, open;
        /** Lo que mueve a este efecto: una fila por ruta. */
        struct Route { std::unique_ptr<Box> amount; std::unique_ptr<Push> cut; int wire = -1; };
        const std::vector<Route>& getRoutes() const     { return routes; }

    private:
        void build();
        void layOutRoutes();
        juce::Rectangle<int> side() const       { return { 8 + bodyWidth + 14, 0, getWidth() - bodyWidth - 30, getHeight() }; }
        Shared& shared;
        int insert = -1, bodyWidth = 700, hidden = 0;
        te::Plugin::Ptr mounted;
        juce::Component frame;                  // recorta la cabecera de la cara: el nombre y los botones ya están en la página
        std::unique_ptr<juce::Component> body;
        faces::Face* face = nullptr;
        ControlList* list = nullptr;
        std::vector<Route> routes;
        juce::String note, delay;
        unsigned seenVersion = 0;
        bool missing = false;
    };
}
