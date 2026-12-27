#pragma once

#include "Common.h"
#include "Engine/ParameterCatalogue.h"

#include <functional>

namespace valley
{
    /** El desplegable que elige qué parámetro se automatiza. Los plugins normales salen en una lista; los instrumentos
        con cientos de mandos, en submenús por sonidos, capas y efectos. Arriba, los que ya tienen automatización. */
    class ParameterBox  : public juce::ComboBox
    {
    public:
        struct Group
        {
            te::Plugin::Ptr plugin;
            juce::Array<te::AutomatableParameter*> params;                     // si el plugin tiene catálogo, no se usan
            std::function<juce::String (te::AutomatableParameter&)> name;
        };

        ParameterBox();

        /** Los plugins que se ofrecen; se pide cada vez que se abre el menú. */
        std::function<std::vector<Group>()> getGroups;
        std::function<void (te::AutomatableParameter&)> onChosen;

        /** Enseña ese parámetro como el elegido. */
        void show (te::AutomatableParameter*, const juce::String& name);
        bool isOpen() const                                                    { return open; }

        void showPopup() override;

        /** El menú y qué hace cada número (público para la autoprueba). */
        juce::PopupMenu createMenu (std::vector<std::function<te::AutomatableParameter*()>>& actions) const;

    private:
        te::AutomatableParameter::Ptr shown;
        bool open = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterBox)
    };
}
