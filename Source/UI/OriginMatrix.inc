juce::Rectangle<float> reactorGrid() const
{
    auto area=plot.toFloat().reduced(18,16);
    area.removeFromTop(36);
    return area.removeFromLeft(area.getWidth()*.48f);
}
juce::Rectangle<float> reactorCell(int row,int column) const
{
    auto area=reactorGrid();
    const float w=area.getWidth()/9,h=area.getHeight()/9;
    return juce::Rectangle<float>(area.getX()+(column+1)*w,area.getY()+(row+1)*h,w,h).reduced(1.5f);
}
juce::Rectangle<int> reactorSide() const
{
    auto r=plot.reduced(18,16);
    r.removeFromLeft(int(r.getWidth()*.48f)+16);
    return r;
}
void layoutReactor()
{
    auto r=reactorSide();
    r.removeFromTop(42);
    const int h=std::min(112,(r.getHeight()-94)/4);
    for(int row=0;row<4;++row)
    {
        if(row==2)r.removeFromTop(36);
        placeKnobs(r.removeFromTop(h),row*3,3);
    }
}
void paintReactor(juce::Graphics& g)
{
    const auto warm=juce::Colour(0xffffc38e);
    g.setColour(graphite);
    g.fillRoundedRectangle(plot.toFloat(),9);
    g.setColour(pearl);
    g.setFont(juce::FontOptions(14.f,juce::Font::bold));
    auto left=reactorGrid();
    g.drawText(txt("FUENTE  →  columna      DESTINO  →  fila"),int(left.getX()),plot.getY()+12,int(left.getWidth()),26,juce::Justification::centredLeft);
    for(int i=0;i<8;++i)
    {
        g.setColour(i==opIndex?warm:pearl);
        g.drawText(juce::String(i+1),reactorCell(-1,i).toNearestInt(),juce::Justification::centred);
        g.drawText(juce::String(i+1),reactorCell(i,-1).toNearestInt(),juce::Justification::centred);
        for(int j=0;j<8;++j)
        {
            auto r=reactorCell(i,j);
            const float amount=parameter(origin::links+8*i+j);
            const float power=std::abs(amount)*.01f;
            g.setColour((amount<0?pearl:warm).withAlpha(.06f+power*.82f));
            g.fillRoundedRectangle(r,4);
            if(i==j || i==opIndex)
            {
                g.setColour(i==opIndex?warm.withAlpha(.7f):pearl.withAlpha(.24f));
                g.drawRoundedRectangle(r.reduced(.5f),4,1);
            }
            g.setColour(power>.65f?graphite:pearl);
            if(amount!=0)g.drawText(juce::String(amount,0),r.toNearestInt(),juce::Justification::centred);
            else g.fillEllipse(r.getCentreX()-1,r.getCentreY()-1,2,2);
        }
    }
    auto right=reactorSide();
    const int h=std::min(112,(right.getHeight()-136)/4);
    g.setColour(pearl);g.fillRoundedRectangle(right.toFloat(),7);
    g.setColour(graphite);
    right.reduce(10,0);
    g.drawText(txt("OPERADOR  ")+juce::String(opIndex+1),right.removeFromTop(42),juce::Justification::centredLeft);
    right.removeFromTop(2*h);
    g.drawText(txt("REACTOR    /    MEZCLA"),right.removeFromTop(36),juce::Justification::centredLeft);
    right.removeFromTop(2*h);
    g.setFont(juce::FontOptions(12.f));
    g.drawFittedText(txt("Elige una fila. Arrastra una celda en vertical para modular. Doble clic para borrar. La diagonal controla el retorno. Caída 0 sostiene el nivel."),
                     right.reduced(3),juce::Justification::centredLeft,3);
}
void startLink(const juce::MouseEvent& e)
{
    linkIndex=-1;
    for(int i=0;i<8;++i)
    {
        if(reactorCell(i,-1).contains(e.position) || reactorCell(-1,i).contains(e.position))
        {
            opIndex=i;refresh();return;
        }
        for(int j=0;j<8;++j)
        {
            if(!reactorCell(i,j).contains(e.position))continue;
            opIndex=i;
            linkIndex=origin::links+8*i+j;
            linkStart=parameter(linkIndex);
            engine.getUndoManager()->beginNewTransaction("Origin Reactor");
            if(e.getNumberOfClicks()>1){write(linkIndex,0);linkIndex=-1;}
            refresh();return;
        }
    }
}
