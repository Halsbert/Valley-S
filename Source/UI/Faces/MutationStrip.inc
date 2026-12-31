// Embedded in the existing face. All edits, including snapshots and XY, use
// the same automation/undo gestures as the five original controls.
class MutationStrip final : public juce::Component
{
    using Patch = mutation::Patch;
    using Box = juce::Rectangle<int>;
    std::array<std::unique_ptr<Link>,mutation::count> links;
    const Look& ink;
    int page=0, held=-1, branch=-1;
    float start=0, x=.5f, y=.5f;
    std::vector<Patch> history;
    std::array<Patch,4> corners;
    Patch parent {};
    juce::File file;
    juce::String status="Capture last 30 s";
    static constexpr int axes[5]={0,2,1,19,18};
    static constexpr int controls[2][12]={{5,0,1,2,14,18,19,20,3,4,17,21},{6,7,8,9,10,11,12,13,15,16,17,21}};
    static constexpr int bar=27;
    Box cell (int j,int cols,int rows) const
    {
        const int col=j%cols,r=j/cols,w=getWidth(),h=getHeight()-bar;
        return Box (w*col/cols,bar+h*r/rows,w*(col+1)/cols-w*col/cols,h*(r+1)/rows-h*r/rows);
    }
    Box pad() const { return getLocalBounds().withTrimmedTop (bar).withTrimmedLeft (getWidth()/4).withTrimmedRight (getWidth()/4).reduced (5); }
    Patch snapshot() const
    {
        Patch p {};
        for (int i=0;i<mutation::count;++i) p[i]=links[i]->value();
        return p;
    }
    void apply (const Patch& p)
    {
        bool first=true;
        for (int j=0;j<mutation::count;++j)
            if (links[j]->value()!=p[j])
            {
                links[j]->begin (first); links[j]->move (p[j]); links[j]->end(); first=false;
            }
        repaint();
    }
    void remember()
    {
        if (history.size()>=32) history.erase (history.begin());
        history.push_back (snapshot());
    }
    Patch variation (Patch p,int child) const
    {
        const int s=(int (p[15])*113+child*313+71)%65535+1;
        p[15]=float (s);
        if (!p[5]) p[5]=1;
        const float span=child==0 ? .43f : .19f;
        for (int k=0;k<5;++k)
            if (!(int (p[22])&(1<<k)))
            {
                const int j=axes[k];
                const auto& spec=links[j]->spec();
                const float delta=mutation::randomBipolar (uint32_t (s+k*971))*span;
                p[j]=std::clamp (j==2 ? p[j]*std::exp2 (delta*4) : p[j]+delta*(spec.max-spec.min),
                                 spec.min,std::min (spec.max,j==1 ? 65.f : spec.max));
            }
        return p;
    }
    void capture()
    {
        auto* recorder=dynamic_cast<mutation::Capture*> (links[0]->effect);
        std::vector<float> l,r;
        const int hz=recorder ? recorder->readCapture (l,r) : 0;
        file=juce::File();
        status="Play audio first";
        if (!hz) return;
        auto dir=juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Valley S/Mutation");
        status="Cannot save WAV";
        if (dir.createDirectory().failed()) return;
        auto dest=dir.getNonexistentChildFile ("Mutation",".wav");
        auto stream=dest.createOutputStream();
        if (!stream) return;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(),hz,2,24,{},0));
        if (!writer) return;
        stream.release();
        const float* audio[]={l.data(),r.data(),nullptr};
        if (!writer->writeFromFloatArrays (audio,2,int (l.size())) || !writer->flush()) return;
        writer.reset();
        file=dest; status="Saved  /  "+file.getFileName();
    }
public:
    std::function<void()> layout;
    MutationStrip (AudioEngine& a, fx::Effect& e,const Look& l) : ink (l)
    {
        for (int j=0;j<mutation::count;++j) links[j]=std::make_unique<Link> (a,e,j);
        parent=snapshot();
        corners[0]=parent;
        for (int j=1;j<4;++j) corners[j]=variation (parent,j);
    }
    bool expanded() const { return page!=0; }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (ink.glass);
        const auto label=[&] (Box b,const juce::String& text,bool active=false)
        {
            g.setColour (active ? ink.accent.withAlpha (.20f) : ink.ink.withAlpha (.055f));
            g.fillRoundedRectangle (b.reduced (2).toFloat(),3);
            g.setColour (active ? ink.accent : ink.ink);
            g.setFont (ink.words (13,active));
            g.drawFittedText (text,b.reduced (3),juce::Justification::centred,1);
        };
        juce::String titles[]={links[5]->text(),links[6]->choice() ? links[6]->text() : "Evolve","Tree","Morph XY","Capture","Mutate","Freeze"};
        for (int j=0;j<7;++j)
            label ({j*getWidth()/7,0,getWidth()/7,bar},titles[j],page==j+1 || (j==6 && links[16]->choice()));
        if (!page) return;
        if (page<=2)
        {
            for (int j=0;j<12;++j)
            {
                auto& link=*links[controls[page-1][j]];
                auto b=cell (j,4,3);
                label (b,link.spec().name+"  "+(link.index==3 ? juce::String (link.choice()) : link.text()),link.index==held);
                g.setColour (ink.accent);
                g.fillRect (b.getX()+4,b.getBottom()-5,int ((b.getWidth()-8)*link.normalised()),2);
            }
        }
        if (page==3)
        {
            label (cell (0,4,4),"Set parent");
            label (cell (1,4,4),"Recall parent");
            label (cell (2,4,4),"History ("+juce::String (int (history.size()))+")");
            label (cell (3,4,4),"Seed "+links[15]->text());
            for (int j=0;j<8;++j) label (cell (j+4,4,4),"Child "+juce::String (j+1),branch==j);
            for (int j=0;j<5;++j) label (cell (j+15,5,4),"Lock "+links[axes[j]]->spec().name,(links[22]->choice()&(1<<j))!=0);
        }
        if (page==4)
        {
            for (int j=0;j<4;++j) label (cell ((j/2)*4+(j%2)*3,4,2),"Store "+juce::String (j+1));
            const auto b=pad();
            g.setColour (ink.accent.withAlpha (.35f));
            g.drawRect (b);
            g.drawHorizontalLine (int (b.getY()+y*b.getHeight()),float (b.getX()),float (b.getRight()));
            g.drawVerticalLine (int (b.getX()+x*b.getWidth()),float (b.getY()),float (b.getBottom()));
            g.setColour (ink.accent);
            g.fillEllipse (b.getX()+x*b.getWidth()-5,b.getY()+y*b.getHeight()-5,10,10);
        }
        if (page==5)
        {
            label (cell (0,1,3),status+"   /   Click to capture");
            label (cell (1,1,3),"Drag WAV to arrangement",file.existsAsFile());
            label (cell (2,1,3),"Show in folder");
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int j=std::clamp (e.x*7/getWidth(),0,6);
        if (e.y<bar)
        {
            if (j==5) { remember(); apply (variation (snapshot(),0)); }
            else if (j==6) links[16]->set (links[16]->choice() ? 0.f : 1.f);
            else { page=page==j+1 ? 0 : j+1; layout(); }
        }
        else if (page==1 || page==2)
        {
            for (int k=0;k<12;++k) if (cell (k,4,3).contains (e.getPosition()))
            {
                const int ix=controls[page-1][k];
                auto& link=*links[ix];
                if (link.spec().unit==fx::Unit::choice)
                {
                    juce::PopupMenu menu;
                    for (int m=0;m<link.spec().choices.size();++m)
                        menu.addItem (m+1,link.spec().choices[m],true,m==link.choice());
                    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [safe=juce::Component::SafePointer<MutationStrip> (this),ix] (int id)
                        {
                            if (!safe || !id) return;
                            if (ix==6 && id>1 && !safe->links[5]->choice()) safe->links[5]->set (1);
                            safe->links[ix]->set (float (id-1));
                        });
                }
                else if (ix==16) link.set (link.choice() ? 0.f : 1.f);
                else { held=ix; start=link.normalised(); link.begin(); }
                break;
            }
        }
        else if (page==3)
        {
            if (cell (0,4,4).contains (e.getPosition())) { parent=snapshot(); branch=-1; }
            if (cell (1,4,4).contains (e.getPosition())) { remember(); apply (parent); branch=-1; }
            if (cell (2,4,4).contains (e.getPosition()) && !history.empty())
            {
                juce::PopupMenu menu;
                for (int i=int (history.size());i>0;--i) menu.addItem (i,"Seed "+juce::String (int (history[size_t(i-1)][15])));
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                    [safe=juce::Component::SafePointer<MutationStrip> (this)] (int id)
                    {
                        if (safe && id>0 && id<=int (safe->history.size()))
                        {
                            auto p=safe->history[size_t (id-1)]; safe->remember(); safe->apply (p);
                        }
                    });
            }
            for (int k=0;k<8;++k) if (cell (k+4,4,4).contains (e.getPosition()))
            {
                remember(); branch=k; parent[22]=links[22]->value(); apply (variation (parent,k+1));
            }
            for (int k=0;k<5;++k) if (cell (k+15,5,4).contains (e.getPosition()))
                links[22]->set (float (links[22]->choice()^(1<<k)));
        }
        else if (page==4)
        {
            for (int k=0;k<4;++k) if (cell ((k/2)*4+(k%2)*3,4,2).contains (e.getPosition())) corners[k]=snapshot();
            if (pad().contains (e.getPosition()))
            {
                remember(); held=-2;
                for (int k=0;k<5;++k) links[axes[k]]->begin (k==0);
                mouseDrag (e);
            }
        }
        else if (page==5)
        {
            if (cell (0,1,3).contains (e.getPosition())) capture();
            if (cell (1,1,3).contains (e.getPosition())) held=-3;
            if (cell (2,1,3).contains (e.getPosition()) && file.existsAsFile()) file.revealToUser();
        }
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (held>=0) links[held]->moveNormalised (std::clamp (start+(e.getDistanceFromDragStartX()-e.getDistanceFromDragStartY())*(e.mods.isShiftDown() ? .0005f : .005f),0.f,1.f));
        if (held==-2)
        {
            const auto b=pad();
            x=std::clamp (float (e.x-b.getX())/std::max (1,b.getWidth()),0.f,1.f);
            y=std::clamp (float (e.y-b.getY())/std::max (1,b.getHeight()),0.f,1.f);
            for (int k=0;k<5;++k) if (!(links[22]->choice()&(1<<k)))
            {
                const int j=axes[k];
                links[j]->move ((1-y)*((1-x)*corners[0][j]+x*corners[1][j])+y*((1-x)*corners[2][j]+x*corners[3][j]));
            }
        }
        if (held==-3 && file.existsAsFile() && e.getDistanceFromDragStart()>5)
        {
            held=-1;
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({file.getFullPathName()},false,this);
            return;
        }
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (held>=0) links[held]->end();
        if (held==-2) for (int j:axes) links[j]->end();
        held=-1; repaint();
    }
};
