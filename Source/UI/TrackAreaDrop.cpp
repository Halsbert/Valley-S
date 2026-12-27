// Arrastrar un clip de audio del arreglo a Kickopotamus, Suricaja, Percuspín o Grillo.
// - Se puede soltar en su módulo, en su ventana o en la cabecera de su pista.
// - Entra solo el trozo que se ve del clip, tal como suena; el clip se queda donde estaba.
// - Al pulsar un clip se elige su pista y el módulo del instrumento deja de verse: si se venía de una pista con uno
//   de estos instrumentos, al salir del arreglo vuelve a verse; y parándose sobre la cabecera de una, se abre la suya.
#include "TrackArea.h"
#include "AudioDrop.h"
#include "Engine/Effects/Estuario.h"

namespace valley
{
namespace
{
    constexpr juce::uint32 openAfterMs = 450;
}

/** La etiqueta que acompaña al ratón. */
struct TrackArea::DropLabel  : public juce::Component
{
    DropLabel()
    {
        setInterceptsMouseClicks (false, false);
        setAlwaysOnTop (true);
        addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresMouseClicks | juce::ComponentPeer::windowIgnoresKeyPresses);
    }

    void show (const juce::String& newText, juce::Point<int> screen)
    {
        const auto font = juce::Font (Fonts::ui (12.0f, true));
        text = newText;
        // Separada del ratón: justo debajo tiene que seguir estando la ventana donde se suelta
        setBounds (screen.x + 16, screen.y + 18, (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, text)) + 20, 24);
        setVisible (true);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::accent);
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (Fonts::ui (12.0f, true)));
        g.drawText (text, getLocalBounds().reduced (10, 0), juce::Justification::centredLeft, true);
    }

    juce::String text;
};

TrackArea::ClipDrop::ClipDrop() = default;
TrackArea::ClipDrop::~ClipDrop() = default;

te::Plugin* TrackArea::getDropInstrument (te::AudioTrack* t) const
{
    auto* p = t != nullptr ? AudioEngine::getInstrumentOf (*t) : nullptr;
    if (audiodrop::canTakeAudio (p)) return p;
    if (t != nullptr)
        for (auto* effect : t->pluginList.getPlugins())
            if (dynamic_cast<fx::ImpulseEditor*> (effect)) return effect;
    return nullptr;
}

void TrackArea::prepareClipDrop (te::Clip& clip, te::AudioTrack* trackBefore)
{
    clipDrop = std::make_unique<ClipDrop>();
    clipDrop->clip = clip.itemID;
    clipDrop->originals = dragOriginals;
    clipDrop->selected = selectedClips;

    if (getDropInstrument (trackBefore) != nullptr)
        clipDrop->trackBefore = trackBefore->itemID;
}

void TrackArea::setDropOver (juce::Component* target, juce::Point<int> screen, te::EditItemID header)
{
    auto& d = *clipDrop;

    if (auto* old = d.target.getComponent(); old != nullptr && old != target)
        dynamic_cast<AudioDropTarget*> (old)->audioOver ({}, false);

    d.target = target;

    if (target != nullptr)
        dynamic_cast<AudioDropTarget*> (target)->audioOver (target->getLocalPoint (nullptr, screen), true);

    if (d.header != header)
    {
        d.header = header;
        d.headerSince = juce::Time::getMillisecondCounter();
        repaint();
    }
}

bool TrackArea::handleClipDrop (const juce::MouseEvent& e)
{
    if (clipDrop == nullptr || ! dragMoved || ! clipaudio::canRead (findClip (clipDrop->clip)))
        return clipDrop != nullptr && clipDrop->over;

    auto& d = *clipDrop;
    const auto screen = e.getScreenPosition();
    auto* target = audiodrop::findTargetAt (screen);
    te::EditItemID header;
    juce::String where;

    if (target == nullptr && e.y >= getHeight())
    {
        // Por debajo del arreglo: que se vea el módulo de la pista de la que se venía
        if (d.masterBefore) audio.selectMaster();
        else if (auto* t = findTrack (d.trackBefore); t != audio.getSelectedTrack() && getDropInstrument (t) != nullptr)
            audio.selectTrack (t);
    }
    else if (target == nullptr && e.x >= 0 && e.x < headerWidth && e.y >= rulerHeight)
    {
        auto* t = audio.getTracks()[getTrackIndexAt (e.y)];

        if (auto* p = getDropInstrument (t))
        {
            header = t->itemID;
            where = p->getName();
        }
    }

    setDropOver (target, screen, header);
    const bool over = target != nullptr || header.isValid();

    if (over && ! d.over)
        returnClips();

    d.over = over;

    if (over)
    {
        if (d.label == nullptr)
            d.label = std::make_unique<DropLabel>();

        auto* c = findClip (d.clip);
        d.label->show ("+  " + (c != nullptr ? c->getName() : juce::String()) + (where.isNotEmpty() ? txt ("  →  ") + where : juce::String()), screen);
    }
    else
    {
        d.label.reset();
    }

    return over;
}

/** Al pararse sobre la cabecera de una pista, se abre su módulo para poder elegir dónde soltar. */
void TrackArea::updateClipDrop()
{
    if (clipDrop == nullptr || ! clipDrop->header.isValid() || juce::Time::getMillisecondCounter() - clipDrop->headerSince < openAfterMs)
        return;

    if (auto* t = findTrack (clipDrop->header); t != nullptr && t != audio.getSelectedTrack())
        audio.selectTrack (t);
}

/** Los clips que ya se habían movido (o copiado) vuelven a su sitio, sin rastro. */
void TrackArea::returnClips()
{
    if (clipEditActive)
    {
        auto& um = audio.getEdit().getUndoManager();
        fades::setEditing (false);
        clipEditActive = false;
        editPairs.clear();
        um.undoCurrentTransactionOnly();
        um.beginNewTransaction (txt ("Mover clips"));
    }

    dragCopied = false;
    dragOriginals = clipDrop->originals;
    selectedClips = clipDrop->selected;
    repaint();
}

/** Al soltar: verdadero si el clip ha ido a un instrumento (y no hay nada que mover). */
bool TrackArea::finishClipDrop (const juce::MouseEvent& e)
{
    if (clipDrop == nullptr)
        return false;

    const auto d = std::move (clipDrop);
    d->label.reset();
    repaint();

    if (! d->over)
    {
        // Solo se ha movido el clip: queda elegida su pista
        if (auto* c = findClip (d->clip); c != nullptr && dragMoved)
            audio.selectTrack (dynamic_cast<te::AudioTrack*> (c->getTrack()));

        return false;
    }

    auto* clip = findClip (d->clip);
    juce::Component::SafePointer<juce::Component> component = d->target;
    auto* target = dynamic_cast<AudioDropTarget*> (component.getComponent());
    te::Plugin::Ptr instrument = target == nullptr ? getDropInstrument (findTrack (d->header)) : nullptr;

    if (target != nullptr)
        target->audioOver ({}, false);

    if (clip == nullptr || (target == nullptr && instrument == nullptr))
        return true;

    juce::MouseCursor::showWaitCursor();
    AudioPiece piece;
    juce::String error;
    bool ok = clipaudio::readClip (*clip, piece, target != nullptr ? target->getMaxSeconds() : audiodrop::getMaxSeconds (*instrument));

    if (! ok)
        error = txt ("No se ha podido leer el audio de este clip.");
    else if (target != nullptr)
        ok = component != nullptr && target->audioDropped (piece, component->getLocalPoint (nullptr, e.getScreenPosition()), error);
    else
        ok = audiodrop::give (*instrument, piece, error);

    juce::MouseCursor::hideWaitCursor();

    if (! ok)
        audiodrop::showError (txt ("Añadir audio"), error);
    else if (instrument != nullptr)
        audio.selectTrack (findTrack (d->header));

    return true;
}

void TrackArea::paintClipDrop (juce::Graphics& g)
{
    if (clipDrop == nullptr || ! clipDrop->header.isValid())
        return;

    const auto tracks = audio.getTracks();

    for (int i = 0; i < tracks.size(); ++i)
        if (tracks[i]->itemID == clipDrop->header)
        {
            const auto r = juce::Rectangle<int> (0, getRowTop (i), headerWidth, getRowHeight (*tracks[i])).toFloat().reduced (2.0f);
            g.setColour (Colours::turquoise.withAlpha (0.25f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (Colours::accentAlt);
            g.drawRoundedRectangle (r, 5.0f, 2.0f);
        }
}
}
