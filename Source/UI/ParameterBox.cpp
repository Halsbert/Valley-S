#include "ParameterBox.h"

namespace valley
{
namespace
{
    /** Un submenú a medio hacer: los elementos se guardan y se escriben al final, cuando ya se sabe si llevan ●. */
    struct Branch
    {
        struct Item { juce::String name, section; int id = 0; bool automated = false, ticked = false; std::unique_ptr<Branch> sub; };
        std::vector<Item> items;

        Branch& child (const juce::String& name)
        {
            for (auto& i : items)
                if (i.sub != nullptr && i.name == name)
                    return *i.sub;

            items.push_back ({ name, {}, 0, false, false, std::make_unique<Branch>() });
            return *items.back().sub;
        }

        bool any (bool Item::* flag) const
        {
            return std::any_of (items.begin(), items.end(), [flag] (auto& i) { return i.sub != nullptr ? i.sub->any (flag) : i.*flag; });
        }

        void addTo (juce::PopupMenu& m) const
        {
            juce::String section;

            for (auto& i : items)
            {
                if (i.section != section && i.section.isNotEmpty())
                    m.addSectionHeader (i.section);

                section = i.section;

                if (i.sub == nullptr)
                {
                    m.addItem (i.id, (i.automated ? txt ("● ") : juce::String()) + i.name, true, i.ticked);
                    continue;
                }

                juce::PopupMenu sub;
                i.sub->addTo (sub);
                m.addSubMenu ((i.sub->any (&Item::automated) ? txt ("● ") : juce::String()) + i.name, sub, true, nullptr, i.sub->any (&Item::ticked));
            }
        }
    };
}

ParameterBox::ParameterBox()
{
    setTooltip (txt ("Parámetro que se automatiza"));
}

void ParameterBox::show (te::AutomatableParameter* p, const juce::String& name)
{
    shown = p;
    setText (name, juce::dontSendNotification);
}

juce::PopupMenu ParameterBox::createMenu (std::vector<std::function<te::AutomatableParameter*()>>& actions) const
{
    Branch automated, all;

    const auto add = [&actions] (Branch& b, Branch::Item item, std::function<te::AutomatableParameter*()> action)
    {
        actions.push_back (std::move (action));
        item.id = (int) actions.size();
        b.items.push_back (std::move (item));
    };

    for (auto& g : getGroups != nullptr ? getGroups() : std::vector<Group>())
    {
        auto* const catalogue = dynamic_cast<ParameterCatalogue*> (g.plugin.get());

        for (auto* p : catalogue != nullptr ? g.plugin->getAutomatableParameters() : g.params)
        {
            const bool has = p->getCurve().getNumPoints() > 0;
            const auto use = [keep = te::AutomatableParameter::Ptr (p)] { return keep.get(); };

            if (has)
                add (automated, { g.name (*p), {}, 0, true, p == shown.get(), nullptr }, use);

            if (catalogue == nullptr)
                add (all, { g.name (*p), {}, 0, has, p == shown.get(), nullptr }, use);
        }

        if (catalogue == nullptr)
            continue;

        auto& root = all.child (g.plugin->getName());

        for (auto& e : catalogue->getCatalogue())
        {
            auto* b = &root;
            for (auto& step : e.path) b = &b->child (step);

            auto* const p = catalogue->findParameter (e.id);
            add (*b, { e.name, e.section, 0, p != nullptr && p->getCurve().getNumPoints() > 0, p != nullptr && p == shown.get(), nullptr },
                 [keep = g.plugin, catalogue, id = e.id] { return catalogue->useParameter (id); });
        }
    }

    juce::PopupMenu m;

    // Con pocos parámetros ya se ven en la lista
    if (! automated.items.empty() && actions.size() > 24)
    {
        m.addSectionHeader (txt ("Con automatización"));
        automated.addTo (m);
        m.addSectionHeader ("Todos");
    }

    all.addTo (m);
    return m;
}

void ParameterBox::showPopup()
{
    auto actions = std::make_shared<std::vector<std::function<te::AutomatableParameter*()>>>();
    auto menu = createMenu (*actions);
    open = true;

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()).withMaximumNumColumns (1),
                        [safe = juce::Component::SafePointer<ParameterBox> (this), actions] (int r)
                        {
                            if (safe == nullptr)
                                return;

                            safe->open = false;
                            safe->hidePopup();

                            if (juce::isPositiveAndBelow (r - 1, (int) actions->size()))
                                if (auto* p = (*actions)[(size_t) (r - 1)]())
                                    if (safe->onChosen != nullptr)
                                        safe->onChosen (*p);
                        });
}
}
