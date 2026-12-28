// Owned by the rack box. Reuse the host's parameter gestures and colour palette.
class OriginPage final : public juce::Component, private juce::Timer
{
    friend struct valley::OriginValidation;
    friend struct valley::OriginProbe;
    AudioEngine& audio;
    fx::Effect& engine;
    juce::OwnedArray<ParamControl> controls;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ComboBox selector;
    juce::TextButton resetCurve {"Sine"};
    juce::Rectangle<int> plot;
    int page=17, selectedLfo=0, columns=6, lastNode=-1;
    float lastValue=0;
    int point(int n) const {return origin::curves+16*selectedLfo+n;}
    void write(int i,float v)
    {
        auto& param=engine.getParam(i);
        audio.beginParameterGesture(param);
        param.setParameter(v,juce::sendNotificationSync);
        audio.endParameterGesture(param);
    }
    void addRange(int start,int count)
    {
        for(int i=start;i<start+count;++i)
        {
            const auto& spec=engine.getSpecs()[size_t(i)];
            auto* control=controls.add(new ParamControl(audio,&engine.getParam(i),spec.name,&spec));
            addAndMakeVisible(control);
            inkOnPearl(*control);
        }
    }
    /** Los mandos van sobre marfil: con los grises claros de la ventana oscura no se leen. */
    static void inkOnPearl(ParamControl& control)
    {
        for(auto* label:{&control.name,&control.value})label->setColour(juce::Label::textColourId,graphite);
    }
    juce::TextButton scaleButton {"Scala .scl"}, equal {"12 EDO"}, variation {"Randomize"};
    std::unique_ptr<juce::FileChooser> chooser;
    #include "OriginScales.inc"
    #include "OriginStudio.inc"
    #include "OriginSpectrum.inc"
    #include "OriginPatch.inc"
    #include "OriginMatterView.inc"
    #include "OriginResample.inc"
    #include "OriginOrbit.inc"
    #include "OriginForge.inc"
    #include "OriginConsole.inc"
    #include "OriginMatrix.inc"
    #include "OriginLive.inc"
    #include "OriginBodyView.inc"
    #include "OriginCompare.inc"
    #include "OriginBrowser.inc"
    std::array<Patch,4> corners {};
    juce::OwnedArray<juce::TextButton> store;
    float morphX=.5f, morphY=.5f;
    void refresh()
    {
        controls.clear();
        showBrowserControls();
        const bool direct=page==consolePage||page==reactorPage||page==16||page==12||page==7||page==10||page==bodyPage||page==browserPage;
        sections.setSelectedId(direct?0:page+1,juce::dontSendNotification);
        for(auto* item:forgeTools())item->setVisible(page==16);
        for(auto* item:sliceTools()) item->setVisible(page==14);
        if(page==14)tickSlice();
        selector.setVisible(page==3);
        for(juce::Component* item:std::array<juce::Component*,7>{&bankA,&bankB,&extract,&clearPartials,&spectralOsc,&sampleTime,&spectralHint})
            item->setVisible(page==11);
        scaleButton.setVisible(page==8);equal.setVisible(page==8);
        variation.setVisible(page==9);
        for(auto* b:{&frameA,&frameB,&tableSave,&record,&useRecording,&patchOpen,&patchSave}) b->setVisible(page==10);
        for(auto* b:store)b->setVisible(page==9);
        resetCurve.setVisible(page==3);
        for(int i=0;i<tabs.size();++i)
            tabs[i]->setColour(juce::TextButton::buttonColourId,i==page?graphite:pearl);
        for(int i=0;i<tabs.size();++i)
            tabs[i]->setColour(juce::TextButton::textColourOffId,i==page?pearl:graphite);
        columns=6;
        switch(page)
        {
            case consolePage:populateConsole();break;
            case bodyPage:addRange(origin::body,12);break;
            case reactorPage:addRange(origin::operators+6*opIndex,6);addRange(origin::reactor,6);break;
            case 0:addRange(0,6);addRange(origin::performance,6);addRange(30,6);break;
            case 1:addRange(6,18);addRange(origin::stack,18);break;
            case 2:addRange(24,6);addRange(48,6);addRange(36,6);addRange(42,6);break;
            case 3:columns=4;addRange(origin::lfos+4*selectedLfo,4);break;
            case 4:columns=4;addRange(origin::envelopes,16);break;
            case 5:columns=6;addRange(origin::routes,36);break;
            case 6:columns=4;addRange(origin::macros,8);break;
            case 7:columns=4;addRange(origin::effects,16);break;
            case 8:columns=4;addRange(origin::arp,12);break;
            case 9:columns=4;addRange(origin::macros,8);break;
            case 10:addRange(6,6);break;
            case 16:columns=7;addRange(forgeOsc(),6);addRange(44,1);break;
            case 15:columns=4;addRange(origin::organism,8);break;
            case 13:columns=6;addRange(origin::matter,12);break;
            case 12:columns=3;addRange(origin::routes+3*routeIndex,3);break;
            case 11:columns=7;addRange(oscillatorIndex(),6);addRange(44,1);break;
        }
        resized();repaint();
    }
    void timerCallback() override
    {
        if(!isShowing()) return;
        if(lastName!=currentSound() || lastSide!=onB())
        {
            lastName=currentSound();
            lastSide=onB();
            syncComparison();
        }
        if(page==browserPage)return;
        if(page==14){tickSlice();return;}
        if(page==15)sampleOrbit();
        if(page==10)
        {
            const int state=engine.originTakeState();
            record.setButtonText(state==1 || state==2?"Recording...":"Record 4 s");
            useRecording.setEnabled(state==3);
        }
        syncLive();
        for(auto* c:controls)c->sync();
        repaint(plot.expanded(2));
    }
public:
    OriginPage(AudioEngine& a,fx::Effect& e,juce::ComboBox& bank):audio(a),engine(e)
    {
        for(auto name:{"Voices","Oscillators","Filters","LFO","Envelopes","Routes","Macros","Effects","Arp","Morph","Workshop","Spectrum","Connect","Matter","Resample","Organism","Forge","Main","Reactor","Body"})
        {
            const int i=tabs.size();
            auto* button=tabs.add(new juce::TextButton(name));
            button->onClick=[this,i]{page=i;refresh();};
            button->setWantsKeyboardFocus(false);
            addAndMakeVisible(button);
        }
        for(int i=1;i<=8;++i)selector.addItem("LFO "+juce::String(i),i);
        selector.setSelectedId(1,juce::dontSendNotification);
        selector.onChange=[this]{selectedLfo=selector.getSelectedId()-1;refresh();};
        resetCurve.onClick=[this]
        {
            engine.getUndoManager()->beginNewTransaction("ORIGIN LFO");
            for(int j=0;j<16;++j)write(point(j),engine.getSpecs()[size_t(point(j))].def);
            write(origin::lfos+4*selectedLfo,5);
        };
        addChildComponent(selector);addChildComponent(resetCurve);
        scaleButton.onClick=[this]{chooseScale();};
        equal.onClick=[this]{tune({});scaleButton.setButtonText("Scala .scl");};
        variation.onClick=[this]{vary();};
        addChildComponent(scaleButton);addChildComponent(equal);addChildComponent(variation);
        for(int i=0;i<4;++i)
        {
            corners[size_t(i)]=readPatch();
            auto* b=store.add(new juce::TextButton("Capture "+juce::String(i+1)));
            b->onClick=[this,i]{corners[size_t(i)]=readPatch();store[i]->setButtonText("Saved "+juce::String(i+1));};
            addChildComponent(b);
        }
        for(auto* b:{&frameA,&frameB,&tableSave,&record,&useRecording,&patchOpen,&patchSave}) addChildComponent(b);
        for(int j=0;j<64;++j)
        {
            frames[0][size_t(j)]=std::sin(juce::MathConstants<float>::twoPi*j/64);
            frames[1][size_t(j)]=1-std::abs(4.f*j/64-2);
        }
        frameA.onClick=[this]{selectedFrame=0;repaint();};
        frameB.onClick=[this]{selectedFrame=1;repaint();};
        frameA.setRadioGroupId(101);frameB.setRadioGroupId(101);
        frameA.setClickingTogglesState(true);frameB.setClickingTogglesState(true);
        frameA.setToggleState(true,juce::dontSendNotification);
        record.onClick=[this]{engine.recordOriginTake();};
        tableSave.onClick=[this]{saveSource(true);};
        useRecording.onClick=[this]{saveSource(false);};
        patchOpen.onClick=[this]{choosePatch(false);};
        patchSave.onClick=[this]{choosePatch(true);};
        setupSpectrum();
        setupSlices();
        setupForge();
        setupConsole(bank);
        setupLive();
        setupBrowser();
        setupComparison();
        refresh();
        setSize(1000,712);
        startTimerHz(30);
    }
    void resized() override
    {
        if(getWidth()==0 || getHeight()==0)return;
        auto area=getLocalBounds().reduced(16);
        layoutNavigation(area.removeFromTop(34));
        layoutLive(area);
        if(page==browserPage){plot=area.withTrimmedTop(12);layoutBrowser();return;}
        area.removeFromTop(8);
        if(page==consolePage){plot=area;layoutConsole();return;}
        if(page==bodyPage){layoutBody(area);return;}
        if(page==reactorPage){plot=area;layoutReactor();return;}
        if(page==3)
        {
            auto line=area.removeFromTop(35);
            selector.setBounds(line.removeFromLeft(130));
            resetCurve.setBounds(line.removeFromRight(100));
            area.removeFromTop(6);
        }
        if(page==8 || page==9)
        {
            auto row=area.removeFromTop(34);
            if(page==8)
            {
                scaleButton.setBounds(row.removeFromLeft(150));
                equal.setBounds(row.removeFromLeft(120));
            }
            else
            {
                for(auto* b:store)b->setBounds(row.removeFromLeft(134).reduced(3,0));
                variation.setBounds(row.removeFromRight(110));
            }
            area.removeFromTop(6);
        }
        if(page==10)
        {
            auto row=area.removeFromTop(34);
            int size=row.getWidth()/7;
            for(auto* b:{&frameA,&frameB,&tableSave,&record,&useRecording,&patchOpen,&patchSave})
                b->setBounds(row.removeFromLeft(size).reduced(2,0));
            area.removeFromTop(6);
        }
        if(page==16) layoutForge(area);
        if(page==11) layoutSpectrum(area);
        if(page==14){layoutSlices(area);plot=area;return;}
        const int rows=std::max(1,(controls.size()+columns-1)/columns);
        plot=area.removeFromTop(std::max(64,area.getHeight()-rows*108));
        area.removeFromTop(8);
        const int h=area.getHeight()/rows,w=area.getWidth()/columns;
        for(int i=0;i<controls.size();++i)
            controls[i]->setBounds(area.getX()+(i%columns)*w+5,area.getY()+(i/columns)*h+4,w-10,h-8);
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(Colours::panelLight);
        if(page==browserPage){paintBrowser(g);return;}
        if(page==consolePage){paintConsole(g);return;}
        if(page==bodyPage){paintBody(g);return;}
        if(page==reactorPage){paintReactor(g);return;}
        g.setColour(graphite);
        g.fillRoundedRectangle(plot.toFloat(),9);
        auto area=plot.toFloat().reduced(12,9);
        if(page==3)
        {
            g.setColour(Colours::text);
            g.drawText(txt("Drag to draw a cycle"),plot.getX()+130,plot.getY()-40,
                       plot.getWidth()-230,32,juce::Justification::centred);
        }
        g.setColour(pearl.withAlpha(.12f));
        for(int i=0;i<=16;++i)
            g.drawVerticalLine(int(area.getX()+i*area.getWidth()/16),area.getY(),area.getBottom());
        g.drawHorizontalLine(int(area.getCentreY()),area.getX(),area.getRight());
        if(page==9)
        {
            g.setColour(juce::Colour(0xfff0c194));
            g.fillEllipse(area.getX()+morphX*area.getWidth()-7,area.getY()+morphY*area.getHeight()-7,14,14);
            for(int i=0;i<4;++i)
                g.drawText(juce::String(i+1),area.toNearestInt(),juce::Justification((i%2?juce::Justification::right:juce::Justification::left)|(i>1?juce::Justification::bottom:juce::Justification::top)));
        }
        if(page==16) paintForge(g);
        else if(page==15) paintOrbit(g);
        else if(page==14) paintSlices(g);
        else if(page==13) paintMatter(g);
        else if(page==12) drawPatch(g);
        else if(page==11) paintSpectrum(g);
        else
        {
        auto& scope=engine.displayState();
        const auto pos=(scope.scopePos.load(std::memory_order_acquire)+3u)>>2;
        juce::Path path;
        const bool once=page==3 && int(parameter(origin::lfos+4*selectedLfo))==6;
        const int steps=page==10?64:(page==3?(once?15:16):511);
        if(page==3 && scope.peak.load()>.00001f)
        {
            const int posX=int(area.getX()+area.getWidth()*scope.modPosition[selectedLfo].load());
            g.setColour(juce::Colour(0xffedb78b));
            g.drawVerticalLine(posX,area.getY(),area.getBottom());
        }
        for(int i=0;i<=steps;++i)
        {
            const float x=area.getX()+area.getWidth()*i/steps;
            float y=page==3?engine.getParam(point(i%16)).getCurrentValue()*.01f:
                scope.scope[(pos+unsigned(i))&511u].load(std::memory_order_relaxed);
            if(page==10)y=frames[selectedFrame][size_t(i%64)];
            const float py=area.getCentreY()-area.getHeight()*.49f*juce::jlimit(-1.f,1.f,y);
            if(i==0)path.startNewSubPath(x,py);else path.lineTo(x,py);
            if(page==3){g.setColour(juce::Colour(0xffebbc92));g.fillEllipse(x-4,py-4,8,8);}
        }
        g.setColour(pearl);g.strokePath(path,juce::PathStrokeType(1.7f));
        }
        for(int i=0;i<controls.size();++i)
        {
            const auto r=controls[i]->getBounds().expanded(3,2).toFloat();
            g.setColour(page==5 && (i/3)%2 ? juce::Colour(0xffeee9e1) : pearl);
            g.fillRoundedRectangle(r,6);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if(page==bodyPage){moveSplit(e.position,true);return;}
        if(livePage() && beginLive(e.position))return;
        if(page==consolePage){moveConsole(e.position,true);return;}
        if(page==reactorPage){startLink(e);return;}
        if(page==16){editForge(e.position,true);return;}
        if(page==15 && plot.contains(e.getPosition()))
        {
            engine.getUndoManager()->beginNewTransaction("Origin Organism");
            moveOrbit(e.position);return;
        }
        if(page==14 && waveBox(false).contains(e.position))
        {
            sliceAnchor=(e.position.x-waveBox(false).getX())/waveBox(false).getWidth();
            return;
        }
        if(page==13 && contactPad().contains(e.position))
        {
            engine.getUndoManager()->beginNewTransaction("Origin Matter");
            editContact(e.position);return;
        }
        if(page==12)
        {
            cableEnd=e.position;
            for(int i=0;i<engine.getSpecs()[origin::routes].choices.size()-1;++i)
                if(port(true,i).contains(e.position))dragSource=i+1;
            return;
        }
        if(page==11 && plot.contains(e.getPosition()))
        {
            engine.getUndoManager()->beginNewTransaction("Origin Spectrum");
            lastNode=-1;
            spectralDrag=e.position.y>=partialArea().getY()?2:1;
            if(int(parameter(oscillatorIndex()))!=7)write(oscillatorIndex(),7);
            editSpectrum(e.position);
            return;
        }
        if(page==10 && plot.contains(e.getPosition())){lastNode=-1;drawCycle(e);return;}
        if(page==9 && plot.contains(e.getPosition()))
        {
            engine.getUndoManager()->beginNewTransaction("Origin Morph");
            mouseDrag(e);
            return;
        }
        if(page!=3 || !plot.contains(e.getPosition()))return;
        engine.getUndoManager()->beginNewTransaction("ORIGIN LFO");
        if(int(parameter(origin::lfos+4*selectedLfo))!=6)write(origin::lfos+4*selectedLfo,5);
        lastNode=-1;
        mouseDrag(e);
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        if(liveDrag)
        {
            const int target=targetAt(e.position);
            if(target>=0)connectRoute(liveDrag,target);
            liveDrag=0;
            hoverTarget=-1;
            repaint();
            return;
        }
        if(page==14 && waveBox(false).contains(e.getMouseDownPosition().toFloat()))
        {
            if(e.getDistanceFromDragStartX()!=0){selectSlice(e.position.x);updateSlice();}
            else {edit.left=0;edit.right=1;updateSlice();}
            return;
        }
        lastNode=-1;
        const int from=dragSource;
        dragSource=0;
        if(page==12 && from)
            for(int i=0;i<origin::destinations;++i)
                if(port(false,i).contains(e.position)){connectRoute(from,i);break;}
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if(liveDrag)
        {
            hoverTarget=targetAt(e.position);
            repaint(plot);
            return;
        }
        if(!plot.contains(e.getMouseDownPosition()))return;
        if(page==bodyPage){moveSplit(e.position,false);return;}
        if(page==consolePage){moveConsole(e.position,false);return;}
        if(page==reactorPage)
        {
            if(linkIndex>=0)write(linkIndex,std::clamp(linkStart-e.getDistanceFromDragStartY()*(e.mods.isShiftDown()?.1f:1.f),-100.f,100.f));
            return;
        }
        if(page==16){editForge(e.position,false);return;}
        if(page==15){moveOrbit(e.position);return;}
        if(page==14 && waveBox(false).contains(e.getMouseDownPosition().toFloat())){selectSlice(e.position.x);return;}
        if(page==13 && contactPad().contains(e.getMouseDownPosition().toFloat())){editContact(e.position);return;}
        if(page==12){cableEnd=e.position;repaint(plot);return;}
        if(page==11){editSpectrum(e.position);return;}
        if(page==10){drawCycle(e);return;}
        if(page==9)
        {
            auto xy=plot.toFloat().reduced(12,9);
            morph(juce::jlimit(0.f,1.f,(e.position.x-xy.getX())/xy.getWidth()),
                  juce::jlimit(0.f,1.f,(e.position.y-xy.getY())/xy.getHeight()));
            return;
        }
        if(page!=3)return;
        auto area=plot.toFloat().reduced(12,9);
        const int steps=int(parameter(origin::lfos+4*selectedLfo))==6?15:16;
        int k=juce::jlimit(0,steps,juce::roundToInt(steps*(e.position.x-area.getX())/area.getWidth()));
        float v=juce::jlimit(-100.f,100.f,200*(area.getCentreY()-e.position.y)/area.getHeight());
        if(lastNode>=0 && k!=lastNode)
            for(int n=lastNode+(k>lastNode?1:-1);n!=k;n+=(k>lastNode?1:-1))
                write(point(n%16),lastValue+(v-lastValue)*(n-lastNode)/(k-lastNode));
        write(point(k%16),v);
        lastNode=k;lastValue=v;repaint(plot);
    }
};

struct OriginWindow final : juce::DocumentWindow, private juce::FocusChangeListener
{
    OriginWindow(AudioEngine& audio,fx::Effect& synth,juce::ComboBox& bank,
                 juce::MidiKeyboardComponent* keyboard = nullptr)
        :DocumentWindow(synth.getName()+"  /  Valley S",pearl,juce::DocumentWindow::closeButton | juce::DocumentWindow::maximiseButton),
         computerKeyboard(keyboard)
    {
        setWantsKeyboardFocus(true);
        if(computerKeyboard!=nullptr)
            juce::Desktop::getInstance().addFocusChangeListener(this);
        setUsingNativeTitleBar(true);
        setContentOwned(new OriginPage(audio,synth,bank),true);
        setResizable(true,true);
        setResizeLimits(900,620,3840,2160);
        const auto display=juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto bounds=display?display->userArea:juce::Rectangle<int>(1280,800);
        centreWithSize(std::clamp(bounds.getWidth()-64,900,1280),std::clamp(bounds.getHeight()-60,620,850));
    }
    ~OriginWindow() override
    {
        if(computerKeyboard!=nullptr)
            juce::Desktop::getInstance().removeFocusChangeListener(this);
        releaseComputerKeys();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if(canPlayFrom(juce::Component::getCurrentlyFocusedComponent()) &&
           !key.getModifiers().isCtrlDown() && !key.getModifiers().isAltDown() &&
           !key.getModifiers().isCommandDown() && computerKeyboard->keyPressed(key))
            return true;
        return DocumentWindow::keyPressed(key);
    }

    bool keyStateChanged(bool isKeyDown) override
    {
        const auto modifiers=juce::ModifierKeys::getCurrentModifiers();
        if(!canPlayFrom(juce::Component::getCurrentlyFocusedComponent()) ||
           modifiers.isCtrlDown() || modifiers.isAltDown() || modifiers.isCommandDown())
        {
            releaseComputerKeys();
            return DocumentWindow::keyStateChanged(isKeyDown);
        }

        const bool changed=computerKeyboard->keyStateChanged(isKeyDown);
        playingComputerKeys=playingComputerKeys || changed;
        return changed || DocumentWindow::keyStateChanged(isKeyDown);
    }

    void visibilityChanged() override
    {
        DocumentWindow::visibilityChanged();
        if(!isVisible())releaseComputerKeys();
    }

    void closeButtonPressed() override {setVisible(false);}

private:
    juce::Component::SafePointer<juce::MidiKeyboardComponent> computerKeyboard;
    bool playingComputerKeys=false;

    bool canPlayFrom(juce::Component* focused) const
    {
        return computerKeyboard!=nullptr && isShowing() &&
               (focused==this || (focused!=nullptr && isParentOf(focused))) &&
               dynamic_cast<juce::TextEditor*>(focused)==nullptr;
    }

    void globalFocusChanged(juce::Component* focused) override
    {
        if(!canPlayFrom(focused))releaseComputerKeys();
    }

    void releaseComputerKeys()
    {
        if(playingComputerKeys && computerKeyboard!=nullptr)
            computerKeyboard->focusLost(juce::Component::focusChangedDirectly);
        playingComputerKeys=false;
    }
};
