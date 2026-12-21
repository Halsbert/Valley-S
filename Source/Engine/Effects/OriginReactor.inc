// The previous oversample feeds the entire matrix, including cycles.
struct ReactorVoice
{
    bool initialised=false;
    double phase[8] {};
    float previous[8] {}, envelope[8] {}, mix=0, last=0;
};
struct ReactorConfig
{
    struct Operator
    {
        double ratio=1;
        float level=0, out=0, attack=0, release=1;
        double attackSeconds=0;
        int inputs[8] {}, count=0;
        float weights[8] {};
    };
    Operator ops[8];
    float slew=0;

    void prepare(const float* params,double sr)
    {
        slew=float(1-std::exp(-200./sr));
        for(int i=0;i<8;++i)
        {
            auto& op=ops[i];
            const auto* p=params+origin::operators+6*i;
            op.ratio=p[0]*std::exp2(p[1]/1200.);
            op.level=.01f*p[2];
            op.out=.01f*p[3];
            op.attackSeconds=.001*p[4];
            op.attack=p[4]>0?float(1000./(sr*p[4])):1.f;
            op.release=p[5]>0?float(std::exp(-6907.755/(sr*p[5]))):1.f;
            for(int j=0;j<8;++j)
            {
                const float weight=params[origin::links+8*i+j];
                if(weight==0)continue;
                op.inputs[op.count]=j;
                op.weights[op.count++]=weight*.01f*(i==j?params[origin::reactor+2]*.01f:1.f);
            }
        }
    }
};
