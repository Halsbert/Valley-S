juce::TextButton captureSlice {"Record 4 s"}, loadTake {"Take"}, loadCurrent {"Source"},
    wholeSlice {"All"}, reroll {"Randomize"}, commitSlice {"Create WAV in A"}, backSlice {"Previous"};
juce::ComboBox sliceCount, sliceOrder, sliceReverse, sliceRepeat, sliceFade;
juce::Label sliceNotice;
origin::SliceEdit edit;
std::vector<float> originalSlice, editedSlice;
int sliceRate=48000;
bool waitingSlice=false;
double sliceAnchor=0;
struct SliceStep { juce::String before, after; float mode, position; };
std::vector<SliceStep> sliceSteps;
using SliceTools=std::array<juce::Component*,13>;
SliceTools sliceTools()
{
    return {&captureSlice,&loadTake,&loadCurrent,&wholeSlice,&reroll,&commitSlice,&backSlice,
            &sliceCount,&sliceOrder,&sliceReverse,&sliceRepeat,&sliceFade,&sliceNotice};
}
void notice(const juce::String& s){sliceNotice.setText(s,juce::dontSendNotification);}
void updateSlice()
{
    edit.count=1<<std::max(0,sliceCount.getSelectedItemIndex());
    edit.repeats=1<<std::max(0,sliceRepeat.getSelectedItemIndex());
    edit.reverse=sliceReverse.getSelectedItemIndex();
    edit.order=sliceOrder.getSelectedItemIndex();
    edit.fadeMs=float(sliceFade.getSelectedId()-1);
    editedSlice=edit.render(originalSlice,sliceRate);
    findPeaks(editedSlice,resultPeaks);
    commitSlice.setEnabled(!waitingSlice && !editedSlice.empty());
    if(!originalSlice.empty())
        notice(editedSlice.empty()?txt("Extend the selection or reduce the slice count"):
            juce::String(double(editedSlice.size())/sliceRate,3)+txt(" s    ·    Mono 24-bit WAV    ·    Music / Valley S / ORIGIN"));
    repaint(plot);
}
void setSlice(std::vector<float> data,int sr)
{
    originalSlice=std::move(data);sliceRate=sr;
    findPeaks(originalSlice,rawPeaks);
    edit.left=0;edit.right=1;updateSlice();
}
void readTake()
{
    std::vector<float> data;int sr=0;
    if(engine.copyOriginTake(data,sr))setSlice(std::move(data),sr);
    else notice(txt("Record a take first"));
}
static juce::String readOriginAudio(const juce::String& path,std::vector<float>& mono,int& sr,bool& trimmed)
{
    if(!juce::File::isAbsolutePath(path)){return txt("Import audio or record a take");}
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(juce::File(path)));
    if(!reader || !std::isfinite(reader->sampleRate) || reader->sampleRate<8000 ||
       reader->sampleRate>384000 || reader->lengthInSamples<2 || reader->numChannels==0)
        {return txt("Source unavailable");}
    sr=int(reader->sampleRate);
    const int n=int(std::min<juce::int64>(20*sr,reader->lengthInSamples));
    juce::AudioBuffer<float> data(2,n);
    if(!reader->read(&data,0,n,0,true,true)){return txt("Read Error");}
    mono.resize(size_t(n));
    for(int i=0;i<n;++i)
    {
        float v=data.getSample(0,i);
        if(reader->numChannels>1)v=.5f*(v+data.getSample(1,i));
        mono[size_t(i)]=std::isfinite(v)?std::clamp(v,-1.f,1.f):0.f;
    }
    trimmed=reader->lengthInSamples>n;
    return {};
}
void readSliceFile(const juce::String& path)
{
    std::vector<float> mono;
    int sr=0;
    bool trimmed=false;
    const auto error=readOriginAudio(path,mono,sr,trimmed);
    if(error.isNotEmpty()){notice(error);return;}
    setSlice(std::move(mono),sr);
    if(trimmed)notice(txt("Only the first 20 s were loaded"));
}
juce::String activeSource() const {return engine.state.getProperty("originFile").toString();}
void applySlice()
{
    if(editedSlice.empty())return;
    auto folder=juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("Valley S").getChildFile("ORIGIN");
    if(folder.createDirectory().failed()){notice(txt("Cannot create audio folder"));return;}
    const auto file=folder.getChildFile("Resample-"+juce::Uuid().toString()+".wav");
    SliceStep step {activeSource(),file.getFullPathName(),parameter(6),parameter(10)};
    if(!writeOriginWav(file,editedSlice,sliceRate) || !engine.importSource(file))
        {notice(txt("Cannot save or load WAV"));return;}
    sliceSteps.push_back(step);
    engine.getUndoManager()->beginNewTransaction("Origin resample");
    write(6,5);write(10,0);
    setSlice(std::move(editedSlice),sliceRate);
    notice(txt("WAV created in Music / Valley S / ORIGIN. Play a note to hear A."));
}
void previousSlice()
{
    if(sliceSteps.empty() || activeSource()!=sliceSteps.back().after)return;
    const auto step=sliceSteps.back();
    if(step.before.isEmpty())engine.clearOriginSource();
    else if(!juce::File::isAbsolutePath(step.before) || !engine.importSource(juce::File(step.before)))
        {notice(txt("Previous source missing"));return;}
    write(6,step.mode);write(10,step.position);
    sliceSteps.pop_back();
    if(step.before.isNotEmpty())readSliceFile(step.before);
    else if(engine.originTakeState()==3)readTake();
    else setSlice({},48000);
    notice(txt("Previous source restored. WAV files retained."));
}
void tickSlice()
{
    const int status=engine.originTakeState();
    const bool busy=status==1 || status==2;
    captureSlice.setEnabled(!busy);
    loadCurrent.setEnabled(!busy);
    commitSlice.setEnabled(!busy && !editedSlice.empty());
    captureSlice.setButtonText(busy?"Recording...":"Record 4 s");
    loadTake.setEnabled(status==3);
    backSlice.setEnabled(!busy && !sliceSteps.empty() && activeSource()==sliceSteps.back().after);
    if(waitingSlice && !busy)
    {
        waitingSlice=false;
        if(status==3)readTake();else notice(txt("Capture interrupted"));
    }
}
void setupSlices()
{
    for(auto* c:sliceTools())addChildComponent(c);
    auto init=[this](juce::ComboBox& box,const juce::StringArray& items,int id)
    {
        box.addItemList(items,1);
        box.setSelectedId(id,juce::dontSendNotification);
        box.onChange=[this]{updateSlice();};
    };
    init(sliceCount,{"1 slice","2 slices","4 slices","8 slices","16 slices","32 slices"},4);
    init(sliceOrder,{"Linear","Reverse","Endpoints","Blend"},1);
    init(sliceReverse,{"Normal","Reverse","Toggle"},1);
    init(sliceRepeat,{"1 beat","2 beats","4 beats","8 beats"},1);
    for(int ms:{0,1,3,6,12,25})sliceFade.addItem(txt("Edge ")+juce::String(ms)+" ms",ms+1);
    sliceFade.setSelectedId(4,juce::dontSendNotification);
    sliceFade.onChange=[this]{updateSlice();};
    captureSlice.onClick=[this]{waitingSlice=true;engine.recordOriginTake();tickSlice();};
    loadTake.onClick=[this]{readTake();};
    loadCurrent.onClick=[this]{readSliceFile(activeSource());};
    wholeSlice.onClick=[this]{edit.left=0;edit.right=1;updateSlice();};
    reroll.onClick=[this]{++edit.seed;sliceOrder.setSelectedId(4,juce::dontSendNotification);updateSlice();};
    commitSlice.onClick=[this]{applySlice();};
    backSlice.onClick=[this]{previousSlice();};
    commitSlice.setEnabled(false);
    notice(txt("Record while playing or load the current source. Drag the upper waveform to trim."));
    sliceNotice.setColour(juce::Label::textColourId,Colours::text);
}
void layoutSlices(juce::Rectangle<int>& area)
{
    auto tools=sliceTools();
    for(int row=0;row<2;++row)
    {
        auto r=area.removeFromTop(36);
        const int n=row?5:7;
        const int w=r.getWidth()/n;
        for(int i=0;i<n;++i)tools[size_t((row?7:0)+i)]->setBounds(r.removeFromLeft(w).reduced(3,2));
    }
    sliceNotice.setBounds(area.removeFromBottom(30));
    area.removeFromTop(6);
}
juce::Rectangle<float> waveBox(bool output) const
{
    auto box=plot.toFloat().reduced(20,8);
    const float h=box.getHeight()/2;
    auto first=box.removeFromTop(h);
    auto area=output?box:first;
    area.removeFromTop(30);
    return area.reduced(0,8);
}
using Peaks=std::array<float,1024>;
Peaks rawPeaks {}, resultPeaks {};
static void findPeaks(const std::vector<float>& src,Peaks& peaks)
{
    peaks.fill(0.f);
    for(size_t i=0;i<src.size();++i)
    {
        auto& m=peaks[i*peaks.size()/src.size()];
        m=std::max(m,std::abs(src[i]));
    }
}
void paintSlices(juce::Graphics& g)
{
    for(bool output:{false,true})
    {
        auto box=waveBox(output);
        const auto& peaks=output?resultPeaks:rawPeaks;
        g.setColour(pearl);
        g.drawText(output?txt("RESULT    /    ")+juce::String(edit.count)+txt(" slices"):
            txt("SOURCE    /    ")+juce::String(edit.left*100,1)+" %   —   "+juce::String(edit.right*100,1)+" %",
            int(box.getX()),int(box.getY()-31),int(box.getWidth()),22,juce::Justification::centredLeft);
        g.setColour(pearl.withAlpha(.06f));g.fillRoundedRectangle(box,5);
        if(!output)
        {
            g.setColour(juce::Colour(0xffffc38e).withAlpha(.18f));
            g.fillRect(box.getX()+float(edit.left)*box.getWidth(),box.getY(),
                       float(edit.right-edit.left)*box.getWidth(),box.getHeight());
        }
        g.setColour(output?juce::Colour(0xffffc38e):pearl);
        const float width=box.getWidth()/float(peaks.size());
        for(size_t i=0;i<peaks.size();++i)
        {
            const float h=std::max(.5f,peaks[i]*box.getHeight()*.49f);
            g.fillRect(box.getX()+float(i)*width,box.getCentreY()-h,width+.3f,2*h);
        }
        if(output)
        {
            g.setColour(pearl.withAlpha(.5f));
            for(int i=1;i<edit.count;++i)
                g.drawVerticalLine(int(box.getX()+i*box.getWidth()/edit.count),box.getY(),box.getBottom());
        }
    }
}
void selectSlice(float x)
{
    auto box=waveBox(false);
    const double end=std::clamp(double((x-box.getX())/box.getWidth()),0.,1.);
    edit.left=std::min(end,sliceAnchor);edit.right=std::max(end,sliceAnchor);
    repaint(plot);
}
