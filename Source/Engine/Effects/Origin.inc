// Included in Effects.cpp. Audio memory is reserved on initialisation.
class Origin : public Effect
{
    struct Voice
    {
        int note = -1, channel = 0;
        bool released = false, sustained = false;
        float velocity = 0, amp = 0, low = 0, band = 0, form = 0, resonance = 0;
        double age = 0, phase[3] {}, sub = 0, lfo = 0;
    };
    struct Channel { float bend = 0, pressure = 0, slide = 0; bool pedal = false; };
    std::array<Voice, 16> voices {};
    std::array<Channel, 17> channels {};
    std::atomic<bool> panic { false };
    const te::PluginRenderContext* context = nullptr;
    int offset = 0;
    unsigned noise = 7;
    std::vector<float> sample;
    struct Source
    {
        std::vector<float> data;
        double sr=48000;
    };
    // Only the message thread replaces the source. Never wait for file IO on the audio thread.
    juce::SpinLock sourceGuard;
    Source imported;
    const Source* current=nullptr;
    void reload()
    {
        const auto path=state.getProperty ("originFile").toString();
        if (juce::File::isAbsolutePath (path)) importSource (juce::File (path));
    }
    std::vector<float> delay[2];
    int head = 0;

    static std::vector<ParamSpec> settings (bool grains)
    {
        std::vector<ParamSpec> s {
            p ("subLevel","Sub",0,100,grains?8:69,Unit::percent),
            p ("weight","Cuerpo",0,100,62,Unit::percent),
            p ("vocal","Vocal",0,100,grains?12:42,Unit::percent),
            p ("space","Espacio",0,100,grains?54:14,Unit::percent),
            p ("drift","Deriva ct",0,18,3,Unit::plain),
            p ("level","Volumen",0,100,67,Unit::percent)
        };
        for (int i=0;i<3;++i)
        {
            const char* ids[] = { "oscA","oscB","oscC" };
            auto start = s.size();
            s.push_back (choice ("mode","Motor",{"Sierra","Seno","Pulso","Aditivo","Granos","Muestra","Tabla"},grains?4:(i==2?1:0)));
            s.push_back (p ("level","Nivel",0,100,i==0?80:38,Unit::percent));
            s.push_back (p ("pitch","Semitonos",-36,36,i==2?12:0,Unit::plain));
            s.push_back (p ("fine","Cents",-100,100,i==1?8:0,Unit::plain));
            s.push_back (p ("shape","Forma",0,100,35+i*20,Unit::percent));
            s.push_back (p ("pan","Panorama",-100,100,i==0?-24:(i==1?24:0),Unit::percent));
            for (;start<s.size();++start)
            {
                s[start].id = juce::String (ids[i]) + s[start].id;
                s[start].name = juce::String (ids[i]) + " " + s[start].name;
            }
        }
        s.push_back (p ("cut","Corte",40,16000,grains?4100:980,Unit::hz,900));
        s.push_back (p ("res","Resonancia",0,95,34,Unit::percent));
        s.push_back (p ("drive","Calor",0,100,26,Unit::percent));
        s.push_back (p ("vel","Velocidad",0,100,46,Unit::percent));
        s.push_back (p ("fm","FM C a A",0,100,grains?0:15,Unit::percent));
        s.push_back (p ("air","Ruido",0,100,1,Unit::percent));
        s.push_back (p ("attack","Ataque",1,4000,grains?180:9,Unit::ms,70));
        s.push_back (p ("decay","Caida",10,5000,450,Unit::ms,500));
        s.push_back (p ("sustain","Sosten",0,100,74,Unit::percent));
        s.push_back (p ("release","Salida",10,6000,grains?1700:180,Unit::ms,500));
        s.push_back (p ("env","Env corte",-100,100,24,Unit::percent));
        s.push_back (p ("tune","Transponer",-36,24,grains?0:-24,Unit::plain));
        s.push_back (p ("beats","Ciclo beats",0.125f,16,grains?8:2,Unit::plain,2));
        s.push_back (p ("lfoCut","LFO corte",-100,100,34,Unit::percent));
        s.push_back (p ("lfoFM","LFO FM",-100,100,grains?0:14,Unit::percent));
        s.push_back (p ("lfoForm","LFO vocal",-100,100,53,Unit::percent));
        s.push_back (p ("odd","Impares ct",-100,100,0,Unit::plain));
        s.push_back (p ("bend","Bend st",1,48,2,Unit::plain));
        s.push_back (p ("window","Grano",15,500,130,Unit::ms));
        s.push_back (p ("scan","Barrido",0,100,32,Unit::percent));
        s.push_back (p ("root","Raiz MIDI",12,108,60,Unit::plain));
        s.push_back (p ("grainJitter","Dispersion",0,100,6,Unit::percent));
        s.push_back (p ("tableDepth","LFO forma",-100,100,0,Unit::percent));
        s.push_back (p ("grainLevel","Ganancia",0,200,100,Unit::percent));
        s.push_back (choice ("response","Filtro A",{"Paso bajo","Banda","Paso alto","Rechazo"},0));
        s.push_back (p ("freqB","Filtro B",50,12000,760,Unit::hz,900));
        s.push_back (p ("dampingB","Res B",0,95,67,Unit::percent));
        s.push_back (choice ("routingB","Ruta B",{"Serie","Paralelo"},0));
        s.push_back (p ("tracking","Teclado",0,100,0,Unit::percent));
        s.push_back (p ("slope","Asimetria",0,100,9,Unit::percent));
        return s;
    }
public:
    VALLEY_EFFECT_NAMES ("ORIGIN","valleyOrigin")
    explicit Origin (te::PluginCreationInfo info, bool grains=false) : Effect (info,settings (grains)) { reload(); }

    bool importSource (const juce::File& file) override
    {
        if (!file.existsAsFile()) return false;
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (!reader || reader->sampleRate < 8000 || reader->sampleRate > 384000 || reader->lengthInSamples < 2)
            return false;
        const int n=int (std::min<juce::int64> (reader->lengthInSamples, juce::int64 (reader->sampleRate*20)));
        juce::AudioBuffer<float> data (2,n);
        if (!reader->read (&data,0,n,0,true,true)) return false;
        Source next;
        next.sr=reader->sampleRate;
        next.data.resize (size_t(n));
        for (int i=0;i<n;++i)
        {
            float x=data.getSample(0,i);
            if (reader->numChannels>1) x=(x+data.getSample(1,i))*.5f;
            next.data[size_t(i)]=std::isfinite(x)?std::clamp(x,-1.f,1.f):0.f;
        }
        {
            const juce::SpinLock::ScopedLockType guard (sourceGuard);
            std::swap (imported,next);
        }
        state.setProperty ("originFile",file.getFullPathName(),nullptr);
        return true;
    }
    void restorePluginStateFromValueTree (const juce::ValueTree& tree) override
    {
        Effect::restorePluginStateFromValueTree(tree);
        auto path=tree.getProperty ("originFile").toString();
        if (juce::File::isAbsolutePath(path) && importSource(juce::File(path))) return;
        Source old;
        {
            const juce::SpinLock::ScopedLockType guard (sourceGuard);
            std::swap(imported,old);
        }
        state.setProperty ("originFile",path,nullptr);
    }
    bool isSynth() override { return true; }
    bool takesMidiInput() override { return true; }
    bool takesAudioInput() override { return false; }
    bool producesAudioWhenNoAudioInput() override { return true; }
    bool noTail() override { return false; }
    double getTailLength() const override { return 10; }
    bool canSleep() const override { return false; }
    void midiPanic() override { panic.store (true); }
    void prepare (double sr,int) override
    {
        delay[0].resize (size_t (sr*.183));
        delay[1].resize (size_t (sr*.241));
        sample.resize (size_t (sr*2));
        for (size_t i=0;i<sample.size();++i)
        {
            double t = i/sr;
            sample[i] = float (std::exp (-1.5*t)*(.65*std::sin (twoPi*261.626*t)+.21*std::sin (twoPi*524*t)+.13*std::sin (twoPi*787*t)+.09*std::sin (twoPi*1432*t)));
        }
        clear();
    }
    void clear() override
    {
        voices = {}; channels = {}; noise = 7; head = 0;
        for (auto& d:delay) std::fill (d.begin(),d.end(),0.f);
    }
    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (panic.exchange (false)) clear();
        if (fc.bufferForMidiMessages && fc.bufferForMidiMessages->isAllNotesOff)
            for (auto& v:voices) v.released=true;
        offset=0;
        context=&fc;
        Effect::applyToBuffer (fc);
        context=nullptr;
    }
private:
    template<class Message> void event (const Message& m)
    {
        int ch=m.getChannel();
        if (ch<1 || ch>16) return;
        auto& c=channels[size_t(ch)];
        if (m.isNoteOn())
        {
            auto* next=&voices.front();
            for (auto& v:voices)
            {
                if (v.note<0) { next=&v; break; }
                if (v.amp<next->amp) next=&v;
            }
            *next={}; next->note=m.getNoteNumber(); next->velocity=m.getFloatVelocity(); next->channel=ch;
        }
        else if (m.isPitchWheel()) c.bend=(m.getPitchWheelValue()-8192)/8192.f;
        else if (m.isChannelPressure()) c.pressure=m.getChannelPressureValue()/127.f;
        else if (m.isController() && m.getControllerNumber()==74) c.slide=m.getControllerValue()/127.f;
        else
        {
            if (m.isController() && m.getControllerNumber()==64) c.pedal=m.getControllerValue()>=64;
            for (auto& v:voices)
                if (v.channel==ch)
                {
                    if (m.isAllSoundOff()) v={};
                    else if (m.isAllNotesOff()) v.released=true;
                    else if (m.isNoteOff() && v.note==m.getNoteNumber() && !v.released && !v.sustained)
                    {
                        v.sustained=c.pedal; v.released=!c.pedal; break;
                    }
                    else if (!c.pedal && v.sustained) v.released=true;
                }
        }
    }
    float read (double seconds) const
    {
        const auto& data=current?current->data:sample;
        const double pos=seconds*(current?current->sr:rate);
        const size_t k=size_t (pos);
        return k+1<data.size()?data[k]+float(pos-k)*(data[k+1]-data[k]):0.f;
    }
    static double step (double t,double dt)
    {
        if (t<dt) { t/=dt; return 2*t-t*t-1; }
        if (t>1-dt) { t=(t-1)/dt; return t*t+2*t+1; }
        return 0;
    }
    float wave (Voice& v,int osc,double hz,double mod,double lfo,const float* a)
    {
        const int base=6+osc*6;
        const double drift=a[4]*std::sin (v.age*(1.07+osc*.37)+v.note*1.73+osc);
        const double f=hz*std::exp2 ((a[base+2]+.01*(a[base+3]+drift))/12);
        const double inc=std::min (.44,f/rate);
        double& phase=v.phase[osc];
        phase+=inc; phase-=std::floor (phase);
        double t=phase+mod;
        t-=std::floor (t);
        const double morph=std::clamp((a[base+4]+lfo*a[46])*.01,0.,1.);
        const double sine=std::sin (twoPi*t);
        switch (int (a[base]+.5f))
        {
            case 1:return float (sine);
            case 2:{
                double shifted=t+1-(.08+.84*morph);
                shifted-=std::floor (shifted);
                return float ((t<.08+.84*morph?1:-1)+step(t,inc)-step(shifted,inc)-(.08+.84*morph)*2+1);
            }
            case 3:{
                double y=sine;
                for (int h=2;h<=8 && h*inc<.46;++h) y+=morph*std::sin (twoPi*t*h)/h;
                return float (y);
            }
            case 6:{
                if (!current || current->data.size()<2048)
                    return float ((1-morph)*sine+morph*std::sin(twoPi*t+1.4*std::sin(2*twoPi*t)));
                const auto& table=current->data;
                const size_t last=table.size()/2048-1;
                const double frame=morph*last;
                const auto index=size_t(frame);
                const double position=t*2048;
                const size_t j=size_t(position);
                auto interpolate=[&](size_t block)
                {
                    const auto* data=table.data()+block*2048;
                    return data[j]+float(position-j)*(data[(j+1)%2048]-data[j]);
                };
                const auto first=interpolate(index);
                return first+float(frame-index)*(interpolate(std::min(last,index+1))-first);
            }
            case 4:{
                double y=0;
                for (int g=0;g<2;++g)
                {
                    double u=v.age*1000/a[42]+.5*g;
                    const double scatter=std::sin(std::floor(u)*73.13+osc*22.2+g*1.7)*.001*a[45];
                    u-=std::floor(u);
                    const double centre=std::clamp (morph+.005*a[43]*lfo+scatter,0.,1.);
                    y+=read (centre*(current?.90*current->data.size()/current->sr:1.4)+u*a[42]*.001*f/(440*std::exp2((a[44]-69)/12.)))*(.5-.5*std::cos (twoPi*u));
                }
                return float (y*a[47]*.01);
            }
            case 5:return read (v.age*f/(440*std::exp2((a[44]-69)/12.))+morph*(current?.95*current->data.size()/current->sr:.4))*a[47]*.01f;
            default:return float (sine*(1-morph)+morph*(1-2*t+step(t,inc)));
        }
    }
    void process (float* L,float* R,int n,const BlockInfo& bi) override
    {
        const juce::SpinLock::ScopedTryLockType guard (sourceGuard);
        current=guard.isLocked() && !imported.data.empty()?&imported:nullptr;
        float a[54];
        for (int i=0;i<54;++i) a[i]=value(i);
        // Keep positive damping across the full modulation range, including the 95% end stop.
        const float dampingB=std::max(.09f,1.04f-.010f*a[50]);
        const float releaseFactor=float(std::exp(-6900/(rate*a[33])));
        const float bias=.002f*a[53];
        const float biasDC=std::tanh(bias);
        const auto* midi=context->bufferForMidiMessages;
        int cursor=0;
        auto renderTo=[&](int end)
        {
            for (;cursor<end;++cursor)
            {
                float dry=0,side=0,sub=0;
                for (auto& v:voices)
                {
                    if (v.note<0) continue;
                    auto& c=channels[size_t(v.channel)];
                    if (v.released)
                    {
                        v.amp*=releaseFactor;
                        if (v.amp<.0001f) {v.note=-1;continue;}
                    }
                    else if (v.age*1000<a[30]) v.amp=float(v.age*1000/a[30]);
                    else v.amp=float(a[32]*.01+(1-a[32]*.01)*std::exp(-4*(v.age*1000-a[30])/a[31]));
                    const double hz=440*std::exp2 ((v.note-69+a[35]+c.bend*a[41]+(v.note%2)*a[40]*.01)/12);
                    v.age+=1/rate;
                    v.lfo+=bi.bpm/(60*a[36]*rate);
                    const double lfo=std::sin(twoPi*v.lfo);
                    const float gain=v.velocity*v.amp;
                    v.sub+=std::min (.45,hz/rate);
                    sub+=float (std::sin (twoPi*v.sub)*gain*a[0]*.006);
                    float mid=0,stereo=0;
                    double fm=0;
                    for (int o=2;o>=0;--o)
                    {
                        const float w=wave(v,o,hz,o==0?fm:0,lfo,a)*a[7+6*o]*.01f;
                        if (o==2) fm=w*std::clamp ((a[28]+a[38]*lfo)*.006,-.6,.6);
                        mid+=w;
                        stereo+=w*a[11+6*o]*.01f;
                    }
                    noise=noise*1664525u+1013904223u;
                    mid+=a[29]*.006f*(float(noise)/2147483648.f-1);
                    const double oct=.027*(a[37]*lfo+a[34]*v.amp+a[27]*(v.velocity-.7))+c.slide+(v.note-60)*a[52]/1200.;
                    const float f=float(2*std::sin(.5*twoPi*std::min(.12,a[24]*std::exp2(oct)/rate)));
                    v.low+=f*v.band;
                    v.band+=f*(mid-v.low-(1.26f-.011f*a[25])*v.band);
                    const float g=float (2*std::sin(.5*twoPi*std::min(.115,a[49]*std::exp2(lfo*a[39]*.016)/rate)));
                    float filtered=v.low;
                    switch (int(a[48]))
                    {
                        case 1: filtered=v.band; break;
                        case 2: filtered=mid-v.low-(1.26f-.011f*a[25])*v.band; break;
                        case 3: filtered=mid-(1.26f-.011f*a[25])*v.band; break;
                    }
                    v.form+=g*v.resonance;
                    v.resonance+=g*((a[51]>.5f?mid:filtered)-v.form-dampingB*v.resonance);
                    const float body=filtered*(.56f+a[1]*.009f)+v.resonance*a[2]*.008f;
                    dry+=gain*.53f*(std::tanh(body*(1+a[26]*.038f+c.pressure)+bias)-biasDC);
                    side+=gain*.24f*stereo;
                }
                const float volume=a[5]*.011f;
                for (int ch=0;ch<2;++ch)
                {
                    auto& line=delay[ch];
                    auto& d=line[size_t(head)%line.size()];
                    (ch==0?L:R)[cursor]=std::tanh(volume*(sub+dry+(ch==0?side:-side)+d*a[3]*.009f));
                    d=d*.51f+dry*.6f;
                }
                head=(head+1)%1000000000;
            }
        };
        if (midi) for (auto& m:*midi)
        {
            const int pos=std::clamp (juce::roundToInt(m.getTimeStamp()*rate)-context->bufferStartSample,0,context->bufferNumSamples-1)-offset;
            if (pos>=0 && pos<n) {renderTo(pos);event(m);}
        }
        renderTo(n);
        offset+=n;
        display.capture (L,R,n);
        display.sampleRate.store (float(rate));
        float peak=0;
        for (int i=0;i<n;++i) peak=std::max(peak,std::max(std::abs(L[i]),std::abs(R[i])));
        display.peak.store (peak);
        display.frame.fetch_add(1);
    }
};
class GraniteKeys final : public Origin
{
public:
    VALLEY_EFFECT_NAMES ("Granite Keys","valleyGraniteKeys")
    explicit GraniteKeys (te::PluginCreationInfo info):Origin(info,true){}
};
