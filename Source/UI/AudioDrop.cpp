#include "AudioDrop.h"
#include "Engine/Chameleon/Chameleon.h"
#include "Engine/Effects/Estuario.h"
#include "Engine/Grillo/Grillo.h"
#include "Engine/Kick/KickSamples.h"
#include "Engine/Granite/Granite.h"
#include "Engine/Kick/Kickopotamus.h"
#include "Engine/Origin2/Origin2.h"
#include "Engine/Percu/Percuspin.h"

namespace valley::audiodrop
{
juce::Component* findTargetAt (juce::Point<int> screenPosition)
{
    for (auto* c = juce::Desktop::getInstance().findComponentAt (screenPosition); c != nullptr; c = c->getParentComponent())
        if (dynamic_cast<AudioDropTarget*> (c) != nullptr)
            return c;

    return nullptr;
}

bool canTakeAudio (te::Plugin* p)
{
    return dynamic_cast<kick::SampleUser*> (p) != nullptr || dynamic_cast<grillo::Grillo*> (p) != nullptr;
}

double getMaxSeconds (te::Plugin& p)
{
    if (dynamic_cast<granite::Granite*> (&p) != nullptr) return granite::Granite::maxSeconds;
    if (dynamic_cast<chameleon::Chameleon*> (&p) != nullptr) return chameleon::Chameleon::maxSampleSeconds;
    if (dynamic_cast<origin2::Origin2*> (&p) != nullptr) return origin2::Origin2::maxSampleSeconds;
    return dynamic_cast<kick::SampleUser*> (&p) != nullptr ? kick::SampleStore::maxSeconds : 0.0;
}

bool give (te::Plugin& p, const AudioPiece& piece, juce::String& error)
{
    if (auto* ir = dynamic_cast<fx::ImpulseEditor*> (&p))
        return ir->setImpulse (piece, error);

    if (auto* k = dynamic_cast<kick::Kickopotamus*> (&p))
        return k->addSampleLayer (piece, error);

    if (auto* gr = dynamic_cast<granite::Granite*> (&p))
        return gr->setSample (piece, error);

    if (auto* o = dynamic_cast<origin2::Origin2*> (&p))
        return o->setSample (o->getDropOscillator(), piece, error);

    if (auto* c = dynamic_cast<chameleon::Chameleon*> (&p))
        return c->addSample (piece, -1, error);

    if (auto* pe = dynamic_cast<percu::Percuspin*> (&p))
        return pe->addSampleLayer (pe->getSelectedPad(), piece, error);

    if (auto* g = dynamic_cast<grillo::Grillo*> (&p))
        return g->setSampleOf (juce::jmax (0, g->getSelected()), piece, error);

    return false;
}

bool hasAudioFiles (const juce::StringArray& files)
{
    return std::any_of (files.begin(), files.end(), [] (auto& f) { return AudioEngine::isAudioFile (juce::File (f)); });
}

void dropFiles (AudioDropTarget& target, const juce::StringArray& files, std::function<juce::Point<int> (int)> at)
{
    int n = 0;

    for (auto& f : files)
    {
        const juce::File file (f);

        if (! AudioEngine::isAudioFile (file))
            continue;

        AudioPiece piece;
        juce::String error;

        if (! clipaudio::readFile (file, piece, target.getMaxSeconds()))
            error = txt ("Could not read ") + file.getFileName() + ".";

        if (error.isNotEmpty() || ! target.audioDropped (piece, at (n++), error))
        {
            showError (txt ("Add Audio"), error);
            return;
        }
    }
}

void showError (const juce::String& instrument, const juce::String& message)
{
    // Con función de vuelta: sin ella, en Windows abre un bucle modal
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, instrument, message, {}, nullptr,
                                            juce::ModalCallbackFunction::create ([] (int) {}));
}
}
