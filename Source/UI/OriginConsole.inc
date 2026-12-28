juce::ComboBox sections, sounds;
juce::Label brand;
int opIndex=0, linkIndex=-1, quickDrag=-1;
float linkStart=0;
static constexpr int consolePage=17, reactorPage=18;
void setupConsole(juce::ComboBox& bank)
{
    brand.setText(engine.getName(),juce::dontSendNotification);
    brand.setFont(juce::FontOptions(18.f,juce::Font::bold));
    brand.setColour(juce::Label::textColourId,Colours::text);
    addAndMakeVisible(brand);
    for(int i=0;i<bank.getNumItems();++i)sounds.addItem(bank.getItemText(i),bank.getItemId(i));
    sounds.setTextWhenNothingSelected(txt("Presets"));
    sounds.onChange=[this,&bank]{
        if(sounds.getSelectedId()>0)
        {
            bank.setSelectedId(sounds.getSelectedId(),juce::sendNotificationSync);
            for(auto* c:controls)c->sync(true);
            repaint();
        }
    };

    for(int i=0;i<tabs.size();++i)
    {
        tabs[i]->setVisible(false);
        if(i!=browserPage)sections.addItem(tabs[i]->getButtonText(),i+1);
    }
    sections.setTextWhenNothingSelected(txt("More Modules"));
    sections.onChange=[this]{
        if(sections.getSelectedId()>0){page=sections.getSelectedId()-1;refresh();}
    };
    addAndMakeVisible(sections);
}
void layoutNavigation(juce::Rectangle<int> row)
{
    brand.setBounds(row.removeFromLeft(80));
    browseSounds.setBounds(row.removeFromLeft(106).reduced(2,1));
    compareA.setBounds(row.removeFromLeft(34).reduced(2,1));
    compareB.setBounds(row.removeFromLeft(34).reduced(2,1));
    sections.setBounds(row.removeFromRight(138).reduced(3,1));
    const int width=row.getWidth()/7;
    for(int i:{consolePage,reactorPage,bodyPage,16,12,7,10})
    {
        tabs[i]->setBounds(row.removeFromLeft(width).reduced(2,1));
        tabs[i]->setVisible(true);
    }
}
void addQuick(int index,const juce::String& name)
{
    const auto& spec=engine.getSpecs()[size_t(index)];
    auto* control=controls.add(new ParamControl(audio,&engine.getParam(index),name,&spec));
    addAndMakeVisible(control);
    inkOnPearl(*control);
}
void populateConsole()
{
    for(int o=0;o<3;++o)
    {
        const int base=6+o*6;
        addQuick(base,"");
        addQuick(base+1,"Level");
        addQuick(base+2,"Pitch");
        addQuick(base+3,"Fine");
        addQuick(base+4,"Shape");
        addQuick(base+5,"Pan");
    }
    addRange(30,4);
    addRange(24,3);
    addQuick(34,"Env");
    addQuick(36,"Cycle");
    addQuick(37,"Cutoff");
    addQuick(38,"FM");
    addQuick(39,"Vocal");
    addRange(origin::macros,4);
    addQuick(origin::reactor,"Reactor");
    addQuick(origin::reactor+1,"Index");
    addQuick(origin::organism,"Organism");
    addQuick(origin::matter,"Matter");
    addQuick(0,"Sub");
    addQuick(3,"Space");
    addQuick(5,"Output");
}
juce::Rectangle<int> moduleBox(int index) const
{
    const int h=plot.getHeight();
    const int strip=std::clamp(h/5,102,144);
    const int upper=(h-strip)*53/100;
    if(index==6)return plot.withTrimmedTop(h-strip).reduced(3);
    const int w=plot.getWidth()/3;
    return juce::Rectangle<int>(plot.getX()+(index%3)*w,plot.getY()+(index<3?0:upper),
        w,index<3?upper:h-strip-upper).reduced(3);
}
int knobHeight() const {return std::clamp(plot.getHeight()/7,68,108);}
juce::Rectangle<float> moduleScreen(int index) const
{
    auto r=moduleBox(index).reduced(8,4);
    r.removeFromTop(38);
    r.removeFromBottom(knobHeight()+4);
    return r.toFloat();
}
void placeKnobs(juce::Rectangle<int> row,int first,int count)
{
    const int w=row.getWidth()/count;
    for(int i=0;i<count;++i)
        controls[first+i]->setBounds(row.removeFromLeft(w).reduced(2,0));
}
void layoutConsole()
{
    for(int i=0;i<6;++i)
    {
        auto r=moduleBox(i).reduced(7,4);
        if(i<3)
            controls[6*i]->setBounds(r.getRight()-134,r.getY()-10,134,56);
        placeKnobs(r.removeFromBottom(knobHeight()),i<3?6*i+1:18+(i-3)*4,i<3?5:4);
    }
    placeKnobs(moduleBox(6).reduced(8,4).withTrimmedTop(23),30,11);
}
void paintConsole(juce::Graphics& g)
{
    const char* names[]={"OSC A","OSC B","OSC C","AMPLITUDE","FILTER A","MAIN LFO","MACROS     /     ENGINES     /     OUTPUT"};
    auto& meter=engine.displayState();
    const auto pos=(meter.scopePos.load(std::memory_order_acquire)+3u)>>2;
    for(int i=0;i<7;++i)
    {
        auto box=moduleBox(i);
        g.setColour(pearl);
        g.fillRoundedRectangle(box.toFloat(),8);
        g.setColour(graphite.withAlpha(.2f));
        g.drawRoundedRectangle(box.toFloat().reduced(.6f),8,1);
        g.setColour(graphite);
        g.setFont(juce::FontOptions(13.f,juce::Font::bold));
        g.drawText(txt(names[i]),box.getX()+13,box.getY()+3,box.getWidth()-26,i==6?21:34,juce::Justification::centredLeft);
        if(i==6)continue;
        auto area=moduleScreen(i);
        g.fillRoundedRectangle(area,5);
        area=area.reduced(7,6);
        g.setColour(pearl.withAlpha(.12f));
        for(int j=1;j<8;++j)
            g.drawVerticalLine(int(area.getX()+j*area.getWidth()/8),area.getY(),area.getBottom());
        g.drawHorizontalLine(int(area.getCentreY()),area.getX(),area.getRight());
        juce::Path curve;
        auto pointAt=[&](float x,float y){
            return juce::Point<float>(area.getX()+x*area.getWidth(),area.getBottom()-y*area.getHeight());
        };
        if(i==3)
        {
            const float a=std::sqrt(parameter(30)),d=std::sqrt(parameter(31)),r=std::sqrt(parameter(33));
            const float total=a+d+r+28;
            const float sustain=parameter(32)*.01f;
            curve.startNewSubPath(pointAt(0,0));
            curve.lineTo(pointAt(a/total,1));
            curve.lineTo(pointAt((a+d)/total,sustain));
            curve.lineTo(pointAt(1-r/total,sustain));
            curve.lineTo(pointAt(1,0));
        }
        else if(i==4)
        {
            const float x=float(std::log(parameter(24)/40.)/std::log(400.));
            const float y=parameter(25)/95.f;
            const auto pt=pointAt(x,y);
            g.setColour(juce::Colour(0xffffc38e));
            g.drawVerticalLine(int(pt.x),area.getY(),area.getBottom());
            g.drawHorizontalLine(int(pt.y),area.getX(),area.getRight());
            g.fillEllipse(pt.x-5,pt.y-5,10,10);
            g.setColour(pearl);
            g.setFont(juce::FontOptions(11.f));
            g.drawText(txt("Cutoff  /  Resonance"),area.toNearestInt().reduced(4),juce::Justification::topLeft);
            continue;
        }
        else for(int j=0;j<256;++j)
        {
            const float t=j/255.f;
            const float v=i<3?meter.oscTrace[i][(pos+j)&255u].load(std::memory_order_relaxed)
                             :std::sin(6.2831853f*t)*parameter(37)*.01f;
            const auto p=pointAt(t,.5f+.47f*std::clamp(v,-1.f,1.f));
            if(j==0)curve.startNewSubPath(p);else curve.lineTo(p);
        }
        g.setColour(i<3?pearl:juce::Colour(0xffffc38e));
        g.strokePath(curve,juce::PathStrokeType(1.7f));
        if(i<3)
        {
            const auto pt=pointAt(parameter(10+6*i)*.01f,parameter(7+6*i)*.01f);
            g.setColour(juce::Colour(0xffffc38e).withAlpha(.38f));
            g.drawVerticalLine(int(pt.x),area.getY(),area.getBottom());
            g.drawHorizontalLine(int(pt.y),area.getX(),area.getRight());
            g.setColour(juce::Colour(0xffffc38e));
            g.fillEllipse(pt.x-4,pt.y-4,8,8);
            g.setColour(pearl);
            g.setFont(juce::FontOptions(11.f));
            g.drawText(txt("Shape  /  Level"),area.toNearestInt().reduced(4),juce::Justification::topLeft);
        }
    }
}
void moveConsole(juce::Point<float> pt,bool start)
{
    if(start)
    {
        quickDrag=-1;
        for(int i=0;i<6;++i)if(moduleScreen(i).contains(pt))quickDrag=i;
        if(quickDrag>=0)engine.getUndoManager()->beginNewTransaction("Origin panel");
    }
    if(quickDrag<0)return;
    const auto r=moduleScreen(quickDrag).reduced(7,6);
    const float x=std::clamp((pt.x-r.getX())/r.getWidth(),0.f,1.f);
    const float y=std::clamp((r.getBottom()-pt.y)/r.getHeight(),0.f,1.f);
    if(quickDrag<3){write(10+6*quickDrag,100*x);write(7+6*quickDrag,100*y);}
    if(quickDrag==3){write(30,1+3999*x*x);write(32,100*y);}
    if(quickDrag==4){write(24,40*std::pow(400.f,x));write(25,95*y);}
    if(quickDrag==5){write(36,.125f*std::pow(128.f,x));write(37,200*y-100);}
    repaint(plot);
}
