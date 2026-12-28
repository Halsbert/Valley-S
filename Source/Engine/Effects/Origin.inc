// Included in Effects.cpp. Audio memory is reserved on initialisation.
class Origin : public Effect
{
struct Movement
{
    double phase[8] {};
    float env[4] {}, random[8] {}, target[origin::destinations] {}, depth[origin::destinations] {};
    float envelope=0, voiceRandom=0;
    int clock=0;
    bool used=false;
    unsigned seed=1;
    float nextRandom()
    {
        seed=1664525u*seed+1013904223u;
        return float(seed)/2147483648.f-1;
    }
};
    #include "OriginOrganism.inc"
    Organism commonMotion;
    #include "OriginMatter.inc"
    #include "OriginReactor.inc"
    struct Voice
    {
        int note = -1, channel = 0;
        bool released = false, sustained = false;
        float velocity = 0, amp = 0, low = 0, band = 0, form = 0, resonance = 0;
        Movement motion;
        Organism localMotion;
        float orgOutput[3] {};
        Resonator resonator;
        ReactorVoice reactor;
        float last[3] {}, feedback=0, ladder[4] {}, previousDrive=0;
        double pitch=0;
        double age = 0, phase[3][16] {}, sub = 0, lfo = 0;
    };
    #include "OriginReactorRender.inc"
    struct Channel { float wheel = 0, bend = 0, pressure = 0, slide = 0; bool pedal = false; };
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
        take.resize(4*192000);
        const auto path=state.getProperty ("originFile").toString();
        if (juce::File::isAbsolutePath (path)) importSource (juce::File (path));
    }
    std::vector<float> delay[2];
    int head = 0;

    #include "OriginMod.inc"
    #include "OriginColour.inc"
    #include "OriginBody.inc"
    static std::vector<ParamSpec> settings (bool grains)
    {
        std::vector<ParamSpec> s {
            p ("subLevel","Sub",0,100,grains?8:69,Unit::percent),
            p ("weight","Body",0,100,62,Unit::percent),
            p ("vocal","Vocal",0,100,grains?12:42,Unit::percent),
            p ("space","Space",0,100,grains?54:14,Unit::percent),
            p ("drift","Drift (ct)",0,18,3,Unit::plain),
            p ("level","Volume",0,100,67,Unit::percent)
        };
        for (int i=0;i<3;++i)
        {
            const char* ids[] = { "oscA","oscB","oscC" };
            auto start = s.size();
            s.push_back (choice ("mode","Engine",{"Saw","Sine","Pulse","Additive","Grains","Sample","Wavetable","Spectral"},grains?4:(i==2?1:0)));
            s.push_back (p ("level","Level",0,100,i==0?80:38,Unit::percent));
            s.push_back (p ("pitch","Semitones",-36,36,i==2?12:0,Unit::plain));
            s.push_back (p ("fine","Cents",-100,100,i==1?8:0,Unit::plain));
            s.push_back (p ("shape","Shape",0,100,35+i*20,Unit::percent));
            s.push_back (p ("pan","Pan",-100,100,i==0?-24:(i==1?24:0),Unit::percent));
            for (;start<s.size();++start)
            {
                s[start].id = juce::String (ids[i]) + s[start].id;
                s[start].name = juce::String (ids[i]) + " " + s[start].name;
            }
        }
        s.push_back (p ("cut","Cutoff",40,16000,grains?4100:980,Unit::hz,900));
        s.push_back (p ("res","Resonance",0,95,34,Unit::percent));
        s.push_back (p ("drive","Warmth",0,100,26,Unit::percent));
        s.push_back (p ("vel","Velocity",0,100,46,Unit::percent));
        s.push_back (p ("fm","FM C to A",0,100,grains?0:15,Unit::percent));
        s.push_back (p ("air","Noise",0,100,1,Unit::percent));
        s.push_back (p ("attack","Attack",1,4000,grains?180:9,Unit::ms,70));
        s.push_back (p ("decay","Decay",10,5000,450,Unit::ms,500));
        s.push_back (p ("sustain","Sustain",0,100,74,Unit::percent));
        s.push_back (p ("release","Release",10,6000,grains?1700:180,Unit::ms,500));
        s.push_back (p ("env","Filter Env",-100,100,24,Unit::percent));
        s.push_back (p ("tune","Transpose",-36,24,grains?0:-24,Unit::plain));
        s.push_back (p ("beats","Cycle (beats)",0.125f,16,grains?8:2,Unit::plain,2));
        s.push_back (p ("lfoCut","Cutoff LFO",-100,100,34,Unit::percent));
        s.push_back (p ("lfoFM","LFO FM",-100,100,grains?0:14,Unit::percent));
        s.push_back (p ("lfoForm","Vocal LFO",-100,100,53,Unit::percent));
        s.push_back (p ("odd","Odd Detune (ct)",-100,100,0,Unit::plain));
        s.push_back (p ("bend","Bend st",1,48,2,Unit::plain));
        s.push_back (p ("window","Grain",15,500,130,Unit::ms));
        s.push_back (p ("scan","Sweep",0,100,32,Unit::percent));
        s.push_back (p ("root","MIDI Root",12,108,60,Unit::plain));
        s.push_back (p ("grainJitter","Dispersion",0,100,6,Unit::percent));
        s.push_back (p ("tableDepth","LFO Shape",-100,100,0,Unit::percent));
        s.push_back (p ("grainLevel","Gain",0,200,100,Unit::percent));
        s.push_back (choice ("response","Filter A",{"Low Pass","Band Pass","High Pass","Notch"},0));
        s.push_back (p ("freqB","Filter B",50,12000,760,Unit::hz,900));
        s.push_back (p ("dampingB","Res B",0,95,67,Unit::percent));
        s.push_back (choice ("routingB","Routing B",{"Serial","Parallel"},0));
        s.push_back (p ("tracking","Keyboard",0,100,0,Unit::percent));
        s.push_back (p ("slope","Asymmetry",0,100,9,Unit::percent));
        expand(s);
        return s;
    }
public:
    VALLEY_EFFECT_NAMES ("ORIGIN","valleyOrigin")
    explicit Origin (te::PluginCreationInfo info, bool grains=false) : Effect (info,settings (grains)) { reload(); }

    // The message thread arms capture; only the audio thread fills the fixed buffer.
    std::atomic<int> takeState {0};
    std::vector<float> take;
    size_t takeHead=0;
    int takeRate=48000;
    void recordOriginTake() override
    {
        if(takeState.load()!=1 && takeState.load()!=2) takeState.store(1);
    }
    int originTakeState() const override { return takeState.load(); }
    bool copyOriginTake(std::vector<float>& result,int& sr) override
    {
        if(takeState.load()!=3)return false;
        sr=takeRate;
        result.assign(take.begin(),take.begin()+int(takeHead));
        return true;
    }
    // Estimate pitched partials from a Hann-windowed region off the audio thread.
    bool originSpectrum (float* out,double hz,double location) override
    {
        if(imported.data.empty() || hz<=0) return false;
        const int length=int(imported.data.size());
        const int window=std::min(length,std::clamp(int(10*imported.sr/hz),512,16384));
        if(window<32) return false;
        const int start=int(std::clamp(location,0.,1.)*(length-window));
        const auto* samples=imported.data.data()+start;
        double mean=0;
        for(int j=0;j<window;++j) mean+=samples[j];
        mean/=window;
        float peak=0;
        for(int i=0;i<origin::harmonics;++i)
        {
            double real=0,imag=0;
            const double stepAngle=twoPi*hz*(i+1)/imported.sr;
            if(stepAngle<twoPi*.495)
                for(int j=0;j<window;++j)
                {
                    const double x=(samples[j]-mean)*(.5-.5*std::cos(twoPi*j/(window-1)));
                    real+=x*std::cos(j*stepAngle);
                    imag-=x*std::sin(j*stepAngle);
                }
            out[i]=float(std::hypot(real,imag));
            peak=std::max(peak,out[i]);
        }
        if(peak<window*1.e-6f) return false;
        for(int i=0;i<origin::harmonics;++i) out[i]*=100.f/peak;
        return true;
    }
    void clearOriginSource() override
    {
        Source old;
        {
            const juce::SpinLock::ScopedLockType guard(sourceGuard);
            std::swap(imported,old);
        }
        state.removeProperty("originFile",nullptr);
    }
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
        for(const auto* key:{"originSoundName","originAlternate","originSideB"})
        {
            if(tree.hasProperty(key))state.setProperty(key,tree.getProperty(key),nullptr);
            else state.removeProperty(key,nullptr);
        }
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
        for(size_t i=0;i<sineTable.size();++i) sineTable[i]=float(std::sin(twoPi*i/4096.));
        for(auto& lane:colour) lane.prepare(sr);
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
        bodyStage={};
        commonMotion={};
        resetKeys(); serial=1; wobblePhase=ringPhase=0;
        for(auto& lane:colour) lane.reset();
        voices = {}; channels = {}; noise = 7; head = 0;
        for (auto& d:delay) std::fill (d.begin(),d.end(),0.f);
    }
    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (panic.exchange (false)) clear();
        if (fc.bufferForMidiMessages && fc.bufferForMidiMessages->isAllNotesOff)
            resetKeys();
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
            Held key {m.getNoteNumber(),ch,m.getFloatVelocity()};
            if(mode || arpMode)
            {
                releaseKey(key.note,ch);
                if(heldCount<128) held[size_t(heldCount++)]=key;
                if(arpMode)
                {
                    for(int i=heldCount-1;i>0 && held[size_t(i)].note<held[size_t(i-1)].note;--i)
                        std::swap(held[size_t(i)],held[size_t(i-1)]);
                    return;
                }
                auto& mono=voices.front();
                startVoice(mono,key,mono.note>=0 && !mono.released);
                return;
            }
            auto* next=&voices.front();
            for (auto& v:voices)
            {
                if (v.note<0) { next=&v; break; }
                if (v.amp<next->amp) next=&v;
            }
            startVoice(*next,key,false);
        }
        else if (m.isController() && m.getControllerNumber()==1) c.wheel=m.getControllerValue()/127.f;
        else if (m.isPitchWheel()) c.bend=(m.getPitchWheelValue()-8192)/8192.f;
        else if (m.isChannelPressure()) c.pressure=m.getChannelPressureValue()/127.f;
        else if (m.isController() && m.getControllerNumber()==74) c.slide=m.getControllerValue()/127.f;
        else
        {
            if((mode || arpMode) && (m.isAllNotesOff() || m.isAllSoundOff())) resetKeys();
            if((mode || arpMode) && m.isNoteOff())
            {
                releaseKey(m.getNoteNumber(),ch);
                if(arpMode)
                {
                    if(!heldCount) resetKeys();
                    return;
                }
                auto& mono=voices.front();
                if(heldCount && mono.note==m.getNoteNumber() && mono.channel==ch)
                {
                    startVoice(mono,held[size_t(heldCount-1)],true);
                    return;
                }
            }
            if (m.isController() && m.getControllerNumber()==64) c.pedal=m.getControllerValue()>=64;
            for (auto& v:voices)
                if (v.channel==ch)
                {
                    if (m.isAllSoundOff()) v=Voice();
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
    std::array<float,4097> sineTable {};
    float sineAt(double t) const noexcept
    {
        const double pos=4096*std::min(t,.999999999999);
        const auto i=size_t(pos);
        return sineTable[i]+float(pos-i)*(sineTable[i+1]-sineTable[i]);
    }
    // Two banks shared across voices. Table n contains the first n harmonics.
    // Only the partials in the transition band need a frequency-dependent gain.
    struct SpectralBank
    {
        static constexpr int length=2048;
        std::array<float,origin::harmonics> saved {};
        std::array<std::array<float,length+1>,origin::harmonics+1> cycles {};
        void update(const float* weights,const float* sine)
        {
            if(std::equal(saved.begin(),saved.end(),weights))return;
            for(int h=1;h<=origin::harmonics;++h)
            {
                const float amplitude=weights[h-1];
                for(int j=0;j<=length;++j)
                    cycles[h][j]=cycles[h-1][j]+amplitude*sine[(2*j*h)&4095];
            }
            std::copy_n(weights,origin::harmonics,saved.begin());
        }
        float sample(int partials,int index,float blend) const noexcept
        {
            const auto& cycle=cycles[size_t(partials)];
            return cycle[index]+blend*(cycle[index+1]-cycle[index]);
        }
    };
    SpectralBank banks[2];
    float spectrumAt(double phase,double inc,float morph) const noexcept
    {
        const double pos=std::min(phase,.999999999999)*SpectralBank::length;
        const int j=int(pos);
        const float fraction=float(pos-j);
        const int count=inc*origin::harmonics<=.44?origin::harmonics:int(.44/inc);
        const float left=banks[0].sample(count,j,fraction);
        const float right=banks[1].sample(count,j,fraction);
        float result=left+morph*(right-left);
        for(int h=count;h<origin::harmonics && (h+1)*inc<.49;++h)
        {
            const float amplitude=banks[0].saved[h]+morph*(banks[1].saved[h]-banks[0].saved[h]);
            const double angle=phase*(h+1);
            result+=amplitude*float((.49-(h+1)*inc)*20)*sineAt(angle-std::floor(angle));
        }
        return result;
    }
    float wave (Voice& v,int osc,int layer,double f,double mod,double morph,double lfo,const float* a)
    {
        const int base=6+osc*6;
        const int group=origin::stack+osc*6;
        const double inc=std::min (.44,f/rate);
        double& phase=v.phase[osc][layer];
        phase+=inc; phase-=std::floor (phase);
        double t=phase+mod;
        t-=std::floor (t);
        const double amount=std::clamp(a[group+4]*.01+v.motion.depth[14+osc],0.,1.);
        const int source=int(a[group+5]);
        const double control=source==3?std::sin(twoPi*v.sub):v.last[source];
        switch(int(a[group+3]))
        {
            case 1: t+=amount*t*(1-t)*.98;break;
            case 2: t*=1+amount*7;break;
            case 3: t=(1-amount)*t+amount*std::abs(2*t-1);break;
            case 4: t=std::pow(t,1+amount*4);break;
            case 5: t+=amount*.4*std::sin(twoPi*t*2);break;
            case 7: t+=amount*.5*control;break;
            default: break;
        }
        t-=std::floor(t);
        const double sine=sineAt(t);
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
            case 7:return spectrumAt(t,inc,float(morph));
            case 6:{
                if (!current || current->data.size()<2048)
                    return float ((1-morph)*sine+morph*std::sin(twoPi*t+1.4*std::sin(2*twoPi*t)));
                const auto& table=current->data;
                const size_t last=table.size()/2048-1;
                const double frame=morph*last;
                const auto index=size_t(frame);
                const double position=std::min(t,.999999999999)*2048;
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
        float a[origin::end];
        for (int i=0;i<origin::end;++i) a[i]=value(i);
        for(int frame=0;frame<2;++frame)
        {
            float* weights=a+origin::spectrum+frame*origin::harmonics;
            float power=0;
            for(int i=0;i<origin::harmonics;++i) power+=weights[i]*weights[i];
            const float scale=.93f/std::sqrt(std::max(10000.f,power));
            for(int i=0;i<origin::harmonics;++i) weights[i]*=scale;
            if(a[6]==7 || a[12]==7 || a[18]==7) banks[frame].update(weights,sineTable.data());
        }
        if (mode!=int(a[54]) || arpMode!=int(a[314]))
        {
            resetKeys();mode=int(a[54]);arpMode=int(a[314]);
        }
        const double glide=a[55]>0?1-std::exp(-4600/(rate*a[55])):1;
        const float* fx=a+origin::effects;
        const double echoTime=rate*60*fx[3]/std::clamp(bi.bpm,30.,320.);
        bodyStage.configure(a+origin::body,rate);
        const bool activeFX=fx[0]+fx[1]+fx[2]+fx[6]+fx[8]+fx[10]+fx[12]>0;
        const float* org=a+origin::organism;
        const float orgSlew=float(1.-std::exp(-140./rate));
        ReactorConfig reactorConfig;
        reactorConfig.prepare(a,rate);
        const float* rx=a+origin::reactor;
        bool matrix=false;
        for(int slot=0;slot<origin::slotCount;++slot) matrix|=a[origin::routes+slot*3]!=0;
        double tuning[3][16] {};
        float pan[3][16] {};
        for(int o=0;o<3;++o)
        {
            const int start=origin::stack+6*o;
            int extra=int(a[start]);
            for(int j=0;j<=extra;++j)
            {
                const double position=extra?2.*j/extra-1:0;
                tuning[o][j]=std::exp2(position*a[start+1]/1200);
                pan[o][j]=float(position*a[start+2]*.01)+a[11+6*o]*.01f;
            }
        }
        // Keep positive damping across the full modulation range, including the 95% end stop.
        const float dampingB=std::max(.09f,1.04f-.010f*a[50]);
        const float releaseFactor=float(std::exp(-6900/(rate*a[33])));
        const float bias=.002f*a[53];
        const float biasDC=std::tanh(bias);
        const auto* midi=context->bufferForMidiMessages;
        const auto scopeStart=display.scopePos.load(std::memory_order_relaxed);
        // Publish the first sounding voice once per block for the editor.
        bool sentDepth=false;
        int cursor=0;
        auto renderTo=[&](int end)
        {
            for (;cursor<end;++cursor)
            {
                if(arpMode) advanceArp(a,bi.bpm);
                if(org[0]>0) commonMotion.advance(org,rate,0);
                float dry=0,side=0,sub=0;
                float trace[3] {};
                const unsigned tracePos=scopeStart+unsigned(cursor);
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
                    if(org[0]>0 || v.localMotion.started)
                    {
                        if(org[0]>0) v.localMotion.advance(org,rate,v.motion.voiceRandom);
                        for(int i=0;i<3;++i)
                        {
                            const float local=v.localMotion.position[i];
                            const float mixed=local+(commonMotion.position[i]-local)*org[5]*.01f;
                            const float target=org[0]*.01f*std::clamp(mixed,-1.f,1.f);
                            v.orgOutput[i]+=orgSlew*(target-v.orgOutput[i]);
                        }
                    }
                    if(matrix) modulate(v,c,a,bi.bpm);
                    else if(v.motion.used)
                    {
                        std::fill_n(v.motion.depth,origin::destinations,0.f);
                        v.motion.used=false;
                        v.motion.clock=0;
                    }
                    const auto* depth=v.motion.depth;
                    if(!sentDepth)
                    {
                        for(int d=0;d<origin::destinations;++d)
                            display.originDepth[d].store(depth[d],std::memory_order_relaxed);
                        sentDepth=true;
                    }
                    v.pitch+=(v.note-v.pitch)*glide;
                    const double hz=440*std::exp2 ((v.pitch+a[origin::tuning+v.note]*.01+depth[11]*12-69+a[35]+c.bend*a[41]+(v.note%2)*a[40]*.01)/12);
                    v.age+=1/rate;
                    v.lfo+=bi.bpm/(60*a[36]*rate);
                    const double lfo=std::sin(twoPi*v.lfo);
                    const float gain=v.velocity*v.amp;
                    const double detunedHz=hz*std::exp2((v.motion.voiceRandom*a[322]+v.orgOutput[0]*org[6])/1200.);
                    float signals[3] {};
                    v.sub+=std::min (.45,hz/rate);
                    sub+=float (std::sin (twoPi*v.sub)*gain*a[0]*.006);
                    float mid=0,stereo=0;
                    double fm=0;
                    for (int o=2;o>=0;--o)
                    {
                        const int group=origin::stack+o*6;
                        const int extra=int(a[group]);
                        const float level=std::clamp(a[7+6*o]*.01f+depth[7+o],0.f,1.f);
                        const float scale=level/std::sqrt(float(extra+1));
                        const int base=6+o*6;
                        const double drift=(a[4]+.08*a[56])*std::sin(v.age*(1.07+o*.37)+v.note*1.73+o);
                        const double frequency=detunedHz*std::exp2((a[base+2]+.01*(a[base+3]+drift))/12);
                        const double morph=std::clamp((a[base+4]+lfo*a[46])*.01+depth[4+o],0.,1.);
                        const int engineType=int(a[base]);
                        if(cursor==0) display.spectralPosition[o].store(float(morph),std::memory_order_relaxed);
                        const double modulation=o==0?fm:0.;
                        if((engineType<=1 || engineType==7) && a[group+3]==0)
                        {
                            const double increment=frequency/rate;
                            const double mix=engineType==1?0.:morph;
                            for(int j=0;j<=extra;++j)
                            {
                                const double dt=std::min(.44,increment*tuning[o][j]);
                                auto& phase=v.phase[o][j];
                                phase+=dt;
                                if(phase>=1)phase-=1;
                                double t=phase+modulation;
                                t-=std::floor(t);
                                const float signal=engineType==7 ? spectrumAt(t,dt,float(morph))
                                    : float(sineAt(t)*(1-mix)+mix*(1-2*t+step(t,dt)));
                                float w=scale*signal;
                                signals[o]+=w;
                                stereo+=w*std::clamp(pan[o][j]+depth[10],-1.f,1.f);
                            }
                        }
                        else for(int j=0;j<=extra;++j)
                        {
                            float w=wave(v,o,j,frequency*tuning[o][j],modulation,morph,lfo,a)*scale;
                            if(int(a[group+3])==6)
                            {
                                int input=int(a[group+5]);
                                float signal=input==3?float(std::sin(twoPi*v.sub)):v.last[input];
                                w*=1+std::clamp(a[group+4]*.01f+depth[14+o],0.f,1.f)*(signal-1);
                            }
                            signals[o]+=w;
                            stereo+=w*std::clamp(pan[o][j]+depth[10],-1.f,1.f);
                        }
                        if (o==2) fm=signals[o]*std::clamp ((a[28]+depth[3]*100+a[38]*lfo)*.006,-.6,.6);
                        mid+=signals[o];
                        if((tracePos&3u)==0)trace[o]+=signals[o]*gain;
                    }
                    for(int o=0;o<3;++o) v.last[o]=std::clamp(signals[o],-1.f,1.f);
                    const float reactorMix=std::clamp(rx[0]*.01f+depth[29],0.f,1.f);
                    if(reactorMix>0 || v.reactor.mix>.00001f)
                    {
                        if(v.age<=1/rate)v.reactor.mix=reactorMix;
                        v.reactor.mix+=reactorConfig.slew*(reactorMix-v.reactor.mix);
                        const float signal=renderReactor(v,reactorConfig,rx,detunedHz);
                        mid+=v.reactor.mix*(signal-mid);
                        stereo*=1-v.reactor.mix;
                    }
                    if(matrix) v.motion.envelope+=.004f*(std::min(1.f,std::abs(mid))-v.motion.envelope);
                    {
                        mid+=v.feedback*a[57]*.01f;
                        if(a[56]>0) mid+=a[56]*.007f*(std::tanh(1.7f*mid)-mid);
                    }
                    noise=noise*1664525u+1013904223u;
                    mid+=a[29]*.006f*(float(noise)/2147483648.f-1);
                    if(a[origin::matter]>0 || depth[25]>0 || v.resonator.mix>.00001f)
                    {
                        mid=v.resonator.process(a+origin::matter,depth,hz,rate,v.velocity,mid,v.released,v.motion.seed);
                        stereo*=1-v.resonator.mix;
                    }
                    const float dampingA=1.26f-.011f*std::clamp(a[25]+95*depth[1],0.f,95.f);
                    const double oct=.03*org[7]*v.orgOutput[2]-.024*a[323]+4*depth[0]+.003*a[56]*v.motion.voiceRandom+.027*(a[37]*lfo+a[34]*v.amp+a[27]*(v.velocity-.7))+c.slide+(v.note-60)*a[52]/1200.;
                    const float f=float(2*std::sin(.5*twoPi*std::min(.12,a[24]*std::exp2(oct)/rate)));
                    v.low+=f*v.band;
                    v.band+=f*(mid-v.low-dampingA*v.band);
                    const float g=float (2*std::sin(.5*twoPi*std::min(.115,a[49]*std::exp2(lfo*a[39]*.016+depth[13]*4)/rate)));
                    float filtered=v.low;
                    switch (int(a[48]))
                    {
                        case 1: filtered=v.band; break;
                        case 2: filtered=mid-v.low-dampingA*v.band; break;
                        case 3: filtered=mid-dampingA*v.band; break;
                    }
                    if(a[324]>.5f)
                    {
                        const int count=a[324]>1.5f?2:4;
                        float input=std::tanh(mid-.028f*a[25]*v.ladder[count-1]);
                        const float coeff=1-std::exp(-f);
                        for(int stage=0;stage<count;++stage)
                        {
                            v.ladder[stage]+=coeff*(input-v.ladder[stage]);
                            input=v.ladder[stage];
                        }
                        if(a[48]<.5f) filtered=input;
                        else if(a[48]<1.5f) filtered=v.ladder[0]-input;
                        else if(a[48]<2.5f) filtered=mid-input;
                        else filtered=mid-v.ladder[0]+input;
                    }
                    v.form+=g*v.resonance;
                    v.resonance+=g*((a[51]>.5f?mid:filtered)-v.form-dampingB*v.resonance);
                    const float body=filtered*(.56f+a[1]*.009f)+v.resonance*std::clamp(a[2]+100*depth[2],0.f,100.f)*.008f;
                    const float drive=1+std::clamp(a[26]+depth[12]*100,0.f,100.f)*.038f+c.pressure;
                    const float driven=body*drive+bias;
                    const int steps=1<<int(a[325]);
                    float sum=0;
                    for(int k=1;k<=steps;++k)
                        sum+=std::tanh(v.previousDrive+(driven-v.previousDrive)*k/steps);
                    v.feedback=sum/steps-biasDC;
                    v.previousDrive=driven;
                    dry+=gain*.53f*v.feedback;
                    side+=gain*.0024f*stereo*a[59];
                }
                if((tracePos&3u)==0)
                    for(int i=0;i<3;++i)
                        display.oscTrace[i][(tracePos>>2)&255u].store(trace[i],std::memory_order_relaxed);
                bodyStage.advance();
                const float volume=a[5]*.011f;
                wobblePhase+=fx[13]/rate;ringPhase+=fx[7]/rate;
                const float ring=activeFX?float(std::sin(twoPi*ringPhase)):0;
                for (int ch=0;ch<2;++ch)
                {
                    auto& line=delay[ch];
                    auto& d=line[size_t(head)%line.size()];
                    float tone=dry+(ch==0?side:-side)+d*a[3]*.009f;
                    if(activeFX) tone=colour[ch].apply(tone,fx,rate,std::sin(twoPi*wobblePhase+ch*1.7),ring,echoTime);
                    (ch==0?L:R)[cursor]=bodyStage.render(ch,tone,sub,volume);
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
        for(int band=0;band<3;++band)
            display.bodyPeak[band].store(bodyStage.peaks[band],std::memory_order_relaxed);
        const Voice* lead=nullptr;
        for(const auto& voice:voices)
            if(voice.note>=0 && (!lead || voice.age<lead->age)) lead=&voice;
        for(int i=0;i<3;++i)
            display.organismXYZ[i].store(lead?lead->orgOutput[i]:0.f,std::memory_order_relaxed);
        for(int i=0;i<origin::modes;++i)
        {
            float peak=0;
            for(const auto& v:voices) if(v.note>=0)
            {
                const auto& m=v.resonator.partial[i];
                peak=std::max(peak,(m.x*m.x+m.y*m.y)*v.amp*v.amp*v.resonator.mix*v.resonator.mix);
            }
            display.modalPower[i].store(peak,std::memory_order_relaxed);
        }
        if(!sentDepth)
            for(auto& d:display.originDepth)d.store(0.f,std::memory_order_relaxed);
        offset+=n;
        if(takeState.load()==1)
        {
            takeHead=0;
            takeRate=int(rate);
            takeState.store(2);
        }
        if(takeState.load()==2)
        {
            if(takeRate!=int(rate))takeState.store(0);
            else
            {
                auto limit=std::min(take.size(),size_t(takeRate)*4);
                for(int j=0;j<n && takeHead<limit;++j)take[takeHead++]=(L[j]+R[j])*.5f;
                if(takeHead==limit)takeState.store(3);
            }
        }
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
