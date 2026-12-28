struct ColourLane
{
    DelayLine chorus, echo, comb;
    float filter=0, flux=0, stages[4] {};
    void prepare(double sr)
    {
        chorus.setMaxSamples(int(.05*sr));
        echo.setMaxSamples(int(4.1*sr));
        comb.setMaxSamples(int(.04*sr));
    }
    void reset()
    {
        for(auto* line:{&chorus,&echo,&comb}) {line->clear();line->write=0;}
        filter=flux=0;
        std::fill_n(stages,4,0.f);
    }
    float apply(float input,const float* fx,double sr,double wobble,float ring,double delaySamples)
    {
        static constexpr int order[6][3]={{0,1,2},{1,2,0},{2,0,1},{0,2,1},{1,0,2},{2,1,0}};
        float y=input;
        for(int block:order[int(fx[14])])
        {
            if(block==0)
            {
                if(fx[0]>0)
                {
                    flux+=.12f*(y-flux);
                    const float drive=1+fx[0]*.05f;
                    y+=fx[0]*.01f*(std::tanh(y*drive+flux*.23f)/std::sqrt(drive)-y);
                }
                y*=1+fx[6]*.01f*(ring-1);
                if(fx[10]>0)
                {
                    float levels=std::exp2(fx[11]-1.f);
                    y+=fx[10]*.01f*(std::round(y*levels)/levels-y);
                }
            }
            else if(block==1)
            {
                chorus.push(y);
                y+=fx[1]*.005f*(chorus.read(sr*(.018+.004*wobble))-y);
                const float tap=echo.read(delaySamples);
                filter+=(1-.01f*fx[5])*(tap-filter);
                echo.push(std::tanh(y+filter*.01f*fx[4]));
                y+=fx[2]*.01f*(tap-y*.6f);
            }
            else
            {
                const float tap=comb.read(sr/fx[9]);
                comb.push(std::tanh(y+tap*.71f));
                y+=fx[8]*.008f*tap;
                float phased=y;
                const float coeff=float(.54+.38*wobble);
                for(auto& state:stages)
                {
                    const float temp=state-coeff*phased;
                    state=phased+coeff*temp;
                    phased=temp;
                }
                y+=fx[12]*.005f*(phased-y);
            }
        }
        return input+fx[15]*.01f*(y-input);
    }
};
ColourLane colour[2];
double wobblePhase=0,ringPhase=0;
struct Held {int note,channel;float velocity;};
std::array<Held,128> held {};
int heldCount=0,mode=0,arpMode=0;
double arpClock=0;
int arpIndex=0;
bool gateOpen=false;
void advanceArp(const float* a,double bpm)
{
    if(!heldCount) return;
    if(arpClock<=0)
    {
        const int notes=heldCount*(1+int(a[317]));
        const int step=arpIndex%(1+int(a[320]));
        int index=step%notes;
        if(arpMode==2) index=notes-index-1;
        if(arpMode==3 && notes>1)
        {
            index=step%(2*notes-2);
            if(index>=notes) index=2*notes-2-index;
        }
        if(arpMode==4) index=int((unsigned(arpIndex)*2654435761u+53)%unsigned(notes));
        Held key=held[size_t(index%heldCount)];
        key.note=std::min(127,key.note+12*(index/heldCount));
        if(step%4)key.velocity*=1-.01f*a[319];
        constexpr int mask[]={0xffff,0x4949,0x6d5b,0xaaaa};
        if(mask[int(a[321])] & (1<<step))
        {
            startVoice(voices.front(),key,false);
            gateOpen=true;
        }
    }
    const double beats[]={1,.5,1./3,.25,.125};
    const double swing=1+(arpIndex%2?-1:1)*a[318]*.01;
    arpClock+=bpm/(60*rate*beats[int(a[315])]*swing);
    if(gateOpen && arpClock>=a[316]*.01)
    {
        voices.front().released=true;
        gateOpen=false;
    }
    if(arpClock>=1) {arpClock=0;arpIndex=(arpIndex+1)%65536;}
}
unsigned serial=1;
void resetKeys()
{
    heldCount=0;arpIndex=0;arpClock=0;gateOpen=false;
    for(auto& v:voices) v.released=true;
}
void releaseKey(int note,int channel)
{
    for(int i=heldCount-1;i>=0;--i)
        if(held[size_t(i)].note==note && held[size_t(i)].channel==channel)
        {
            for(int j=i+1;j<heldCount;++j) held[size_t(j-1)]=held[size_t(j)];
            --heldCount;
            break;
        }
}
void startVoice(Voice& v,Held key,bool overlap)
{
    const double previous=v.pitch;
    if(mode!=2 || !overlap)
    {
        v=Voice();
        auto& m=v.motion;
        m.seed=++serial*2654435761u;
        m.voiceRandom=m.nextRandom();
        for(auto& r:m.random) r=m.nextRandom();
        for(auto& group:v.phase)
            for(auto& phase:group) phase=(1+m.nextRandom())*.005*value(58);
    }
    v.note=key.note;v.velocity=key.velocity;v.channel=key.channel;
    v.pitch=overlap?previous:double(key.note);
    v.released=v.sustained=false;
}
