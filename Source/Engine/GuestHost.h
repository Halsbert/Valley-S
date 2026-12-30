#pragma once

#include "Common.h"

namespace valley
{
    /** Un instrumento que lleva otros plugins dentro (ORIGIN, en su cadena de efectos). Tracktion solo recorre los de las pistas y el máster: quien tenga que verlos todos, que
        pregunte aquí. Todo, desde el hilo de la interfaz. */
    struct GuestHost
    {
        virtual ~GuestHost() = default;
        virtual te::Plugin::Array getGuests() const = 0;

        /** Esos plugins y, detrás de cada uno, los que lleve dentro. */
        static te::Plugin::Array with (const te::Plugin::Array& plugins)
        {
            te::Plugin::Array list;
            for (auto p : plugins)
            {
                list.addIfNotAlreadyThere (p);
                if (auto* host = dynamic_cast<GuestHost*> (p)) for (auto g : host->getGuests()) list.addIfNotAlreadyThere (g);
            }
            return list;
        }
        /** Los del proyecto entero. */
        static te::Plugin::Array all (const te::Edit& edit)     { return with (te::getAllPlugins (edit, false)); }

        /** El que lleva dentro a este, o nada si va suelto en su pista. (Su pista la da getOwnerTrack, como a los demás: parche VALLEY_GUEST.) */
        static te::Plugin::Ptr hostOf (const te::Plugin& p)
        {
            for (auto v = p.state.getParent(); v.isValid(); v = v.getParent())
                if (v.hasType (te::IDs::PLUGIN)) return p.edit.getPluginCache().getPluginFor (v);
            return {};
        }
    };
}
