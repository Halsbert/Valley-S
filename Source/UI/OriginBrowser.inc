static constexpr int browserPage=20;
int returnPage=consolePage;
juce::TextEditor searchSound;
juce::ComboBox soundType, soundColour;
juce::TextButton resetSearch, closeBrowser;
struct PresetButton final : juce::TextButton
{
    juce::String tags;
    PresetButton(juce::String name,juce::String detail):juce::TextButton(name),tags(detail){}
    void paintButton(juce::Graphics& g,bool over,bool down) override
    {
        auto box=getLocalBounds().toFloat().reduced(1);
        g.setColour(findColour(buttonColourId));
        g.fillRoundedRectangle(box,6);
        g.setColour(over||down?juce::Colour(0xffbb7644):graphite.withAlpha(.22f));
        g.drawRoundedRectangle(box,6,over?2.f:1.f);
        auto area=getLocalBounds().reduced(12,2);
        auto ink=findColour(textColourOffId);
        g.setColour(ink);
        g.setFont(juce::FontOptions(15.f,juce::Font::bold));
        g.drawText(getButtonText(),area.removeFromTop(area.getHeight()/2+2),juce::Justification::centredLeft);
        g.setColour(ink.withAlpha(.82f));
        g.setFont(juce::FontOptions(12.f));
        g.drawText(tags,area,juce::Justification::centredLeft);
    }
};
juce::OwnedArray<PresetButton> entries;
juce::StringArray descriptions;
int resultCount=0;
juce::String lastName;
bool lastSide=false;

static juce::String searchable(juce::String s)
{
    return s.toLowerCase().replaceCharacters(txt("áéíóúü"),"aeiouu").trim();
}

void highlightSounds()
{
    const auto name=currentSound();
    for(int i=0;i<entries.size();++i)
    {
        const bool active=sounds.getItemText(i)==name;
        entries[i]->setColour(juce::TextButton::buttonColourId,active?graphite:pearl);
        entries[i]->setColour(juce::TextButton::textColourOffId,active?pearl:graphite);
    }
}

void filterSounds()
{
    if(page!=browserPage)return;
    const auto words=juce::StringArray::fromTokens(searchable(searchSound.getText())," ",{});
    const auto area=plot.withTrimmedTop(88);
    const int w=area.getWidth()/4;
    const int h=std::min(76,area.getHeight()/8);
    resultCount=0;
    for(int i=0;i<entries.size();++i)
    {
        const auto tags=descriptions[i];
        bool match=(soundType.getSelectedId()<=1 || tags.upToFirstOccurrenceOf(txt(" · "),false,false)==soundType.getText())
                && (soundColour.getSelectedId()<=1 || tags.fromFirstOccurrenceOf(txt(" · "),false,false)==soundColour.getText());
        const auto content=searchable(sounds.getItemText(i)+" "+tags);
        for(const auto& term:words)match=match && content.contains(term);
        entries[i]->setVisible(match);
        if(!match)continue;
        entries[i]->setBounds(area.getX()+resultCount%4*w+3,area.getY()+resultCount/4*h+3,w-6,h-6);
        ++resultCount;
    }
    repaint();
}

void layoutBrowser()
{
    auto row=plot.reduced(3,0).removeFromTop(34);
    closeBrowser.setBounds(row.removeFromRight(76).reduced(2,0));
    copySound.setBounds(row.removeFromRight(116).reduced(2,0));
    resetSearch.setBounds(row.removeFromRight(82).reduced(2,0));
    soundColour.setBounds(row.removeFromRight(158).reduced(2,0));
    soundType.setBounds(row.removeFromRight(148).reduced(2,0));
    searchSound.setBounds(row.reduced(2,0));
    filterSounds();
}

void showBrowserControls()
{
    for(auto* c:std::array<juce::Component*,6>{&searchSound,&soundType,&soundColour,&resetSearch,&closeBrowser,&copySound})
        c->setVisible(page==browserPage);
    for(auto* button:entries)button->setVisible(false);
    if(page==browserPage)syncComparison();
}

void paintBrowser(juce::Graphics& g)
{
    g.setColour(graphite);
    g.setFont(juce::FontOptions(15.f,juce::Font::bold));
    auto header=plot.reduced(6,0).withTrimmedTop(42).removeFromTop(40);
    g.drawText(txt("BANCO DE FÁBRICA    /    ")+juce::String(resultCount)+" de "+juce::String(entries.size()),
               header,juce::Justification::centredLeft);
    g.drawText(onB()?txt("Cargar en B"):txt("Cargar en A"),header,juce::Justification::centredRight);
    if(!resultCount)g.drawText(txt("Sin coincidencias. Prueba otro filtro o pulsa Limpiar."),plot,juce::Justification::centred);
}

void setupBrowser()
{
    const char* tags[]={
        "Bajo · Vocal","Bajo · Cálido","Tecla · Brillante","Tecla · Espacial",
        "Atmósfera · Oscuro","Atmósfera · Suave","Bajo · Vocal","Tecla · Suave",
        "Bajo · Neuro","Atmósfera · Espacial","Secuencia · Metálico","Atmósfera · Oscuro",
        "Bajo · Vocal","Lead · Cálido","Bajo · Neuro","Atmósfera · Espacial",
        "Percusión · Metálico","Bajo · Vocal","Percusión · Orgánico","Percusión · Metálico",
        "Percusión · Oscuro","Atmósfera · Orgánico","Atmósfera · Orgánico","Bajo · Neuro",
        "Atmósfera · Suave","Bajo · Neuro","Percusión · Brillante","Atmósfera · Espacial",
        "Bajo · Neuro","Percusión · Metálico","Atmósfera · Cálido"
    };
    juce::StringArray types, colours;
    for(int i=0;i<sounds.getNumItems();++i)
    {
        auto desc=txt(i<int(std::size(tags))?tags[i]:"Otros · Otros");
        descriptions.add(desc);
        types.addIfNotAlreadyThere(desc.upToFirstOccurrenceOf(txt(" · "),false,false));
        colours.addIfNotAlreadyThere(desc.fromFirstOccurrenceOf(txt(" · "),false,false));
        auto* button=entries.add(new PresetButton(sounds.getItemText(i),desc));
        addChildComponent(button);
        button->onClick=[this,i]{
            sounds.setSelectedId(0,juce::dontSendNotification);
            sounds.setSelectedId(sounds.getItemId(i),juce::sendNotificationSync);
            comparisonError.clear();
            syncComparison();
        };
    }
    types.sort(true);
    colours.sort(true);
    soundType.addItem(txt("Todos los tipos"),1);
    soundType.addItemList(types,2);
    soundColour.addItem(txt("Cualquier carácter"),1);
    soundColour.addItemList(colours,2);
    resetSearch.setButtonText(txt("Limpiar"));
    closeBrowser.setButtonText(txt("Volver"));
    resetSearch.onClick=[this]{
        soundType.setSelectedId(1,juce::dontSendNotification);
        soundColour.setSelectedId(1,juce::dontSendNotification);
        searchSound.setText({},false);
        filterSounds();
    };
    resetSearch.onClick();
    soundType.onChange=soundColour.onChange=searchSound.onTextChange=[this]{filterSounds();};
    searchSound.setTextToShowWhenEmpty(txt("Buscar sonido o carácter"),graphite.withAlpha(.65f));
    searchSound.onEscapeKey=[this]{closeBrowser.triggerClick();};
    searchSound.onReturnKey=[this]{
        for(auto* item:entries)
            if(item->isVisible()){item->triggerClick();break;}
    };
    closeBrowser.onClick=[this]{page=returnPage;refresh();};
    browseSounds.onClick=[this]{
        if(page==browserPage){closeBrowser.onClick();return;}
        returnPage=page;
        page=browserPage;
        refresh();
        if(isShowing())searchSound.grabKeyboardFocus();
    };
    for(auto* c:std::array<juce::Component*,6>{&searchSound,&soundType,&soundColour,&resetSearch,&closeBrowser,&copySound})
        addChildComponent(c);
}
