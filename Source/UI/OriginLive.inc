// The strip edits the same twelve slots as the patch bay.
juce::ComboBox liveSource, liveRoutes;
juce::Slider liveAmount;
juce::TextButton liveRemove {"Quitar"};
juce::Rectangle<int> liveBar;
int liveDrag=0, hoverTarget=-1;
bool routesFull=false;
std::array<int,origin::slotCount> liveKeys {};

bool livePage() const { return page==consolePage || page==reactorPage; }
int liveBase() const { return origin::routes+3*routeIndex; }

void syncLive()
{
    if(!livePage())return;
    std::array<int,origin::slotCount> keys {};
    int first=-1;
    for(int i=0;i<origin::slotCount;++i)
    {
        const int base=origin::routes+3*i;
        const int source=int(parameter(base));
        if(!source)continue;
        if(first<0)first=i;
        keys[i]=source*100+int(parameter(base+1));
    }
    if(keys!=liveKeys)
    {
        liveKeys=keys;
        liveRoutes.clear(juce::dontSendNotification);
        const auto& specs=engine.getSpecs();
        for(int i=0;i<origin::slotCount;++i)
            if(keys[i])
                liveRoutes.addItem(specs[origin::routes].choices[keys[i]/100]+txt(" → ")+
                                    specs[origin::routes+1].choices[keys[i]%100],i+1);
        routesFull=false;
    }
    if(first>=0 && !keys[routeIndex])routeIndex=first;
    liveRoutes.setSelectedId(first<0?0:routeIndex+1,juce::dontSendNotification);
    liveRemove.setEnabled(first>=0);
    liveAmount.setEnabled(first>=0);
    if(!liveAmount.isMouseButtonDown())
        liveAmount.setValue(first<0?0:parameter(liveBase()+2),juce::dontSendNotification);
}

void setupLive()
{
    const auto& names=engine.getSpecs()[origin::routes].choices;
    for(int i=1;i<names.size();++i)liveSource.addItem(names[i],i);
    liveSource.setSelectedId(1,juce::dontSendNotification);
    liveRoutes.setTextWhenNothingSelected(txt("Sin rutas"));
    liveRoutes.onChange=[this]{
        if(liveRoutes.getSelectedId()>0)routeIndex=liveRoutes.getSelectedId()-1;
        syncLive();
        repaint();
    };
    liveAmount.setSliderStyle(juce::Slider::LinearHorizontal);
    liveAmount.setRange(-100,100,.1);
    liveAmount.setTextBoxStyle(juce::Slider::TextBoxRight,false,68,24);
    liveAmount.setTextValueSuffix(" %");
    liveAmount.onDragStart=[this]{engine.getUndoManager()->beginNewTransaction("Origin profundidad");};
    liveAmount.onValueChange=[this]{
        if(parameter(liveBase())>0)write(liveBase()+2,float(liveAmount.getValue()));
        repaint(plot);
    };
    liveRemove.onClick=[this]{
        engine.getUndoManager()->beginNewTransaction("Origin quitar ruta");
        write(liveBase(),0);
        syncLive();
        repaint();
    };
    addChildComponent(liveSource);
    addChildComponent(liveRoutes);
    addChildComponent(liveAmount);
    addChildComponent(liveRemove);
}

void layoutLive(juce::Rectangle<int>& area)
{
    liveSource.setVisible(livePage());
    liveRoutes.setVisible(livePage());
    liveAmount.setVisible(livePage());
    liveRemove.setVisible(livePage());
    if(!livePage())return;
    auto row=area.removeFromTop(34).reduced(3,2);
    liveSource.setBounds(row.removeFromLeft(116));
    liveBar=row.removeFromLeft(juce::jlimit(310,440,row.getWidth()*43/100)).reduced(4,0);
    liveRemove.setBounds(row.removeFromRight(66));
    liveRoutes.setBounds(row.removeFromLeft(row.getWidth()/2).reduced(2,0));
    liveAmount.setBounds(row.reduced(3,0));
    syncLive();
}

juce::Rectangle<int> handleArea(int i) const
{
    const int w=liveBar.getWidth()/5;
    return liveBar.withX(liveBar.getX()+i*w).withWidth(w).reduced(2,1);
}

int destinationFor(int i) const
{
    if(page==reactorPage)
    {
        switch(i)
        {
            case 6:return 29;
            case 7:return 28;
            case 9:return 30;
            case 10:return 31;
            default:return -1;
        }
    }
    if(i<18 && i%6==1)return 7+i/6;
    if(i<18 && i%6==4)return 4+i/6;
    switch(i)
    {
        case 22:return 0;
        case 23:return 1;
        case 24:return 12;
        case 34:return 29;
        case 35:return 28;
        case 37:return 25;
        default:return -1;
    }
}

int targetAt(juce::Point<float> pt) const
{
    for(int i=0;i<controls.size();++i)
        if(controls[i]->getBounds().contains(pt.toInt()))return destinationFor(i);
    return -1;
}

bool beginLive(juce::Point<float> pt)
{
    const int sources[]={liveSource.getSelectedId(),1,2,9,13};
    for(int i=0;i<5;++i)
    {
        if(!handleArea(i).contains(pt.toInt()))continue;
        liveDrag=sources[i];
        hoverTarget=-1;
        routesFull=false;
        repaint();
        return true;
    }
    return false;
}

void paintOverChildren(juce::Graphics& g) override
{
    if(!livePage())return;
    const auto copper=juce::Colour(0xffa65224);
    const auto& names=engine.getSpecs()[origin::routes].choices;
    const int sources[]={liveSource.getSelectedId(),1,2,9,13};
    g.setFont(juce::FontOptions(12.f,juce::Font::bold));
    for(int i=0;i<5;++i)
    {
        auto box=handleArea(i);
        g.setColour(liveDrag==sources[i]?copper:graphite);
        g.fillRoundedRectangle(box.toFloat(),5);
        g.setColour(pearl);
        g.drawFittedText(i==0?txt("Arrastra"):names[sources[i]],box.reduced(3),juce::Justification::centred,1);
    }
    if(routesFull)
    {
        g.setColour(graphite);
        g.fillRoundedRectangle(liveBar.toFloat(),5);
        g.setColour(pearl);
        g.drawFittedText(txt("12 rutas ocupadas. Selecciona una y pulsa Quitar."),liveBar,juce::Justification::centred,1);
    }
    for(int i=0;i<controls.size();++i)
    {
        const int dest=destinationFor(i);
        if(dest<0)continue;
        auto* control=controls[i];
        if(liveDrag)
        {
            g.setColour(copper.withAlpha(dest==hoverTarget?1.f:.46f));
            g.drawRoundedRectangle(control->getBounds().toFloat().reduced(1),5,dest==hoverTarget?3.f:1.f);
        }
        int slot=-1;
        for(int j=0;j<origin::slotCount;++j)
            if(liveKeys[j] && liveKeys[j]%100==dest && (slot<0 || j==routeIndex))slot=j;
        if(slot<0)continue;
        const auto dial=control->slider.getBounds().toFloat().translated(float(control->getX()),float(control->getY()));
        const auto centre=dial.getCentre();
        const float radius=std::min(37.f,std::min(dial.getWidth(),dial.getHeight())*.5f-1.f);
        const int source=liveKeys[slot]/100;
        const float amount=parameter(origin::routes+3*slot+2)*.01f;
        const bool bipolar=source<=8 || source==22 || source==27 || source>=29;
        const auto& range=control->param->valueRange;
        const float base=control->param->getCurrentValue();
        auto angle=[&](float depth){
            const float value=dest==0 ? base*std::exp2(4.f*depth) : base+(dest==1?95.f:100.f)*depth;
            return 4.74f*(range.convertTo0to1(std::clamp(value,range.start,range.end))-.5f);
        };
        const float start=angle(bipolar?-amount:0.f), end=angle(amount);
        juce::Path arc;
        arc.addCentredArc(centre.x,centre.y,radius,radius,0,std::min(start,end),std::max(start,end),true);
        g.setColour(slot==routeIndex?copper:juce::Colour(0xff746297));
        g.strokePath(arc,juce::PathStrokeType(2.6f));
        const float now=angle(engine.displayState().originDepth[dest].load(std::memory_order_relaxed));
        auto dot=centre.getPointOnCircumference(radius,now);
        g.fillEllipse(dot.x-3,dot.y-3,6,6);
    }
}
