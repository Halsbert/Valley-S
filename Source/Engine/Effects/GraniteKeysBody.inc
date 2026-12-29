// Complementary bands. Only the difference between processed and dry
// mids/highs is high-passed, preserving the original tone at zero drive.
struct BodyStage
{
    struct Lane
    {
        float low=0, highSplit=0, previousMid=0, previousHigh=0;
        float midDC=0, highDC=0, midHistory=0, highHistory=0;
    } lanes[2];
    float mix=0, listen[5] {1,0,0,0,0};
    float lowCoeff=0, highCoeff=0, slew=0, subGain=1, bassGain=1, trebleGain=1, trim=1;
    float drive=0, bias=0, fold=0, air=0, target=0;
    int solo=0;
    bool initialised=false;
    float peaks[3] {};

    void configure(const float* p,double sr)
    {
        auto coefficient=[sr](float hz){return float(1-std::exp(-6.28318530718*hz/sr));};
        auto gain=[](float db){return std::exp2(db/6.0206f);};
        lowCoeff=coefficient(p[0]);
        highCoeff=coefficient(p[6]);
        slew=coefficient(25);
        subGain=gain(p[1]);
        bassGain=gain(p[2]);
        drive=p[3]*.01f;
        bias=p[4]*.005f;
        fold=p[5]*.01f;
        air=p[7]*.01f;
        trebleGain=gain(p[8]);
        target=p[9]*.01f;
        solo=std::clamp(int(p[10]),0,4);
        trim=gain(p[11]);
        if(!initialised)
        {
            mix=target;
            for(int i=0;i<5;++i)listen[i]=i==solo?1.f:0.f;
            initialised=true;
        }
        for(auto& peak:peaks)peak=0;
    }
    void advance()
    {
        if(mix==target && listen[solo]==1.f)return;
        mix+=slew*(target-mix);
        if(std::abs(mix-target)<.000001f)mix=target;
        for(int i=0;i<5;++i)
        {
            const float goal=i==solo?1.f:0.f;
            listen[i]+=slew*(goal-listen[i]);
            if(std::abs(goal-listen[i])<.000001f)listen[i]=goal;
        }
    }
    // Two nonlinear evaluations per sample, triangular decimation.
    static float residual(float input,float& previous,float& history,float amount,float offset,float folding)
    {
        auto delta=[=](float x)
        {
            float y=x;
            if(amount>0)
            {
                const float push=1+amount*8;
                const float bent=std::tanh(x*push+offset)-std::tanh(offset);
                y+=amount*(bent/(1+amount*2.7f)-x);
            }
            if(folding>0)y+=folding*(.32f*std::sin(y*(3.125f+folding*14))-y);
            return y-x;
        };
        const float half=delta(.5f*(previous+input));
        const float now=delta(input);
        previous=input;
        const float result=.25f*(history+2*half+now);
        history=now;
        return result;
    }
    float render(int channel,float tone,float sub,float volume)
    {
        auto& lane=lanes[channel];
        lane.low+=lowCoeff*(tone-lane.low);
        lane.highSplit+=highCoeff*(tone-lane.highSplit);
        const float mid=lane.highSplit-lane.low;
        const float high=tone-lane.highSplit;
        const float bass=lane.low*bassGain+sub*subGain;
        const float dry=std::tanh(volume*(sub+tone));
        if(mix==0 && listen[0]==1)
        {
            lane.previousMid=mid;
            lane.previousHigh=high;
            lane.midHistory=lane.highHistory=lane.midDC=lane.highDC=0;
            measure(bass,mid,high);
            return dry;
        }
        const float grit=residual(mid,lane.previousMid,lane.midHistory,drive,bias,fold);
        const float edge=residual(high,lane.previousHigh,lane.highHistory,air,0,0);
        lane.midDC+=lowCoeff*(grit-lane.midDC);
        lane.highDC+=highCoeff*(edge-lane.highDC);
        const float body=mid+(grit-lane.midDC);
        const float top=(high+(edge-lane.highDC))*trebleGain;
        measure(bass,body,top);
        const float level=trim*volume;
        const float wet=std::tanh(level*(bass+body+top));
        const float full=dry+mix*(wet-dry);
        if(listen[0]==1)return full;
        return listen[0]*full+listen[1]*std::tanh(level*bass)+listen[2]*std::tanh(level*body)
               +listen[3]*std::tanh(level*top)+listen[4]*std::tanh(level*sub*subGain);
    }
    void measure(float bass,float mid,float high)
    {
        peaks[0]=std::max(peaks[0],std::abs(bass));
        peaks[1]=std::max(peaks[1],std::abs(mid));
        peaks[2]=std::max(peaks[2],std::abs(high));
    }
} bodyStage;
