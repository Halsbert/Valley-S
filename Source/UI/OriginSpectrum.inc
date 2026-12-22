// The two endpoint spectra are shared by all three oscillators. Each scans independently.
juce::TextButton bankA {"Perfil A"}, bankB {"Perfil B"}, extract {"Analizar"}, clearPartials {"Vaciar"};
juce::ComboBox spectralOsc;
juce::Slider sampleTime;
juce::Label spectralHint;
int spectralBank=0, spectralDrag=-1;
int oscillatorIndex() const { return 6+6*std::max(0,spectralOsc.getSelectedItemIndex()); }
int harmonicIndex(int h) const { return origin::spectrum+spectralBank*origin::harmonics+h; }
float parameter(int i) const { return engine.getParam(i).getCurrentValue(); }

void setupSpectrum()
{
    for(auto* b:{&bankA,&bankB,&extract,&clearPartials}) addChildComponent(b);
    for(auto* b:{&bankA,&bankB})
    {
        b->setClickingTogglesState(true);
        b->setRadioGroupId(201);
    }
    bankA.setToggleState(true,juce::dontSendNotification);
    bankA.onClick=[this]{spectralBank=0;repaint();};
    bankB.onClick=[this]{spectralBank=1;repaint();};
    spectralOsc.addItemList(juce::StringArray{"OSC A","OSC B","OSC C"},1);
    spectralOsc.setSelectedId(1,juce::dontSendNotification);
    spectralOsc.onChange=[this]{if(page==11) refresh();};
    addChildComponent(spectralOsc);
    sampleTime.setRange(0,100,.1);
    sampleTime.setSliderStyle(juce::Slider::LinearHorizontal);
    sampleTime.setTextBoxStyle(juce::Slider::TextBoxRight,false,64,24);
    sampleTime.setTextValueSuffix(" %");
    sampleTime.setTooltip(txt("Posición en la muestra importada con Audio"));
    addChildComponent(sampleTime);
    spectralHint.setColour(juce::Label::textColourId,Colours::text);
    spectralHint.setText(txt("Arrastra la onda o dibuja los parciales"),juce::dontSendNotification);
    addChildComponent(spectralHint);
    clearPartials.onClick=[this]
    {
        engine.getUndoManager()->beginNewTransaction("Origin espectro");
        for(int h=0;h<origin::harmonics;++h) write(harmonicIndex(h),0);
    };
    extract.onClick=[this]
    {
        float values[origin::harmonics] {};
        double rootHz=440*std::exp2((parameter(44)-69.)/12.);
        if(!engine.originSpectrum(values,rootHz,sampleTime.getValue()*.01))
        {
            spectralHint.setText(txt("Carga audio y ajusta Raíz MIDI"),juce::dontSendNotification);
            return;
        }
        engine.getUndoManager()->beginNewTransaction("Origin analizar");
        for(int h=0;h<origin::harmonics;++h)write(harmonicIndex(h),std::min(100.f,values[h]));
        write(oscillatorIndex(),7);
        spectralHint.setText(txt("Perfil extraído a ")+juce::String(rootHz,1)+" Hz",juce::dontSendNotification);
    };
}
void layoutSpectrum(juce::Rectangle<int>& area)
{
    auto row=area.removeFromTop(32);
    for(juce::Component* c:std::array<juce::Component*,5>{&spectralOsc,&bankA,&bankB,&clearPartials,&extract})
        c->setBounds(row.removeFromLeft(85).reduced(2,0));
    sampleTime.setBounds(row.removeFromLeft(155));
    spectralHint.setBounds(row);
    area.removeFromTop(6);
}
juce::Rectangle<float> partialArea() const
{
    auto a=plot.toFloat().reduced(16,12);
    return a.removeFromBottom(a.getHeight()*.32f).withTrimmedBottom(18);
}
void paintSpectrum(juce::Graphics& g)
{
    constexpr int count=origin::harmonics;
    auto bars=partialArea();
    auto surface=plot.toFloat().reduced(16,10);
    surface.setBottom(bars.getY()-16);
    const int osc=oscillatorIndex();
    const bool running=engine.displayState().peak.load()>.00001f && int(parameter(osc))==7;
    const float position=running?engine.displayState().spectralPosition[(osc-6)/6].load():parameter(osc+4)*.01f;
    const auto copper=juce::Colour(0xffedb78b);
    const float width=bars.getWidth()/count;
    float wave[2][193] {};
    for(int frame=0;frame<2;++frame)
    {
        float power=0;
        for(int h=0;h<count;++h)
        {
            const float coefficient=parameter(origin::spectrum+count*frame+h)*.01f;
            power+=coefficient*coefficient;
            for(int i=0;i<=192;++i)
                wave[frame][i]+=coefficient*std::sin(juce::MathConstants<float>::twoPi*(h+1)*i/192.f);
            const float x=bars.getX()+width*h;
            const float height=std::max(1.f,bars.getHeight()*coefficient);
            const bool active=frame==spectralBank;
            g.setColour(active?copper:pearl.withAlpha(.46f));
            const float dx=active?.08f:.77f;
            g.fillRoundedRectangle(x+width*dx,bars.getBottom()-height,width*(active?.63f:.15f),height,1.f);
            if(frame==1)
            {
                g.setColour(pearl.withAlpha(.8f));
                g.drawText(juce::String(h+1),int(x),int(bars.getBottom()),int(width),19,juce::Justification::centred);
            }
        }
        float scale=.93f/std::sqrt(std::max(1.f,power));
        for(auto& v:wave[frame])v*=scale;
    }
    float peak=1;
    for(auto& row:wave)for(auto x:row)peak=std::max(peak,std::abs(x));
    auto trace=[&](float t,bool active)
    {
        juce::Path path;
        for(int i=0;i<=192;++i)
        {
            float x=surface.getX()+surface.getWidth()*(.04f+.13f*t+.78f*i/192.f);
            float y=surface.getY()+surface.getHeight()*(.77f-.54f*t-.195f*(wave[0][i]+t*(wave[1][i]-wave[0][i]))/peak);
            if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);
        }
        g.setColour(active?pearl:copper.withAlpha(.20f+.26f*(1-t)));
        g.strokePath(path,juce::PathStrokeType(active?2.6f:1.f));
    };
    for(int j=24;j>=0;--j)trace(j/24.f,false);
    trace(position,true);
    g.setColour(pearl);
    g.drawText(int(parameter(osc))==7?txt("Forma ")+juce::String(position*100,1)+" %":txt("Editar activa Espectral"),
               surface.toNearestInt(),juce::Justification::topLeft);
}
void editSpectrum(juce::Point<float> pt)
{
    auto bars=partialArea();
    if(spectralDrag==1)
    {
        const auto top=plot.toFloat().getY()+10;
        write(oscillatorIndex()+4,juce::jlimit(0.f,100.f,100*(.77f-(pt.y-top)/(bars.getY()-16-top))/.54f));
    }
    else if(spectralDrag==2)
    {
        const int node=juce::jlimit(0,origin::harmonics-1,int((pt.x-bars.getX())*origin::harmonics/bars.getWidth()));
        float v=juce::jlimit(0.f,100.f,100*(bars.getBottom()-pt.y)/bars.getHeight());
        if(lastNode>=0 && lastNode!=node)
            for(int j=std::min(node,lastNode)+1;j<std::max(node,lastNode);++j)
                write(harmonicIndex(j),lastValue+(v-lastValue)*(j-lastNode)/(node-lastNode));
        write(harmonicIndex(node),v);
        lastNode=node;
        lastValue=v;
    }
    repaint(plot);
}
