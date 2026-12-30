#include "UI/ShellColours.h"
// Comping en las carpetas de tomas (como el «Quick Swipe Comping» de Logic).
//
//  - Barra del comp (encima de las tomas): menú de comps, Quick Swipe y las secciones
//    que suenan («T2», «T1»...). Sus bordes se arrastran; clic en una sección: elegir su toma.
//  - Con Quick Swipe: arrastrar sobre una toma elige ese trozo (y lo quita de las demás);
//    clic en una toma: esa toma para la sección de debajo; doble clic: la toma entera.
//    Dentro de lo elegido: los bordes se arrastran (sin huecos) y la sección entera se mueve;
//    soltarla en otra toma la cambia de toma.
//  - Sin Quick Swipe: clic elige la toma entera y las asas de los lados la recortan.
#include "TrackArea.h"

namespace valley
{
namespace
{
    const juce::Colour silenceColour { 0xff4a4f57 };
}

//==============================================================================
int TrackArea::getFolderHeight (te::Clip& c) const
{
    return compBarHeight + ClipHelpers::getNumTakes (c) * laneHeight + 6;
}

float TrackArea::unitToX (te::Clip& c, double unit) const
{
    return beatToX (comp::unitToBeat (c, unit));
}

double TrackArea::xToUnit (te::Clip& c, float x) const
{
    return comp::beatToUnit (c, xToBeat (x));
}

double TrackArea::snapUnit (te::Clip& c, double unit, bool allowSnap) const
{
    if (! allowSnap)
        return unit;

    return comp::beatToUnit (c, snapBeat (comp::unitToBeat (c, unit), true));
}

juce::Range<int> TrackArea::getFolderXRange (te::Clip& c) const
{
    const auto r = comp::getRange (c);
    return { (int) std::floor (unitToX (c, r.getStart())), (int) std::ceil (unitToX (c, r.getEnd())) };
}

juce::Rectangle<int> TrackArea::getCompBarBounds (te::Clip& c, int rowTop) const
{
    const auto xr = getFolderXRange (c);
    return { xr.getStart(), rowTop + getMainHeight() + 2, juce::jmax (130, xr.getLength()), compBarHeight - 2 };
}

juce::Rectangle<int> TrackArea::getTakeLaneBounds (te::Clip& c, int rowTop, int take) const
{
    const auto xr = getFolderXRange (c);
    return { xr.getStart(), rowTop + getMainHeight() + compBarHeight + 3 + take * laneHeight, xr.getLength(), laneHeight - 4 };
}

int TrackArea::compBoundaryAt (te::Clip& c, float x) const
{
    if (comp::getActiveComp (c) < 0)
        return -1;

    const auto secs = comp::getSections (c);

    for (size_t i = 1; i < secs.size(); ++i)
        if (std::abs (unitToX (c, secs[i].start) - x) <= 5.0f)
            return (int) i;

    return -1;
}

//==============================================================================
void TrackArea::paintCompBar (juce::Graphics& g, te::Clip& c, int rowTop)
{
    auto bar = getCompBarBounds (c, rowTop);
    const int active = comp::getActiveComp (c);
    const auto st = comp::getSettings (c);

    g.setColour (ShellColours::background.withAlpha (0.85f));
    g.fillRoundedRectangle (bar.toFloat(), 3.0f);

    const int bx = juce::jmax (bar.getX(), getTimelineBounds().getX());
    auto menu = juce::Rectangle<int> (bx + 2, bar.getY() + 2, 92, bar.getHeight() - 4);
    auto qs = juce::Rectangle<int> (menu.getRight() + 3, menu.getY(), 25, menu.getHeight());
    const float buttonsRight = (float) qs.getRight() + 4.0f;

    // Secciones del comp que suena
    if (active >= 0)
    {
        const auto secs = comp::getSections (c);

        for (size_t i = 0; i < secs.size(); ++i)
        {
            const float x1 = unitToX (c, secs[i].start), x2 = unitToX (c, secs[i].end);
            auto r = juce::Rectangle<float> (x1, (float) bar.getY() + 2.0f, juce::jmax (1.0f, x2 - x1), (float) bar.getHeight() - 4.0f);
            const bool silent = secs[i].take < 0;
            g.setColour (silent ? silenceColour : ShellColours::accentAlt.withAlpha (0.35f + 0.12f * (float) (secs[i].take % 3)));
            g.fillRect (r);

            // El nombre, donde no lo tapen los botones
            auto label = r.withLeft (juce::jmax (r.getX(), buttonsRight));

            if (label.getWidth() > 20.0f)
            {
                g.setColour (ShellColours::text);
                g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
                g.drawText (silent ? txt ("—") : "T" + juce::String (secs[i].take + 1), label.reduced (3.0f, 0.0f), juce::Justification::centredLeft, true);
            }

            if (i > 0)
            {
                g.setColour (ShellColours::accent);
                g.fillRect (juce::Rectangle<float> (x1 - 1.0f, (float) bar.getY(), 2.0f, (float) bar.getHeight()));
            }
        }
    }

    // Botones: comp que suena y Quick Swipe (siempre a la vista, aunque el clip empiece fuera)
    g.setColour (ShellColours::background);
    g.fillRect (menu.getUnion (qs).expanded (2, 0));

    g.setColour (ShellColours::panelLight);
    g.fillRoundedRectangle (menu.toFloat(), 3.0f);
    g.setColour (active >= 0 ? ShellColours::accent : ShellColours::textDim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ((active >= 0 ? comp::getCompName (c, active) : txt ("No Comp")) + txt (" ▾"), menu.reduced (4, 0),
                juce::Justification::centredLeft, true);

    g.setColour (st.quickSwipe ? ShellColours::accent : ShellColours::panelLight);
    g.fillRoundedRectangle (qs.toFloat(), 3.0f);
    g.setColour (st.quickSwipe ? ShellColours::background : ShellColours::textDim);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("QS", qs, juce::Justification::centred);
}

void TrackArea::paintTakeContent (juce::Graphics& g, te::Clip& c, int take, juce::Rectangle<int> area, juce::Colour colour)
{
    if (area.getHeight() < 4)
        return;

    if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
    {
        if (auto* list = ClipHelpers::getMidiTake (*mc, take))
            paintNotes (g, *mc, *list, area, colour);

        return;
    }

    auto* thumb = getFileThumbnail (comp::getTakeFile (c, take));

    if (thumb == nullptr || thumb->getTotalLength() <= 0.0)
        return;

    const auto extent = comp::getTakeExtent (c, take);
    auto tl = getTimelineBounds();
    const int x0 = juce::jmax (area.getX(), tl.getX()), x1 = juce::jmin (area.getRight(), tl.getRight());
    const float midY = (float) area.getCentreY(), halfH = area.getHeight() * 0.5f;
    g.setColour (colour.withAlpha (0.85f));

    for (int x = x0; x < x1; ++x)
    {
        const double a = xToUnit (c, (float) x) - extent.getStart(), b = xToUnit (c, (float) x + 1.0f) - extent.getStart();

        if (b < 0.0 || a > extent.getLength())
            continue;

        float mn = 0.0f, mx = 0.0f;
        thumb->getApproximateMinMax (juce::jmax (0.0, a), juce::jmax (0.0, b) + 1.0e-4, 0, mn, mx);
        g.drawVerticalLine (x, midY - juce::jlimit (-1.0f, 1.0f, mx) * halfH, midY - juce::jlimit (-1.0f, 1.0f, mn) * halfH + 1.0f);
    }
}

//==============================================================================
juce::String TrackArea::compCursorHint (const Hit& hit, juce::Point<int> p) const
{
    if (hit.clip == nullptr)
        return {};

    auto& c = *hit.clip;

    if (hit.type == Hit::compBar)
        return hit.compButton != 0 ? juce::String() : (compBoundaryAt (c, (float) p.x) >= 0 ? "edge" : juce::String());

    const auto st = comp::getSettings (c);

    if (! st.quickSwipe)
    {
        const auto trim = comp::getTakeTrim (c, hit.takeIndex);

        if (std::abs (unitToX (c, trim.getStart()) - (float) p.x) <= 5.0f || std::abs (unitToX (c, trim.getEnd()) - (float) p.x) <= 5.0f)
            return "edge";

        return {};
    }

    if (comp::getActiveComp (c) >= 0)
    {
        const auto secs = comp::getSections (c);
        const int si = comp::findSection (secs, xToUnit (c, (float) p.x));

        if (si >= 0 && secs[(size_t) si].take == hit.takeIndex)
        {
            if (compBoundaryAt (c, (float) p.x) >= 0)
                return "edge";

            return "move";
        }
    }

    return "swipe";
}

bool TrackArea::handleCompMouseDown (const juce::MouseEvent& e, const Hit& hit)
{
    auto& c = *hit.clip;
    auto& um = audio.getEdit().getUndoManager();
    selectOnly (hit.clip);
    compClip = c.itemID;
    compTake = hit.takeIndex;
    compIndex = -1;
    compRowTop = getRowTop (hit.trackIndex);
    dragMoved = false;
    const auto st = comp::getSettings (c);
    const double u = xToUnit (c, (float) e.x);

    if (e.mods.isPopupMenu())
    {
        if (hit.type == Hit::compBar && hit.compButton == 0 && comp::getActiveComp (c) >= 0)
            showSectionMenu (c, comp::findSection (comp::getSections (c), u));
        else
            showCompMenu (c, hit.type == Hit::takeLane ? hit.takeIndex : ClipHelpers::getCurrentTake (c));

        return true;
    }

    if (hit.type == Hit::compBar)
    {
        if (hit.compButton == 1)
        {
            showCompMenu (c, ClipHelpers::getCurrentTake (c));
            return true;
        }

        if (hit.compButton == 2)
        {
            um.beginNewTransaction (txt ("Quick Swipe Comping"));
            auto s = st;
            s.quickSwipe = ! s.quickSwipe;
            comp::setSettings (c, s);
            repaint();
            return true;
        }

        const int b = compBoundaryAt (c, (float) e.x);

        if (b >= 0)
        {
            um.beginNewTransaction (txt ("Move Comp Boundary"));
            compIndex = b;
            comp::setEditing (true);
            drag = Drag::compBoundary;
            return true;
        }

        if (comp::getActiveComp (c) >= 0)
            showSectionMenu (c, comp::findSection (comp::getSections (c), u));

        return true;
    }

    // Carril de una toma
    if (! st.quickSwipe)
    {
        const auto trim = comp::getTakeTrim (c, compTake);
        const float xs = unitToX (c, trim.getStart()), xe = unitToX (c, trim.getEnd());

        if (std::abs ((float) e.x - xs) <= 5.0f || std::abs ((float) e.x - xe) <= 5.0f)
        {
            um.beginNewTransaction (txt ("Trim Take"));
            trimOriginal = trim;
            comp::setEditing (true);
            drag = std::abs ((float) e.x - xs) <= std::abs ((float) e.x - xe) ? Drag::takeTrimStart : Drag::takeTrimEnd;
            return true;
        }

        um.beginNewTransaction (txt ("Select Take"));
        ClipHelpers::setCurrentTake (c, compTake);
        repaint();
        return true;
    }

    um.beginNewTransaction (txt ("Comping"));
    compOriginal = comp::getActiveComp (c) >= 0 ? comp::getSections (c) : std::vector<comp::Section>();
    compStartUnit = u;

    if (! compOriginal.empty())
    {
        const int si = comp::findSection (compOriginal, u);

        if (si >= 0 && compOriginal[(size_t) si].take == compTake)
        {
            const int b = compBoundaryAt (c, (float) e.x);
            comp::setEditing (true);

            if (b >= 0)
            {
                compIndex = b;
                drag = Drag::compBoundary;
            }
            else
            {
                compIndex = si;
                drag = Drag::compSection;
            }

            return true;
        }
    }

    comp::setEditing (true);
    drag = Drag::compSwipe;
    return true;
}

void TrackArea::handleCompDrag (const juce::MouseEvent& e)
{
    auto* c = findClip (compClip);

    if (c == nullptr)
        return;

    const bool snap = ! e.mods.isCtrlDown() && ! e.mods.isAltDown();
    const double u = xToUnit (*c, (float) e.x);

    switch (drag)
    {
        case Drag::compSwipe:
            if (! dragMoved)
                return;

            if (comp::getActiveComp (*c) >= 0 && ! compOriginal.empty())
                comp::setSections (*c, compOriginal);

            comp::swipe (*c, compTake, snapUnit (*c, compStartUnit, snap), snapUnit (*c, u, snap));
            break;

        case Drag::compBoundary:
            comp::moveBoundary (*c, compIndex, snapUnit (*c, u, snap));
            break;

        case Drag::compSection:
        {
            if (! dragMoved || compOriginal.empty())
                return;

            comp::setSections (*c, compOriginal);
            const double start = compOriginal[(size_t) compIndex].start + (u - compStartUnit);
            comp::moveSection (*c, compIndex, snapUnit (*c, start, snap));
            break;
        }

        case Drag::takeTrimStart:
            comp::setTakeTrim (*c, compTake, trimOriginal.withStart (juce::jmin (snapUnit (*c, u, snap), trimOriginal.getEnd())));
            break;

        case Drag::takeTrimEnd:
            comp::setTakeTrim (*c, compTake, trimOriginal.withEnd (juce::jmax (snapUnit (*c, u, snap), trimOriginal.getStart())));
            break;

        default:
            break;
    }

    repaint();
}

void TrackArea::handleCompMouseUp (const juce::MouseEvent& e)
{
    comp::setEditing (false);
    auto* c = findClip (compClip);

    if (c == nullptr)
        return;

    if (drag == Drag::compSwipe && ! dragMoved)
    {
        // Clic en una toma: esa toma para la sección de debajo
        comp::selectSectionAt (*c, compTake, xToUnit (*c, (float) e.x));
    }
    else if (drag == Drag::compSection && dragMoved)
    {
        // Soltar la sección en otra toma: la cambia de toma
        int target = -1;

        for (int i = 0; i < ClipHelpers::getNumTakes (*c); ++i)
            if (e.y >= getTakeLaneBounds (*c, compRowTop, i).getY() && e.y < getTakeLaneBounds (*c, compRowTop, i).getY() + laneHeight)
                target = i;

        if (target >= 0 && target != compTake)
        {
            auto secs = comp::getSections (*c);

            // la sección movida es la que empieza donde la dejamos
            const double start = compOriginal[(size_t) compIndex].start + (xToUnit (*c, (float) e.x) - compStartUnit);
            int best = -1;
            double bestDist = 1.0e9;

            for (size_t i = 0; i < secs.size(); ++i)
                if (secs[i].take == compTake && std::abs (secs[i].start - start) < bestDist)
                {
                    bestDist = std::abs (secs[i].start - start);
                    best = (int) i;
                }

            if (best >= 0)
                comp::setSectionTake (*c, best, target);
        }
    }

    // Al soltar se calcula el audio del comp
    if (comp::getNumComps (*c) > 0 && comp::needsRealise (*c))
        comp::realise (*c);

    compOriginal.clear();
}

void TrackArea::mouseDoubleClickOnTake (te::Clip& c, int take)
{
    auto& um = audio.getEdit().getUndoManager();

    if (comp::getSettings (c).quickSwipe)
    {
        um.beginNewTransaction (txt ("Comp Entire Take"));
        const auto r = comp::getRange (c);
        comp::swipe (c, take, r.getStart(), r.getEnd());
    }
    else
    {
        um.beginNewTransaction (txt ("Select Take"));
        ClipHelpers::setCurrentTake (c, take);
    }

    repaint();
}

//==============================================================================
void TrackArea::showSectionMenu (te::Clip& c, int section)
{
    const auto secs = comp::getSections (c);

    if (! juce::isPositiveAndBelow (section, (int) secs.size()))
        return;

    juce::PopupMenu m;
    m.addSectionHeader (txt ("Use Take for Section…"));

    for (int i = 0; i < ClipHelpers::getNumTakes (c); ++i)
        m.addItem (i + 1, txt ("Take ") + juce::String (i + 1), true, secs[(size_t) section].take == i);

    m.addItem (1000, txt ("Silence"), true, secs[(size_t) section].take < 0);
    auto id = c.itemID;

    m.showMenuAsync (juce::PopupMenu::Options(), [this, id, section] (int r)
    {
        auto* clip = findClip (id);

        if (clip == nullptr || r <= 0)
            return;

        audio.getEdit().getUndoManager().beginNewTransaction (txt ("Comping: Switch Take for Section"));
        comp::setSectionTake (*clip, section, r == 1000 ? -1 : r - 1);
        repaint();
    });
}

void TrackArea::addCompMenuItems (juce::PopupMenu& m, te::Clip& c, int take, int base)
{
    const int active = comp::getActiveComp (c);
    const int numComps = comp::getNumComps (c);
    const auto st = comp::getSettings (c);

    m.addSectionHeader (txt ("Comps"));

    for (int i = 0; i < numComps; ++i)
        m.addItem (base + 100 + i, comp::getCompName (c, i), true, i == active);

    m.addItem (base + 1, txt ("New Comp"));
    m.addItem (base + 2, txt ("Duplicate Comp"), active >= 0);
    m.addItem (base + 3, txt ("Rename Comp…"), active >= 0);
    m.addItem (base + 4, txt ("Delete Comp"), active >= 0);
    m.addSeparator();
    m.addItem (base + 5, txt ("Quick Swipe Comping"), true, st.quickSwipe);

    juce::PopupMenu fades;

    for (int ms : { 0, 5, 10, 20, 50, 100 })
        fades.addItem (base + 200 + ms, ms == 0 ? txt ("No Fade") : juce::String (ms) + " ms", true, std::abs (st.xfadeMs - ms) < 0.5);

    fades.addSeparator();
    fades.addItem (base + 400, txt ("Equal Power"), true, st.curve == comp::Curve::equalPower);
    fades.addItem (base + 401, txt ("Linear"), true, st.curve == comp::Curve::linear);
    fades.addItem (base + 402, txt ("S-Curve"), true, st.curve == comp::Curve::sCurve);
    m.addSubMenu (txt ("Section Crossfade"), fades, ! comp::isMidi (c));

    m.addSeparator();
    m.addItem (base + 10, txt ("Flatten"));
    m.addItem (base + 11, txt ("Flatten and Merge"));
    m.addItem (base + 12, txt ("Export Comp to New Track"), active >= 0);
    m.addItem (base + 13, txt ("Move Comp to New Track"), active >= 0);
    m.addItem (base + 14, txt ("Export Take ") + juce::String (take + 1) + txt (" to New Track"), take >= 0);
    m.addItem (base + 15, txt ("Move Take ") + juce::String (take + 1) + txt (" to New Track"), take >= 0);
    m.addItem (base + 16, txt ("Unpack to New Tracks"));
}

void TrackArea::showCompMenu (te::Clip& c, int take)
{
    juce::PopupMenu m;
    addCompMenuItems (m, c, take, 0);
    auto id = c.itemID;

    m.showMenuAsync (juce::PopupMenu::Options(), [this, id, take] (int r)
    {
        if (r > 0)
            handleCompMenuResult (r, id, take, 0);
    });
}

void TrackArea::handleCompMenuResult (int r, te::EditItemID id, int take, int base)
{
    auto* c = findClip (id);

    if (c == nullptr)
        return;

    auto& um = audio.getEdit().getUndoManager();
    r -= base;
    const int active = comp::getActiveComp (*c);

    if (r >= 100 && r < 200)
    {
        um.beginNewTransaction (txt ("Select Comp"));
        comp::setActiveComp (*c, r - 100);
    }
    else if (r >= 200 && r < 400)
    {
        um.beginNewTransaction (txt ("Comp Fade"));
        auto st = comp::getSettings (*c);
        st.xfadeMs = r - 200;
        comp::setSettings (*c, st);
    }
    else if (r >= 400 && r < 410)
    {
        um.beginNewTransaction (txt ("Fade Curve"));
        auto st = comp::getSettings (*c);
        st.curve = (comp::Curve) (r - 400);
        comp::setSettings (*c, st);
    }
    else switch (r)
    {
        case 1:  um.beginNewTransaction (txt ("New Comp"));     comp::createComp (*c); break;
        case 2:  um.beginNewTransaction (txt ("Duplicate Comp"));  comp::duplicateComp (*c, active); break;
        case 4:  um.beginNewTransaction (txt ("Delete Comp"));    comp::deleteComp (*c, active); break;

        case 3:
        {
            auto* w = new juce::AlertWindow (txt ("Rename Comp"), {}, juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", comp::getCompName (*c, active));
            w->addButton (txt ("OK"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton (txt ("Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, id, active] (int result)
            {
                if (result == 1)
                    if (auto* clip = findClip (id))
                    {
                        audio.getEdit().getUndoManager().beginNewTransaction (txt ("Rename Comp"));
                        comp::renameComp (*clip, active, w->getTextEditorContents ("name"));
                        repaint();
                    }
            }), true);
            break;
        }

        case 5:
        {
            um.beginNewTransaction (txt ("Quick Swipe Comping"));
            auto st = comp::getSettings (*c);
            st.quickSwipe = ! st.quickSwipe;
            comp::setSettings (*c, st);
            break;
        }

        case 10:
        case 11:
            audio.flattenTakeFolder (*c, r == 11);
            expandedClips.removeFirstMatchingValue (id);
            break;

        case 12: audio.takeToNewTrack (*c, -1, false); break;
        case 13: audio.takeToNewTrack (*c, -1, true); break;
        case 14: audio.takeToNewTrack (*c, take, false); break;
        case 15: audio.takeToNewTrack (*c, take, true); break;

        case 16:
            audio.unpackTakeFolder (*c);
            expandedClips.removeFirstMatchingValue (id);
            break;

        default: break;
    }

    rebuild();
}
}
