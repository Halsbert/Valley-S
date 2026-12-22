static constexpr int bodyPage=19;
int splitIndex=-1;
float meterHold[3] {};

juce::Rectangle<int> bodyBox(int group) const
{
    const int width=plot.getWidth()/4;
    return juce::Rectangle<int>(plot.getX()+group*width,plot.getBottom()+10,width,
                                getHeight()-plot.getBottom()-26).reduced(3,0);
}
void layoutBody(juce::Rectangle<int> area)
{
    const int h=std::clamp(area.getHeight()/3,148,192);
    plot=area.withTrimmedBottom(h+10);
    for(int i=0;i<4;++i)
        placeKnobs(bodyBox(i).reduced(4,6).withTrimmedTop(32),i*3,3);
}
juce::Rectangle<float> bodyGraph() const
{
    return plot.toFloat().reduced(26,42);
}
float splitX(int i) const
{
    const auto r=bodyGraph();
    return r.getX()+r.getWidth()*std::log10(parameter(origin::body+i)/20.f)/3.f;
}
void moveSplit(juce::Point<float> pt,bool start)
{
    if(start)
    {
        splitIndex=-1;
        if(!plot.contains(pt.toInt()))return;
        for(int i:{0,6})
            if(std::abs(pt.x-splitX(i))<22)splitIndex=i;
        if(splitIndex>=0)engine.getUndoManager()->beginNewTransaction("Origin cruce");
    }
    if(splitIndex<0)return;
    const auto r=bodyGraph();
    const float hz=20.f*std::pow(1000.f,std::clamp((pt.x-r.getX())/r.getWidth(),0.f,1.f));
    write(origin::body+splitIndex,splitIndex==0?std::clamp(hz,55.f,320.f):std::clamp(hz,700.f,12000.f));
    repaint();
}
void paintBody(juce::Graphics& g)
{
    const char* names[]={"GRAVES","MEDIOS","AGUDOS","MEZCLA"};
    const juce::Colour colours[]={juce::Colour(0xffffc38e),juce::Colour(0xffd5bfea),juce::Colour(0xffe6e2d6)};
    g.setColour(graphite);
    g.fillRoundedRectangle(plot.toFloat(),9);
    const auto r=bodyGraph();
    const float x[]={r.getX(),splitX(0),splitX(6),r.getRight()};
    g.setFont(juce::FontOptions(13.f,juce::Font::bold));
    for(int i=0;i<4;++i)
    {
        auto box=bodyBox(i);
        g.setColour(pearl);
        g.fillRoundedRectangle(box.toFloat(),8);
        g.setColour(graphite.withAlpha(.25f));
        g.drawRoundedRectangle(box.toFloat().reduced(.6f),8,1);
        g.setColour(graphite);
        g.drawText(txt(names[i]),box.reduced(12,4).removeFromTop(28),juce::Justification::centredLeft);
        if(i==3)break;
        const float peak=engine.displayState().bodyPeak[i].load(std::memory_order_relaxed);
        meterHold[i]=std::max(peak,meterHold[i]*.90f);
        const float db=juce::Decibels::gainToDecibels(meterHold[i],-60.f);
        auto band=r.withX(x[i]).withWidth(x[i+1]-x[i]).reduced(3,0);
        g.setColour(colours[i].withAlpha(.07f));
        g.fillRect(band);
        const float h=band.getHeight()*std::clamp((60+db)/66.f,0.f,1.f);
        g.setColour(colours[i].withAlpha(.32f));
        g.fillRect(band.withTrimmedTop(band.getHeight()-h));
        g.setColour(colours[i]);
        g.drawHorizontalLine(int(band.getBottom()-h),band.getX(),band.getRight());
        g.drawFittedText(txt(names[i]),band.toNearestInt().reduced(3).removeFromTop(28),juce::Justification::centred,1);
        g.drawFittedText(db<=-60?txt("—"):juce::String(db,1)+" dB",band.toNearestInt(),juce::Justification::centred,1);
    }
    g.setColour(pearl);
    auto top=plot.reduced(24,5).removeFromTop(28);
    g.drawText(txt("PICOS POR BANDA"),top,juce::Justification::centredLeft);
    g.drawText(parameter(origin::body+10)>0?txt("ESCUCHA AISLADA"):
               parameter(origin::body+9)==0?txt("MEZCLA AL 0 %"):txt("SUB LIMPIO"),top,juce::Justification::centredRight);
    for(int i:{0,6})
    {
        const float pos=splitX(i);
        g.drawVerticalLine(int(pos),r.getY(),r.getBottom());
        g.fillRoundedRectangle(pos-4,r.getCentreY()-14,8,28,4);
        g.drawText(juce::String(parameter(origin::body+i),0)+" Hz",int(pos)-50,int(r.getBottom()+4),100,29,juce::Justification::centred);
    }
}