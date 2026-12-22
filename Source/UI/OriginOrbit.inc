std::array<juce::Point<float>,180> orbit {};
int orbitHead=0;
float orbitY=0;
void sampleOrbit()
{
    auto& axes=engine.displayState().organismXYZ;
    orbit[orbitHead]={axes[0].load(std::memory_order_relaxed),axes[2].load(std::memory_order_relaxed)};
    orbitY=axes[1].load(std::memory_order_relaxed);
    orbitHead=(orbitHead+1)%int(orbit.size());
}
void moveOrbit(juce::Point<float> pt)
{
    auto area=plot.toFloat().reduced(18,34);
    const float speed=std::clamp((pt.x-area.getX())/area.getWidth(),0.f,1.f);
    write(origin::organism+1,.05f*std::pow(160.f,speed));
    write(origin::organism,100.f*std::clamp((area.getBottom()-pt.y)/area.getHeight(),0.f,1.f));
    repaint(plot);
}
void paintOrbit(juce::Graphics& g)
{
    auto area=plot.toFloat().reduced(18,34);
    const auto warm=juce::Colour(0xffffc38e);
    g.setColour(pearl.withAlpha(.12f));
    for(int i=1;i<8;++i)
    {
        g.drawVerticalLine(int(area.getX()+area.getWidth()*i/8),area.getY(),area.getBottom());
        g.drawHorizontalLine(int(area.getY()+area.getHeight()*i/8),area.getX(),area.getRight());
    }
    auto project=[&](juce::Point<float> p)
    {
        return juce::Point<float>(area.getCentreX()+p.x*area.getWidth()*.48f,
                                  area.getCentreY()-p.y*area.getHeight()*.48f);
    };
    auto last=project(orbit[orbitHead]);
    for(int i=1;i<int(orbit.size());++i)
    {
        auto next=project(orbit[(orbitHead+i)%orbit.size()]);
        g.setColour(pearl.withAlpha(.9f*i/float(orbit.size())));
        g.drawLine(last.x,last.y,next.x,next.y,1.9f);
        last=next;
    }
    const float radius=8+orbitY*4;
    g.setColour(warm);g.drawEllipse(last.x-radius,last.y-radius,radius*2,radius*2,1.6f);
    g.setColour(pearl);g.fillEllipse(last.x-3,last.y-3,6,6);
    auto label=plot.reduced(18,5);
    const auto x=orbit[(orbitHead+orbit.size()-1)%orbit.size()].x;
    g.drawText(txt("X / Deriva   ")+juce::String(x*parameter(origin::organism+6),2)+
        txt(" ct        Y / Radio        Z / Corte    ")+juce::String(.03*parameter(origin::organism+7)*
        orbit[(orbitHead+orbit.size()-1)%orbit.size()].y,2)+txt(" oct"),label.removeFromTop(24),juce::Justification::centredLeft);
    g.drawText(txt("Arrastra en horizontal para la velocidad y en vertical para la intensidad"),
               label.removeFromBottom(24),juce::Justification::centredLeft);
}
