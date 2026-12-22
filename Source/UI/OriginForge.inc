using ForgeBank=origin::Forge;
ForgeBank forge;
std::vector<ForgeBank> forgeHistory;
ForgeBank::Trace ink {};
std::array<float,ForgeBank::size> forgeWave {};
int forgeFrame=0, forgeDrag=0, previousIndex=-1;
float previousInk=0;
juce::TextButton forgeAudio {"Fuente"}, forgeTake {"Toma"}, forgeTable {"Leer tabla"},
    forgeBridge {"Unir 1 y 16"}, forgeUndo {"Deshacer"}, forgeApply {"Crear WAV"}, forgeTilt {"Brillo"}, forgeSpin {"Dispersar"};
juce::ComboBox forgeTarget, forgeView;
juce::Label forgeInfo;
std::array<juce::Component*,11> forgeTools()
{
    return {&forgeAudio,&forgeTake,&forgeTable,&forgeBridge,&forgeUndo,&forgeApply,&forgeTarget,&forgeView,&forgeTilt,&forgeSpin,&forgeInfo};
}
void forgeStatus(const juce::String& text)
{
    forgeInfo.setText(text,juce::dontSendNotification);
}
void refreshForge()
{
    ForgeBank::render(forge.bank[forgeFrame],forgeWave.data());
    forgeUndo.setEnabled(!forgeHistory.empty());
    repaint(plot);
}
void saveForgeStep()
{
    if(forgeHistory.size()>=24)forgeHistory.erase(forgeHistory.begin());
    forgeHistory.push_back(forge);
}
int forgeOsc() const {return 6+6*std::max(0,forgeTarget.getSelectedItemIndex());}
void importForge(bool take,bool table)
{
    std::vector<float> audio;
    int sr=0;
    bool trimmed=false;
    if(take)
    {
        if(!engine.copyOriginTake(audio,sr)){forgeStatus(txt("Graba primero en Resample"));return;}
    }
    else
    {
        auto error=readOriginAudio(activeSource(),audio,sr,trimmed);
        if(error.isNotEmpty()){forgeStatus(error);return;}
    }
    ForgeBank next;
    const double period=sr/(440.*std::exp2((parameter(44)-69.)/12.));
    if(!next.load(audio,period,table))
    {
        forgeStatus(table?txt("Usa una tabla de ciclos de 2048 muestras"):txt("Revisa la duración, el nivel y la raíz MIDI"));
        return;
    }
    saveForgeStep();
    forge=next;
    forgeFrame=0;
    refreshForge();
    forgeStatus(trimmed?txt("Leídos los primeros 20 s"):txt("16 ciclos listos. Pulsa Crear WAV para aplicarlos."));
}
void applyForge()
{
    const auto folder=juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("Valley S").getChildFile("ORIGIN");
    const auto file=folder.getChildFile("Forge-"+juce::Uuid().toString()+".wav");
    if(folder.createDirectory().failed() || !writeOriginWav(file,forge.exportTable(),48000) || !engine.importSource(file))
    {
        forgeStatus(txt("Error al crear o cargar la tabla WAV"));
        return;
    }
    engine.getUndoManager()->beginNewTransaction("ORIGIN Forge");
    write(forgeOsc(),6);
    write(forgeOsc()+4,100.f*forgeFrame/(ForgeBank::frames-1));
    forgeStatus(txt("Tabla activa en ")+forgeTarget.getText()+txt("    ·    Música / Valley S / ORIGIN / ")+file.getFileName());
}
void setupForge()
{
    for(auto* item:forgeTools())addChildComponent(item);
    forgeTarget.addItemList(juce::StringArray{"OSC A","OSC B","OSC C"},1);
    forgeTarget.setSelectedId(1,juce::dontSendNotification);
    forgeTarget.onChange=[this]{if(page==16)refresh();};
    forgeView.addItemList(juce::StringArray{"Amplitud","Fase"},1);
    forgeView.setSelectedId(1,juce::dontSendNotification);
    forgeView.onChange=[this]{repaint(plot);};
    forgeAudio.onClick=[this]{importForge(false,false);};
    forgeTake.onClick=[this]{importForge(true,false);};
    forgeTable.onClick=[this]{importForge(false,true);};
    forgeBridge.onClick=[this]{saveForgeStep();forge.bridge();refreshForge();forgeStatus(txt("Ciclos intermedios interpolados en amplitud y fase"));};
    forgeUndo.onClick=[this]{
        if(forgeHistory.empty())return;
        forge=forgeHistory.back();
        forgeHistory.pop_back();
        refreshForge();
        forgeStatus(txt("Edición recuperada. Crear WAV aplica los cambios."));
    };
    forgeTilt.onClick=[this]{saveForgeStep();forge.deform(forgeFrame,false);refreshForge();forgeStatus(txt("Realce progresivo de armónicos. Crear WAV aplica los cambios."));};
    forgeSpin.onClick=[this]{saveForgeStep();forge.deform(forgeFrame,true);refreshForge();forgeStatus(txt("Fases dispersadas. Crear WAV aplica los cambios."));};
    forgeApply.onClick=[this]{applyForge();};
    forgeInfo.setColour(juce::Label::textColourId,graphite);
    forgeStatus(txt("Dibuja arriba o edita los armónicos abajo. Ajusta la raíz MIDI antes de analizar audio."));
    refreshForge();
}
void layoutForge(juce::Rectangle<int>& area)
{
    auto tools=forgeTools();
    auto row=area.removeFromTop(34);
    const int w=row.getWidth()/10;
    for(int i=0;i<10;++i)tools[i]->setBounds(row.removeFromLeft(w).reduced(2,1));
    forgeInfo.setBounds(area.removeFromTop(28));
}
juce::Rectangle<float> forgeStrip() const
{
    auto area=plot.toFloat().reduced(16,10);
    return area.removeFromTop(30);
}
juce::Rectangle<float> forgePanel(bool bars) const
{
    auto area=plot.toFloat().reduced(16,10);
    area.removeFromTop(40);
    auto top=area.removeFromTop(area.getHeight()*.53f);
    return (bars?area:top).reduced(0,6);
}
void paintForge(juce::Graphics& g)
{
    const auto warm=juce::Colour(0xffffc38e);
    auto strip=forgeStrip();
    const float w=strip.getWidth()/ForgeBank::frames;
    for(int i=0;i<ForgeBank::frames;++i)
    {
        auto box=strip.removeFromLeft(w).reduced(2,1);
        g.setColour(i==forgeFrame?warm:pearl.withAlpha(.09f));
        g.fillRoundedRectangle(box,4);
        g.setColour(i==forgeFrame?graphite:pearl);
        g.drawText(juce::String(i+1),box.toNearestInt(),juce::Justification::centred);
    }
    auto wave=forgePanel(false);
    const auto bars=forgePanel(true);
    g.setColour(pearl.withAlpha(.13f));
    g.drawHorizontalLine(int(wave.getCentreY()),wave.getX(),wave.getRight());
    for(int i=0;i<=16;++i)
        g.drawVerticalLine(int(wave.getX()+i*wave.getWidth()/16),wave.getY(),wave.getBottom());
    juce::Path trace;
    for(int i=0;i<=ForgeBank::size;++i)
    {
        const float x=wave.getX()+wave.getWidth()*i/ForgeBank::size;
        const float y=wave.getCentreY()-forgeWave[i%ForgeBank::size]*wave.getHeight()*.5f;
        if(i==0)trace.startNewSubPath(x,y);else trace.lineTo(x,y);
    }
    g.setColour(pearl);g.strokePath(trace,juce::PathStrokeType(1.8f));
    const auto& frame=forge.bank[forgeFrame];
    const bool phase=forgeView.getSelectedId()==2;
    const float step=bars.getWidth()/ForgeBank::bins;
    const float base=phase?bars.getCentreY():bars.getBottom();
    for(int i=0;i<ForgeBank::bins;++i)
    {
        const float x=bars.getX()+i*step;
        g.setColour(pearl.withAlpha(.07f));
        g.fillRect(x+1,bars.getY(),step-2,bars.getHeight());
        const float level=phase?float(frame.phase[i]/ForgeBank::tau):std::sqrt(std::min(1.f,frame.amplitude[i]));
        const float y=base-bars.getHeight()*level;
        g.setColour(i%4==0?warm:pearl);
        g.fillRect(x+1,std::min(y,base),step-2,std::max(1.f,std::abs(y-base)));
    }
}
void editForge(juce::Point<float> pt,bool begin)
{
    if(begin)
    {
        previousIndex=-1;
        forgeDrag=forgeStrip().contains(pt)?1:forgePanel(false).contains(pt)?2:forgePanel(true).contains(pt)?3:0;
        if(forgeDrag>=2)
        {
            saveForgeStep();
            for(int i=0;i<ForgeBank::points;++i)ink[i]=forgeWave[i*ForgeBank::size/ForgeBank::points];
        }
    }
    if(!forgeDrag)return;
    const auto area=forgeDrag==1?forgeStrip():forgePanel(forgeDrag==3);
    const int count=forgeDrag==1?ForgeBank::frames:forgeDrag==2?ForgeBank::points:ForgeBank::bins;
    const int index=std::clamp(int(count*(pt.x-area.getX())/area.getWidth()),0,count-1);
    if(forgeDrag==1){forgeFrame=index;refreshForge();return;}
    const float value=std::clamp((area.getBottom()-pt.y)/area.getHeight(),0.f,1.f);
    auto& frame=forge.bank[forgeFrame];
    if(previousIndex<0)previousIndex=index;
    for(int i=std::min(index,previousIndex);i<=std::max(index,previousIndex);++i)
    {
        const float v=index==previousIndex?value:previousInk+(value-previousInk)*(i-previousIndex)/(index-previousIndex);
        if(forgeDrag==2)ink[i]=2*v-1;
        else if(forgeView.getSelectedId()==2)frame.phase[i]=float((v-.5)*ForgeBank::tau);
        else frame.amplitude[i]=v*v;
    }
    if(forgeDrag==2)frame=ForgeBank::analyse(ink,false);
    previousIndex=index;
    previousInk=value;
    if(forgeDrag==3)
        forgeStatus(txt("Armónico ")+juce::String(index+1)+txt("    ·    Amplitud ")+juce::String(frame.amplitude[index],3)
                    +txt("    ·    Fase ")+juce::String(frame.phase[index]*360./ForgeBank::tau,1)+txt(" grados"));
    else forgeStatus(txt("Ciclo editado. Pulsa Crear WAV para aplicar la tabla."));
    refreshForge();
}
