juce::TextButton compareA {"A"}, compareB {"B"}, browseSounds, copySound;
juce::String comparisonError;

bool onB() const { return bool(engine.state.getProperty("originSideB",false)); }

juce::String currentSound() const
{
    return engine.state.getProperty("originSoundName").toString();
}

// The active sound lives in the normal parameters. Store the other by stable
// parameter ID so future additions can fall back to their factory defaults.
juce::String captureAlternate()
{
    juce::XmlElement xml("OriginAlternate");
    xml.setAttribute("name",currentSound());
    xml.setAttribute("source",engine.state.getProperty("originFile").toString());
    for(int i=0;i<origin::end;++i)
        xml.setAttribute(engine.getSpecs()[size_t(i)].id,double(parameter(i)));
    return xml.toString(juce::XmlElement::TextFormat().singleLine());
}

void syncComparison()
{
    const bool b=onB();
    for(auto* button:{&compareA,&compareB})
    {
        const bool active=(button==&compareB)==b;
        button->setColour(juce::TextButton::buttonColourId,active?graphite:pearl);
        button->setColour(juce::TextButton::textColourOffId,active?pearl:graphite);
    }
    const auto name=currentSound();
    browseSounds.setButtonText(comparisonError.isNotEmpty()?comparisonError:
        (name.isEmpty()?txt("Presets"):name)+txt("  ▾"));
    copySound.setButtonText(b?txt("Copiar B a A"):txt("Copiar A a B"));
    if(page==browserPage)highlightSounds();
}

void switchSound(bool toB)
{
    comparisonError.clear();
    if(toB==onB()){syncComparison();return;}
    const auto stored=engine.state.getProperty("originAlternate").toString();
    const auto previous=captureAlternate();
    Patch next {};
    juce::String name=currentSound();
    if(stored.isNotEmpty())
    {
        auto xml=juce::XmlDocument::parse(stored);
        if(!xml || !xml->hasTagName("OriginAlternate"))
        {
            comparisonError=txt("Error A/B");
            syncComparison();
            return;
        }
        for(int i=0;i<origin::end;++i)
        {
            const auto& spec=engine.getSpecs()[size_t(i)];
            const double value=xml->getDoubleAttribute(spec.id,spec.def);
            if(!std::isfinite(value) || float(value)<spec.min || float(value)>spec.max)
            {
                comparisonError=txt("Error A/B");
                syncComparison();
                return;
            }
            next[size_t(i)]=float(value);
        }
        name=xml->getStringAttribute("name");
        const auto source=xml->getStringAttribute("source");
        if(source!=engine.state.getProperty("originFile").toString())
        {
            if(source.isEmpty())engine.clearOriginSource();
            else if(!juce::File::isAbsolutePath(source) || !engine.importSource(juce::File(source)))
            {
                comparisonError=txt("Falta audio");
                syncComparison();
                return;
            }
        }
    }
    auto* undo=engine.getUndoManager();
    undo->beginNewTransaction("ORIGIN A/B");
    engine.state.setProperty("originAlternate",previous,undo);
    engine.state.setProperty("originSideB",toB,undo);
    engine.state.setProperty("originSoundName",name,undo);
    if(stored.isNotEmpty())
        for(int i=0;i<origin::end;++i)
            if(parameter(i)!=next[size_t(i)])
                engine.getParam(i).setParameter(next[size_t(i)],juce::sendNotificationSync);
    for(auto* c:controls)c->sync(true);
    syncLive();
    syncComparison();
    repaint();
}

void setupComparison()
{
    browseSounds.setTooltip(txt("Abrir o cerrar el banco de presets"));
    compareA.onClick=[this]{switchSound(false);};
    compareB.onClick=[this]{switchSound(true);};
    copySound.onClick=[this]{
        auto* undo=engine.getUndoManager();
        undo->beginNewTransaction("ORIGIN copiar sonido");
        engine.state.setProperty("originAlternate",captureAlternate(),undo);
        comparisonError.clear();
        syncComparison();
        copySound.setButtonText(txt("Copiado"));
    };
    copySound.setTooltip(txt("Sustituye la otra versión con el sonido actual. Puedes deshacerlo."));
    for(auto* b:{&compareA,&compareB,&browseSounds})addAndMakeVisible(b);
    syncComparison();
}
