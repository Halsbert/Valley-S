enum class ProcessKind { Rift, Morph, Flux, Abyss, Horizon, Mutation, Strata, Granite, Spectra, Vortex };
template<ProcessKind mode>
class Atelier : public Effect
{
    struct Lane
    {
        DelayLine memory;
        Svf crossover, tone;
        std::array<Svf,24> source, carrier;
        std::array<float,24> analysis {}, reference {};
        float env=0, previous=0, transient=0, decay=0, hold=0, filtered=0;
        double phase=0;
    };
    Lane lanes[2];
    double cycle=0;
    int tick=0;
    int lastStep=-1;
    bool backwards=false;
    int lastBin=-1;
    float binIn=0,binOut=0;
public:
    Atelier (te::PluginCreationInfo info,std::vector<ParamSpec> specs):Effect(info,std::move(specs)){}
    bool wantsSidechain() const override { return mode==ProcessKind::Morph; }
    bool canSleep() const override { return mode!=ProcessKind::Spectra; }
    double tailSeconds() const override { return 12; }
    bool noTail() override { return false; }
    double getTailLength() const override { return 12; }
    void prepare (double sr,int) override
    {
        for (auto& lane:lanes)
        {
            lane.memory.setMaxSamples(int(sr*2));
            for (size_t j=0;j<24;++j)
            {
                double hz=55*std::exp2(j/3.0);
                lane.source[j].set(hz,sr,.24f);
                lane.carrier[j].set(hz,sr,.24f);
            }
        }
        clear();
    }
    void clear() override
    {
        cycle=0; tick=0; lastStep=-1; backwards=false; lastBin=-1;
        for (auto& lane:lanes)
        {
            lane.memory.clear(); lane.memory.write=0;
            lane.crossover.clear();lane.tone.clear();
            for(auto& f:lane.source) f.clear();
            for(auto& f:lane.carrier) f.clear();
            lane.analysis={};lane.reference={};lane.phase=0;
            lane.env=lane.previous=lane.transient=lane.decay=lane.hold=lane.filtered=0;
        }
    }
    void process (float* L,float* R,int n,const BlockInfo& bi) override
    {
        using K=ProcessKind;
        const float a=value(0),b=value(1),c=value(2),d=value(3),mix=value(4)*.01f;
        const double tempo=std::clamp(bi.bpm,30.,320.);
        const double speed=(mode==K::Flux || mode==K::Rift)?tempo/(60*a):1.0;
        const double ratio=std::exp2(b/12.);
        const float follow=float(1-std::exp(-80/rate));
        const float fall=float(std::exp(-4600/(rate*std::max(1.f,b))));
        for (auto& lane:lanes)
        {
            lane.crossover.set(mode==K::Strata?a:150,rate,1.414f);
            lane.tone.set(mode==K::Mutation?c:(mode==K::Strata?d:5100),rate,1.414f);
        }
        for (int i=0;i<n;++i)
        {
            cycle+=speed/rate;
            cycle-=std::floor(cycle);
            const float lfo=float(.5-.5*std::cos(twoPi*cycle));
            const float dry[2]={L[i],R[i]};
            if constexpr(mode==K::Rift)
            {
                // Reversa: cuántos pasos suenan al revés, repartidos por el ciclo. Se decide al empezar cada paso
                const int step=int(cycle*b);
                if(step!=lastStep)
                {
                    lastStep=step;
                    backwards=std::floor((step+1)*d*.01f+1.e-4f)>std::floor(step*d*.01f+1.e-4f);
                }
            }
            for(int ch=0;ch<2;++ch)
            {
                auto& s=lanes[ch];
                auto& line=s.memory;
                const float x=dry[ch];
                float y=x;
                if constexpr(mode==K::Strata)
                {
                    float low=s.crossover.process(x,0);
                    const float drive=1+b*.09f;
                    y=low*(1+c*.008f)+s.tone.process(std::tanh((x-low)*drive)/std::sqrt(drive),0);
                }
                if constexpr(mode==K::Mutation)
                {
                    if(tick%std::max(1,int(d))==0) s.hold=x;
                    float echo=line.read(rate*(.154+.018*ch+.004*lfo));
                    float folded=std::sin((s.hold+echo*b*.009f)*(1+a*.047f));
                    y=s.tone.process(folded,0)*.62f+.4f*s.crossover.process(x,0);
                    line.push(std::tanh(y));
                }
                if constexpr(mode==K::Abyss)
                {
                    s.env+=follow*(std::abs(x)-s.env);
                    if(s.env>c*.01f && s.previous<=c*.01f) {s.decay=1;s.phase=0;}
                    s.previous=s.env;
                    s.phase+=a*(1+s.decay*s.decay*d*.023)/rate;
                    s.decay*=fall;
                    y=x+float(.53*s.decay*std::sin(twoPi*s.phase));
                }
                if constexpr(mode==K::Flux)
                {
                    if((tick&15)==0)s.tone.set(b*std::exp2(lfo*c*.05),rate,1.25f);
                    y=s.tone.process(x,0)*(1-d*.01f*(1-lfo));
                }
                if constexpr(mode==K::Rift)
                {
                    const double period=rate/speed;
                    float low=s.crossover.process(x,0);
                    line.push(x-low);
                    double step=std::floor(cycle*b);
                    double phase=cycle*b-step;
                    const double length=period/b;
                    // Hacia atrás, el mismo trozo leído desde el final; el primero aún no ha sonado: lo que acaba de pasar
                    double delay=backwards?(step<1?2*phase*length:(step+2*phase-1)*length):step*length;
                    float edge=float(std::min(1.,std::min(phase,1-phase)*period/b/64));
                    y=low+(x-low)*(1-edge)+edge*line.read(std::min(rate*1.95,delay))*(1-c*.01f*float(phase));
                }
                if constexpr(mode==K::Granite)
                {
                    line.push(x);
                    s.phase+=1000/(a*rate);s.phase-=std::floor(s.phase);
                    y=0;
                    for(int g=0;g<2;++g)
                    {
                        double u=s.phase+g*.5;u-=std::floor(u);
                        double ms=4+c*(ch?.65:1)+d*lfo+a*(ratio>1?(ratio-1)*(1-u):(1-ratio)*u);
                        y+=float(.5-.5*std::cos(twoPi*u))*line.read(rate*.001*ms);
                    }
                }
                if constexpr(mode==K::Vortex || mode==K::Horizon)
                {
                    double time=mode==K::Vortex?1/(a*std::exp2((ch?1:-1)*d/1200.)):a*.001*(ch?1.13:1);
                    float tap=line.read(std::max(2.,time*rate-1));
                    if constexpr(mode==K::Horizon)
                        tap=.55f*tap+.26f*line.read(time*.617*rate)+.19f*line.read(time*.391*rate);
                    s.filtered+=(tap-s.filtered)*(1-.0096f*c);
                    float input=x;
                    if constexpr(mode==K::Horizon) input+=dry[1-ch]*d*.006f;
                    line.push(std::tanh(input+s.filtered*b*.0098f));
                    y=s.filtered;
                }
                if constexpr(mode==K::Morph || mode==K::Spectra)
                {
                    const float* aux=ch==0?scL:scR;
                    float carrier=aux?aux[i]:dry[1-ch];
                    s.phase+=a/rate;
                    float sum=0;
                    for(int j=0;j<24;++j)
                    {
                        auto k=size_t(j);
                        const float src=s.source[k].process(x,2);
                        const float alt=s.carrier[k].process(carrier,2);
                        if constexpr(mode==K::Morph)
                        {
                            s.analysis[k]+=follow*(std::abs(src)-s.analysis[k]);
                            s.reference[k]+=follow*(std::abs(alt)-s.reference[k]);
                        }
                        else if (c<.5f || s.analysis[k]<1.e-7f)
                            s.analysis[k]+=float(1-std::exp(-1000/(b*rate)))*(std::abs(src)-s.analysis[k]);
                        if constexpr(mode==K::Morph)
                        {
                            int target=std::clamp(j+int(std::round(b)),0,23);
                            float amount=std::min(6.f,s.analysis[size_t(target)]/(s.reference[k]+.0001f+c*.0001f));
                            sum+=alt*(1+a*.01f*(amount-1))+src*d*.01f;
                        }
                        else sum+=float(std::sin(twoPi*s.phase*std::exp2(j/3.)))*s.analysis[k]*(1+d*.009f*(j/12.f-1));
                    }
                    y=sum;
                }
                (ch==0?L:R)[i]=x+mix*(y-x);
            }
            if constexpr(mode==K::Rift || mode==K::Flux)
            {
                // Lo que ha entrado y salido en cada punto del ciclo, para la pantalla
                const int bin=std::min(255,int(cycle*256));
                const float in=std::max(std::abs(dry[0]),std::abs(dry[1])),out=std::max(std::abs(L[i]),std::abs(R[i]));
                if(bin!=lastBin)
                {
                    if(lastBin>=0){display.oscTrace[0][lastBin].store(binIn,std::memory_order_relaxed);display.oscTrace[1][lastBin].store(binOut,std::memory_order_relaxed);}
                    lastBin=bin;binIn=in;binOut=out;
                }
                else {binIn=std::max(binIn,in);binOut=std::max(binOut,out);}
            }
            tick=(tick+1)%1000000000;
        }
        display.capture (L,R,n);
        display.motion.store(float(cycle));
        if constexpr(mode==K::Abyss)
        {
            display.motion.store(std::max(lanes[0].decay,lanes[1].decay));
            display.secondary.store(std::max(lanes[0].env,lanes[1].env));
        }
        if constexpr(mode==K::Morph || mode==K::Spectra)
            for(size_t j=0;j<24;++j)
            {
                display.oscTrace[0][j].store(std::max(lanes[0].analysis[j],lanes[1].analysis[j]),std::memory_order_relaxed);
                display.oscTrace[1][j].store(std::max(lanes[0].reference[j],lanes[1].reference[j]),std::memory_order_relaxed);
            }
    }
};

class Rift final : public Atelier<ProcessKind::Rift>
{
public:
    VALLEY_EFFECT_NAMES ("Rift", "valleyRift")
    explicit Rift (te::PluginCreationInfo info) : Atelier (info, {
        p ("atCiclo", "Cycle", .25, 1, 1, Unit::plain),
        p ("atPasos", "Steps", 2, 16, 4, Unit::bits),
        p ("atPuerta", "Gate", 0, 100, 38, Unit::percent),
        p ("atReversa", "Reverse", 0, 100, 0, Unit::percent),
        p ("atMezcla", "Dry/Wet", 0, 100, 65, Unit::percent) }) {}
};

class Morph final : public Atelier<ProcessKind::Morph>
{
public:
    VALLEY_EFFECT_NAMES ("Morph", "valleyMorph")
    explicit Morph (te::PluginCreationInfo info) : Atelier (info, {
        p ("atCruce", "Crossover", 0, 100, 80, Unit::percent),
        p ("atBandas", "Bands", -8, 8, 1, Unit::plain),
        p ("atUmbral", "Threshold", 0, 100, 10, Unit::percent),
        p ("atFuente", "Source", 0, 100, 10, Unit::percent),
        p ("atMezcla", "Dry/Wet", 0, 100, 68, Unit::percent) }) {}
};

class Flux final : public Atelier<ProcessKind::Flux>
{
public:
    VALLEY_EFFECT_NAMES ("Flux", "valleyFlux")
    explicit Flux (te::PluginCreationInfo info) : Atelier (info, {
        p ("atCiclo", "Cycle", .125, 8, 1, Unit::plain),
        p ("atCorte", "Cutoff", 60, 5000, 270, Unit::hz),
        p ("atBarrido", "Sweep", 0, 100, 72, Unit::percent),
        p ("atPuerta", "Gate", 0, 100, 38, Unit::percent),
        p ("atMezcla", "Dry/Wet", 0, 100, 85, Unit::percent) }) {}
};

class Abyss final : public Atelier<ProcessKind::Abyss>
{
public:
    VALLEY_EFFECT_NAMES ("Abyss", "valleyAbyss")
    explicit Abyss (te::PluginCreationInfo info) : Atelier (info, {
        p ("atTono", "Pitch", 25, 95, 48, Unit::hz),
        p ("atCaida", "Decay", 40, 2000, 450, Unit::ms),
        p ("atUmbral", "Threshold", 1, 60, 7, Unit::plain),
        p ("atAtaque", "Attack", 0, 100, 57, Unit::percent),
        p ("atMezcla", "Dry/Wet", 0, 100, 70, Unit::percent) }) {}
};

class Horizon final : public Atelier<ProcessKind::Horizon>
{
public:
    VALLEY_EFFECT_NAMES ("Horizon", "valleyHorizon")
    explicit Horizon (te::PluginCreationInfo info) : Atelier (info, {
        p ("atTiempo", "Time", 20, 500, 143, Unit::ms),
        p ("atRetorno", "Feedback", 0, 93, 77, Unit::plain),
        p ("atAbsorcion", "Damping", 0, 100, 47, Unit::percent),
        p ("atCruce", "Crossover", 0, 100, 40, Unit::percent),
        p ("atMezcla", "Dry/Wet", 0, 100, 34, Unit::percent) }) {}
};

class Mutation final : public Atelier<ProcessKind::Mutation>, public mutation::Capture
{
public:
    VALLEY_EFFECT_NAMES ("Mutation", "valleyMutation")
    // Tracktion creates a fresh built-in with only the type property. Set
    // defaults before attaching CachedValues, for rack, ORIGIN and direct
    // creation alike. Never replace the state of a loaded or copied effect.
    static te::PluginCreationInfo withCircuit (te::PluginCreationInfo info)
    {
        if (info.isNewPlugin && info.state.getNumProperties()==1
            && info.state.hasProperty (te::IDs::type) && info.state.getNumChildren()==0)
        {
            info.state.setProperty ("muModel",1.f,nullptr);
            info.state.setProperty ("atPlegado",42.f,nullptr);
            info.state.setProperty ("atCorte",6800.f,nullptr);
            info.state.setProperty ("atMezcla",75.f,nullptr);
        }
        return info;
    }
    explicit Mutation (te::PluginCreationInfo info) : Atelier (withCircuit (info), {
        p ("atPlegado", "Fold", 0, 100, 23, Unit::percent),
        p ("atRetorno", "Feedback", 0, 90, 19, Unit::plain),
        p ("atCorte", "Cutoff", 240, 16000, 2850, Unit::hz),
        p ("atSubmuestreo", "Downsample", 1, 16, 1, Unit::bits),
        p ("atMezcla", "Dry/Wet", 0, 100, 53, Unit::percent),
        choice ("muModel","Circuit",{"Classic","Triode","Tape","Push-Pull","Console","Carbon","Valve","Knee","Clip","Diode","Flux","Sine Fold","Triangle","Parallel","Ripple","Ring","Rectify","Power","Notch","Cascade","Hybrid"},0),
        choice ("muMode","Evolve",{"Off","Organic","Neural","Fracture","Mechanical","Chaos","Hybrid"},0),
        p ("muDepth","Intensity",0,100,65,Unit::percent),
        p ("muEntropy","Entropy",0,100,75,Unit::percent),
        p ("muRate","Rate",.05f,24,2,Unit::hz,2),
        choice ("muSync","Sync",{"Free","1/32","1/16","1/8","1/4","1/2","1 bar","2 bars"},4),
        p ("muComplex","Complexity",1,5,5,Unit::count),
        p ("muGravity","Gravity",0,100,14,Unit::percent),
        p ("muSmooth","Smoothness",0,100,31,Unit::percent),
        p ("muBody","Body",0,100,85,Unit::percent),
        p ("muSeed","Seed",1,65535,137,Unit::count),
        p ("muFreeze","Freeze",0,1,0,Unit::toggle),
        p ("muReact","Audio React",0,100,0,Unit::percent),
        p ("muGrain","Grains",0,100,0,Unit::percent),
        p ("muRing","Resonance",0,100,7,Unit::percent),
        p ("muTrim","Output",-24,12,0,Unit::dB),
        p ("muLfo","LFO",0,100,0,Unit::percent),
        p ("muLocks","DNA Lock",0,31,0,Unit::count) }) {}

    void prepare (double sr,int block) override
    {
        modern.prepare (float (sr));
        allocateCapture (int (sr));
        Atelier::prepare (sr,block);
    }
    void clear() override
    {
        Atelier::clear();
        modern.reset();
        classicDelay={}; cursor=0; modernMix=-1;
    }
    int latencyInSamples() const override { return mutation::Engine::latency; }
    void process (float* l,float* r,int n,const BlockInfo& bi) override
    {
        mutation::Patch patch {};
        for (int j=0;j<mutation::count;++j) patch[size_t (j)]=value (j);
        const float target=patch[mutation::model]>.5f ? 1.f : 0.f;
        if (modernMix<0) modernMix=target;
        for (int pos=0;pos<n;pos+=128)
        {
            const int len=std::min (128,n-pos);
            float a[128],b[128];
            auto* x=l+pos; auto* y=r+pos;
            if (modernMix<1 || target==0)
            {
                std::copy_n (x,len,a); std::copy_n (y,len,b);
                Atelier::process (a,b,len,bi);
                for (int i=0;i<len;++i)
                {
                    std::swap (a[i],classicDelay[0][cursor]);
                    std::swap (b[i],classicDelay[1][cursor]);
                    cursor=(cursor+1)%mutation::Engine::latency;
                }
            }
            if (modernMix>0 || target>0)
            {
                if (!target) patch[mutation::model]=float (std::max (1,modern.current));
                modern.process (x,y,len,patch,bi.bpm);
            }
            if (modernMix<1 || target==0)
                for (int i=0;i<len;++i)
                {
                    modernMix+=std::clamp (target-modernMix,-.002f,.002f);
                    x[i]=a[i]+modernMix*(x[i]-a[i]);
                    y[i]=b[i]+modernMix*(y[i]-b[i]);
                }
        }
        if (target>0) display.capture (l,r,n);
        captureBlock (l,r,n);
    }
private:
    mutation::Engine modern;
    std::array<std::array<float,mutation::Engine::latency>,2> classicDelay {};
    int cursor=0;
    float modernMix=-1;
};

class Strata final : public Atelier<ProcessKind::Strata>
{
public:
    VALLEY_EFFECT_NAMES ("Strata", "valleyStrata")
    explicit Strata (te::PluginCreationInfo info) : Atelier (info, {
        p ("atCruce", "Crossover", 50, 700, 160, Unit::hz),
        p ("atCalor", "Warmth", 0, 100, 48, Unit::percent),
        p ("atCuerpo", "Body", 0, 100, 31, Unit::percent),
        p ("atCorte", "Cutoff", 600, 16000, 4700, Unit::hz),
        p ("atMezcla", "Dry/Wet", 0, 100, 65, Unit::percent) }) {}
};

class Granite final : public Atelier<ProcessKind::Granite>
{
public:
    VALLEY_EFFECT_NAMES ("Granite", "valleyGranite")
    explicit Granite (te::PluginCreationInfo info) : Atelier (info, {
        p ("atVentana", "Window", 15, 400, 120, Unit::ms),
        p ("atTono", "Pitch", -24, 24, 7, Unit::plain),
        p ("atEstereo", "Stereo", 0, 155, 52, Unit::plain),
        p ("atBarrido", "Sweep", 0, 100, 12, Unit::percent),
        p ("atMezcla", "Dry/Wet", 0, 100, 43, Unit::percent) }) {}
};

class Spectra final : public Atelier<ProcessKind::Spectra>
{
public:
    VALLEY_EFFECT_NAMES ("Spectra", "valleySpectra")
    explicit Spectra (te::PluginCreationInfo info) : Atelier (info, {
        p ("atBase", "Base", 24, 110, 55, Unit::hz),
        p ("atSuavidad", "Smoothness", 5, 700, 65, Unit::ms),
        p ("atCongelar", "Freeze", 0, 1, 0, Unit::toggle),
        p ("atBrillo", "Brightness", -100, 100, 0, Unit::percent),
        p ("atMezcla", "Dry/Wet", 0, 100, 49, Unit::percent) }) {}
};

class Vortex final : public Atelier<ProcessKind::Vortex>
{
public:
    VALLEY_EFFECT_NAMES ("Vortex", "valleyVortex")
    explicit Vortex (te::PluginCreationInfo info) : Atelier (info, {
        p ("atTono", "Pitch", 42, 1200, 147, Unit::hz),
        p ("atRetorno", "Feedback", 0, 97, 84, Unit::plain),
        p ("atAbsorcion", "Damping", 0, 100, 24, Unit::percent),
        p ("atCents", "Cents", 0, 45, 9, Unit::plain),
        p ("atMezcla", "Dry/Wet", 0, 100, 47, Unit::percent) }) {}
};
