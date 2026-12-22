juce::Rectangle<float> contactPad() const
{
    auto rect=plot.toFloat().reduced(22,42);
    return rect.removeFromLeft(rect.getWidth()*.48f);
}
void editContact(juce::Point<float> pt)
{
    auto pad=contactPad();
    write(origin::matter+4,std::clamp((pt.x-pad.getX())/pad.getWidth(),0.f,1.f)*100);
    write(origin::matter+5,std::clamp((pad.getBottom()-pt.y)/pad.getHeight(),0.f,1.f)*100);
    repaint(plot);
}
void paintMatter(juce::Graphics& g)
{
    auto pad=contactPad();
    auto r=plot.toFloat().reduced(22,42);
    r.removeFromLeft(pad.getWidth()+32);
    const auto amber=juce::Colour(0xffffc38e);
    const float px=parameter(origin::matter+4)*.01f;
    const float py=parameter(origin::matter+5)*.01f;
    const float x=pad.getX()+pad.getWidth()*px;
    const float y=pad.getBottom()-pad.getHeight()*py;
    g.setColour(pearl);
    g.drawText(txt("CONTACTO   /   DUREZA"),int(pad.getX()),plot.getY()+9,int(pad.getWidth()),22,juce::Justification::centredLeft);
    g.drawText(txt("RESONANCIAS   /   ENERGÍA POR MODO"),int(r.getX()),plot.getY()+9,int(r.getWidth()),22,juce::Justification::centredLeft);
    g.setColour(pearl.withAlpha(.06f));
    g.fillRoundedRectangle(pad,6);
    for(int i=1;i<8;++i)
    {
        g.drawVerticalLine(int(pad.getX()+i*pad.getWidth()/8),pad.getY(),pad.getBottom());
        g.drawHorizontalLine(int(pad.getY()+i*pad.getHeight()/8),pad.getX(),pad.getRight());
    }
    const int type=std::clamp(int(parameter(origin::matter+1)),0,3);
    auto& meter=engine.displayState();
    const float step=r.getWidth()/origin::modes;
    for(int i=0;i<origin::modes;++i)
    {
        const float energy=meter.modalPower[i].load(std::memory_order_relaxed);
        const float h=std::clamp(1.f+std::log10(energy+1.e-8f)/6.f,0.f,1.f);
        auto slot=juce::Rectangle<float>(r.getX()+i*step,r.getY(),step,r.getHeight()).reduced(3,0);
        g.setColour(pearl.withAlpha(.08f));
        g.fillRoundedRectangle(slot,3);
        g.setColour(i==0?amber:pearl);
        const double ratio=origin::ratios[type][i]*std::sqrt(1.+.000016*parameter(origin::matter+10)*i*(i+2));
        g.drawFittedText(juce::String(ratio,2),juce::Rectangle<int>(int(slot.getX()),int(r.getBottom()+5),int(step)-4,20),juce::Justification::centred,1);
        if(h>0)g.fillRoundedRectangle(slot.removeFromBottom(slot.getHeight()*h),3);
    }
    g.setColour(amber.withAlpha(.6f));
    g.drawVerticalLine(int(x),pad.getY(),pad.getBottom());
    g.drawHorizontalLine(int(y),pad.getX(),pad.getRight());
    g.setColour(amber);g.drawEllipse(x-10,y-10,20,20,1.5f);
    g.setColour(pearl);g.fillEllipse(x-4,y-4,8,8);
    const auto caption=parameter(origin::matter)>0?
        txt("Contacto ")+juce::String(px*100,0)+" %     /     "+txt("Dureza ")+juce::String(py*100,0)+" %":
        txt("Sube Materia y toca una nota");
    g.drawText(caption,int(pad.getX()),int(pad.getBottom()+5),int(pad.getWidth()),20,juce::Justification::centredLeft);
}
