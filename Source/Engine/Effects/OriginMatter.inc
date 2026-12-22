// One resonating body per MIDI voice, independent of oscillator unison.
// Complex poles stay inside the unit circle even during pitch sweeps.
struct Resonator
{
    struct Mode
    {
        float x=0, y=0, re=0, im=0, send=0, feed=0, rubGain=0, audible=0;
    };
    Mode partial[origin::modes] {};
    int tick=0;
    float mix=0, rub=0;
    unsigned seed=0;
    double plunge=1;
    float process(const float* cfg,const float* mod,double hz,double sr,
                  float velocity,float input,bool released,unsigned key)
    {
        const float target=std::clamp(cfg[0]*.01f+mod[25],0.f,1.f);
        if(!seed)
        {
            seed=key|1u;
            mix=target;
        }
        mix+=.012f*(target-mix);
        const bool start=tick==0;
        if(tick%32==0)
        {
            constexpr double pi=3.141592653589793;
            const int type=std::clamp(int(cfg[1]),0,3);
            const double contact=.035+.93*std::clamp(cfg[4]*.01f+mod[26],0.f,1.f);
            const double hardness=std::clamp(cfg[5]*.01+mod[27]+.32*(velocity-.65),0.,1.);
            const double fundamental=hz*std::exp2((cfg[9]+cfg[11]*plunge)/12.);
            plunge*=std::exp(-32./(.019*sr));
            for(int i=0;i<origin::modes;++i)
            {
                auto& m=partial[i];
                const double ratio=origin::ratios[type][i]*std::sqrt(1.+.000016*cfg[10]*i*(i+2));
                const double f=ratio*fundamental/sr;
                if(f>=.49){m={};continue;}
                const double decay=std::exp(-6907.75528*(1.+cfg[3]*.01*(ratio-1.))/(sr*cfg[2]));
                m.re=float(decay*std::cos(2*pi*f));
                m.im=float(decay*std::sin(2*pi*f));
                m.audible=float(std::min(1.,(.49-f)*20));
                const double shape=std::sin(pi*contact*(i+1));
                m.send=float(shape*std::exp(-.34*(1.-hardness)*(ratio-1.))/std::sqrt(ratio));
                m.feed=float(1.-decay);
                m.rubGain=std::sqrt(m.feed);
            }
        }
        tick=tick==63?32:tick+1;
        seed=1664525u*seed+1013904223u;
        rub+=.22f*(float(seed)/2147483648.f-1-rub);
        const float hit=start?cfg[6]*.012f:0.f;
        const float friction=released?0.f:rub*cfg[7]*.30f;
        const float drive=released?0.f:input*cfg[8]*.035f;
        float sum=0;
        for(auto& m:partial)
        {
            const float x=m.x*m.re-m.y*m.im;
            m.y=m.x*m.im+m.y*m.re;
            m.x=x+m.send*(hit+drive*m.feed+friction*m.rubGain);
            sum+=m.audible*m.y;
        }
        return input+mix*(std::tanh(sum)-input);
    }
};
