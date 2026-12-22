int dragSource=0, routeIndex=0;
juce::Point<float> cableEnd;
juce::String routeMessage;
juce::Rectangle<float> port(bool source,int index) const
{
    auto bounds=plot.toFloat().reduced(12,40);
    const int rows=8;
    const int column=index/rows;
    const int row=index%rows;
    const float w=bounds.getWidth()*.10f;
    const float h=bounds.getHeight()/rows;
    const float start=source?bounds.getX():bounds.getRight()-4*w;
    return juce::Rectangle<float>(start+column*w,bounds.getY()+row*h,w,h).reduced(2,4);
}
void drawPatch(juce::Graphics& g)
{
    const auto& sources=engine.getSpecs()[origin::routes].choices;
    const auto& targets=engine.getSpecs()[origin::routes+1].choices;
    auto cable=[&](juce::Point<float> from,juce::Point<float> to,bool selected)
    {
        juce::Path path;
        path.startNewSubPath(from.x,from.y);
        float centre=plot.getCentreX();
        path.cubicTo(centre,from.y,centre,to.y,to.x,to.y);
        g.setColour(selected?juce::Colour(0xffffc38e):pearl.withAlpha(.42f));
        g.strokePath(path,juce::PathStrokeType(selected?2.5f:1.2f));
    };
    for(int i=0;i<origin::slotCount;++i)
    {
        int start=origin::routes+i*3;
        int from=int(parameter(start)), to=int(parameter(start+1));
        if(from)cable(port(true,from-1).getCentre(),port(false,to).getCentre(),i==routeIndex);
    }
    const int active=origin::routes+routeIndex*3;
    auto drawPort=[&](bool source,int i,const juce::String& name,bool selected)
    {
        auto box=port(source,i);
        g.setColour(selected?juce::Colour(0xffedb78b):juce::Colour(0xff465357));
        g.fillRoundedRectangle(box,6);
        g.setColour(selected?graphite:pearl);
        g.drawFittedText(name,box.toNearestInt().reduced(2),juce::Justification::centred,1);
    };
    for(int i=1;i<sources.size();++i)
        drawPort(true,i-1,sources[i],i==(dragSource?dragSource:int(parameter(active))));
    for(int i=0;i<targets.size();++i)
        drawPort(false,i,targets[i],dragSource?port(false,i).contains(cableEnd):
            parameter(active)>0 && int(parameter(active+1))==i);
    if(dragSource) cable(port(true,dragSource-1).getCentre(),cableEnd,true);
    g.setColour(pearl);
    auto label=plot.reduced(16,6);
    g.drawText(txt("Arrastra una fuente hacia un destino"),label.removeFromTop(24),juce::Justification::centredLeft);
    g.drawText(routeMessage,label.removeFromBottom(24),juce::Justification::centredLeft);
}
void connectRoute(int from,int to)
{
    int slot=-1;
    for(int i=0;i<origin::slotCount;++i)
    {
        const int base=origin::routes+i*3;
        if(int(parameter(base))==from && int(parameter(base+1))==to)
        {
            routeIndex=i;
            routeMessage=txt("Ruta existente seleccionada");
            refresh();
            return;
        }
        if(slot<0 && parameter(base)==0)slot=i;
    }
    if(slot<0)
    {
        routesFull=true;
        routeMessage=txt("12 rutas ocupadas. Libera una fuente en Rutas.");
        return;
    }
    routeIndex=slot;
    const int base=origin::routes+slot*3;
    engine.getUndoManager()->beginNewTransaction("Origin conectar");
    write(base+1,float(to));
    write(base+2,25);
    write(base,float(from));
    routeMessage=txt("Ruta ")+juce::String(slot+1)+txt(" creada. Ajusta la profundidad debajo.");
    refresh();
}
