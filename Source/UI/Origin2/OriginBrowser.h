#pragma once

#include "OriginControls.h"

/** El buscador de presets de ORIGIN 2, y las variaciones del sonido. Ocupa la página, como el LFO en grande. */
namespace valley::origin2::ui
{
    class Browser  : public juce::Component, private juce::ListBoxModel
    {
    public:
        explicit Browser (Shared&);
        ~Browser() override;
        void paint (juce::Graphics&) override;
        void tick();
        /** Vuelve a leer los del usuario y los favoritos. */
        void refresh();
        /** Los que se ven, con lo que se haya buscado: por estos pasan las flechas de la barra. */
        const std::vector<Presets::Item>& getShown();
        void search (const juce::String& text);
        void showGroup (const juce::String& name);
        bool isFavorite (const Presets::Item&) const;
        void setFavorite (const Presets::Item&, bool);
        juce::ListBox& getList()                { return list; }
        void focusList();

        std::function<void (const Presets::Item&)> onPick;
        std::function<void()> onClose, onOpenFile, onSave;

    private:
        struct Entry { Presets::Item item; juce::String key, group, tags, text; };
        struct Amount;
        void filter();
        void vary (int seed);
        /** Ha cambiado la cantidad o un candado: si lo que suena es una variación, se rehace; si no, queda para la próxima. */
        void remake();
        int getNumRows() override               { return (int) shown.size(); }
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
        void listBoxItemClicked (int, const juce::MouseEvent&) override;
        void selectedRowsChanged (int) override;
        void returnKeyPressed (int) override;
        juce::String getNameForRow (int) override;

        Shared& shared;
        std::vector<Entry> all;
        std::vector<Presets::Item> shown;
        std::vector<int> places;                // de cada uno que se ve, su sitio en `all`
        juce::StringArray favorites;
        juce::String group { "All" }, current;
        int slowly = 0;
        bool quiet = false, varied = false, loaded = false;
        Recipe recipe;

        juce::TextEditor field;
        juce::OwnedArray<Push> groups, locks;
        juce::ListBox list { "Presets", this };
        Push close, open, save, folder, make, previous, next, seed, back;
        std::unique_ptr<Amount> amount;
        Still still;
    };
}
