juce::TextButton captureSlice {"Grabar 4 s"}, loadTake {"Toma"}, loadCurrent {"Fuente"},
    wholeSlice {"Todo"}, reroll {"Variar"}, commitSlice {"Crear WAV en A"}, backSlice {"Anterior"};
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
        notice(editedSlice.empty()?txt("Amplía la selección o reduce los cortes"):
            juce::String(double(editedSlice.size())/sliceRate,3)+txt(" s    ·    WAV mono 24 bit    ·    Música / Valley S / ORIGIN"));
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
    else notice(txt("Graba una toma primero"));
}
static juce::String readOriginAudio(const juce::String& path,std::vector<float>& mono,int& sr,bool& trimmed)
{
    if(!juce::File::isAbsolutePath(path)){return txt("Importa audio o graba una toma");}
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(juce::File(path)));
    if(!reader || !std::isfinite(reader->sampleRate) || reader->sampleRate<8000 ||
       reader->sampleRate>384000 || reader->lengthInSamples<2 || reader->numChannels==0)
        {return txt("Fuente no disponible");}
    sr=int(reader->sampleRate);
    const int n=int(std::min<juce::int64>(20*sr,reader->lengthInSamples));
    juce::AudioBuffer<float> data(2,n);
    if(!reader->read(&data,0,n,0,true,true)){return txt("Error de lectura");}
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
    if(trimmed)notice(txt("Solo se han cargado los primeros 20 s"));
}
juce::String activeSource() const {return engine.state.getProperty("originFile").toString();}
void applySlice()
{
    if(editedSlice.empty())return;
    auto folder=juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("Valley S").getChildFile("ORIGIN");
    if(folder.createDirectory().failed()){notice(txt("No se pudo crear la carpeta de audio"));return;}
    const auto file=folder.getChildFile("Resample-"+juce::Uuid().toString()+".wav");
    SliceStep step {activeSource(),file.getFullPathName(),parameter(6),parameter(10)};
    if(!writeOriginWav(file,editedSlice,sliceRate) || !engine.importSource(file))
        {notice(txt("No se pudo guardar o cargar el WAV"));return;}
    sliceSteps.push_back(step);
    engine.getUndoManager()->beginNewTransaction("Origin resample");
    write(6,5);write(10,0);
    setSlice(std::move(editedSlice),sliceRate);
    notice(txt("WAV creado en Música / Valley S / ORIGIN. Toca una nota para escuchar A."));
}
void previousSlice()
{
    if(sliceSteps.empty() || activeSource()!=sliceSteps.back().after)return;
    const auto step=sliceSteps.back();
    if(step.before.isEmpty())engine.clearOriginSource();
    else if(!juce::File::isAbsolutePath(step.before) || !engine.importSource(juce::File(step.before)))
        {notice(txt("No se encuentra la fuente anterior"));return;}
    write(6,step.mode);write(10,step.position);
    sliceSteps.pop_back();
    if(step.before.isNotEmpty())readSliceFile(step.before);
    else if(engine.originTakeState()==3)readTake();
    else setSlice({},48000);
    notice(txt("Fuente anterior restaurada. Los WAV se conservan."));
}
void tickSlice()
{
    const int status=engine.originTakeState();
    const bool busy=status==1 || status==2;
    captureSlice.setEnabled(!busy);
    loadCurrent.setEnabled(!busy);
    commitSlice.setEnabled(!busy && !editedSlice.empty());
    captureSlice.setButtonText(busy?"Grabando...":"Grabar 4 s");
    loadTake.setEnabled(status==3);
    backSlice.setEnabled(!busy && !sliceSteps.empty() && activeSource()==sliceSteps.back().after);
    if(waitingSlice && !busy)
    {
        waitingSlice=false;
        if(status==3)readTake();else notice(txt("Captura interrumpida"));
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
    init(sliceCount,{"1 corte","2 cortes","4 cortes","8 cortes","16 cortes","32 cortes"},4);
    init(sliceOrder,{"Lineal","Inverso","Extremos","Mezclar"},1);
    init(sliceReverse,{"Normal","Reversa","Alternar"},1);
    init(sliceRepeat,{"1 pulso","2 pulsos","4 pulsos","8 pulsos"},1);
    for(int ms:{0,1,3,6,12,25})sliceFade.addItem(txt("Borde ")+juce::String(ms)+" ms",ms+1);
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
    notice(txt("Graba y toca, o lee la fuente actual. Arrastra en la onda superior para recortar."));
    sliceNotice.setColour(juce::Label::textColourId,graphite);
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
        g.drawText(output?txt("RESULTADO    /    ")+juce::String(edit.count)+txt(" fragmentos"):
            txt("FUENTE    /    ")+juce::String(edit.left*100,1)+" %   —   "+juce::String(edit.right*100,1)+" %",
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
