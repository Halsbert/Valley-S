#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace valley::mutation
{
enum Param { fold, feedback, cutoff, down, mix, model, mode, intensity, entropy, speed,
             sync, complexity, gravity, smooth, body, seed, freeze, react, grains, resonance,
             output, lfo, locks, count };
using Patch = std::array<float, count>;
inline float sat (float x) { return x / std::sqrt (1.f + x*x); }
inline float curve (int type, float x)
{
    const float a = std::abs (x);
    switch (type)
    {
        case 0: return std::sin (x);
        case 1: return std::tanh (x + .23f) - .22602835f;
        case 2: return sat (x);
        case 3: return std::tanh (x * (x < 0 ? .68f : 1.24f));
        case 4: return std::atan (1.5f*x)*.68f;
        case 5: return x/(1.f+a);
        case 6: return std::tanh (x + .38f*sat (x)*sat (x));
        case 7: return x / std::sqrt (std::sqrt (1.f+x*x*x*x));
        case 8: return std::clamp (x,-.74f,.95f);
        case 9: return std::copysign (1.f-std::exp (-a),x);
        case 10: return std::sin (2.1f*sat (x));
        case 11: return std::sin (x);
        case 12: return .63661977f*std::asin (std::sin (x));
        case 13: return .55f*std::sin (x)+.45f*sat (x);
        case 14: return sat (x+.72f*std::sin (3.f*x));
        case 15: return std::tanh (x)*std::cos (1.3f*x);
        case 16: return sat (x+.82f*a);
        case 17: return sat (x)*std::abs (sat (x))*1.12f;
        case 18: return sat (x-.32f*std::sin (4.f*x));
        case 19: return std::sin (x+.8f*std::sin (x*2.7f));
        default: return .62f*sat (x)+.38f*std::sin (x*std::abs (sat (x))*3.f);
    }
}
inline float randomBipolar (uint32_t x)
{
    x ^= x>>16; x *= 0x7feb352du; x ^= x>>15; x *= 0x846ca68bu; x ^= x>>16;
    return float (x>>8) / 8388608.f - 1.f;
}

// 8 phases, 24 taps per phase. Both FIRs have a 12-sample group delay.
// Compute only the output samples that survive decimation.
struct Shaper
{
    static constexpr int taps=24, factor=8;
    using Kernel=std::array<std::array<float,taps>,factor>;
    static Kernel coefficients()
    {
        Kernel h {};
        for (int p=0;p<factor;++p)
        {
            float sum=0;
            for (int i=0;i<taps;++i)
            {
                const double t=i+p/8.-12., w=3.141592653589793*t/12.;
                sum += h[p][i]=float ((t==0 ? .92 : std::sin (w*11.04)/(w*12.))*
                                     (.42+.5*std::cos (w)+.08*std::cos (2*w)));
            }
            for (auto& f:h[p]) f/=sum;
        }
        return h;
    }
    Kernel history {};
    float in[taps] {};
    int pos=0;
    float run (float x, const Kernel& h, int type, int old, float blend)
    {
        pos=pos==0 ? taps-1 : pos-1;
        in[pos]=x;
        float result=0;
        for (int p=0;p<factor;++p)
        {
            float v=0;
            for (int i=0;i<taps;++i) v+=h[p][i]*in[(pos+i)%taps];
            float y=curve (type,v);
            if (blend<1) y+=(curve (old,v)-y)*(1-blend);
            history[p][pos]=y;
        }
        for (int p=0;p<factor;++p)
        {
            const auto& line=history[(factor-p)%factor];
            for (int i=0;i<taps;++i)
                result+=h[p][i]*line[(pos+i+(p!=0))%taps];
        }
        return result*.125f;
    }
};

struct Engine
{
    static constexpr int latency=Shaper::taps;
    struct Channel
    {
        Shaper shape;
        float bass=0, air=0, held=0, tone=0, dc=0, high=0, band=0, low=0, sag=0;
        float dry[latency] {}, sub[latency] {};
    };
    Channel lanes[2];
    std::vector<float> memory[2];
    Shaper::Kernel kernel=Shaper::coefficients();
    int lastStyle=-1, lastSeed=-1;
    int write=0, available=0, delay=0, current=-1, old=1;
    uint32_t tick=0, step=0;
    double phase=0, grainPhase=0, oscillator=0;
    float sr=48000, env=0, blend=1, dcPole=0, bassPole=0, topPole=0;
    std::array<float,5> motion {}, target {};
    void reset()
    {
        for (auto& ch:lanes) ch=Channel{};
        lastStyle=lastSeed=-1; write=available=delay=0; tick=step=0; phase=grainPhase=oscillator=0;
        motion={}; target={}; env=0; current=-1; blend=1;
    }
    float pole (float f) const { return 1-std::exp (-6.2831853f*f/sr); }
    void prepare (float sampleRate)
    {
        sr=sampleRate;
        for (auto& m:memory) m.resize (size_t (sr*.6f)+8);
        dcPole=pole (8); bassPole=pole (115); topPole=pole (3600);
        reset();
    }
    float tap (int ch,float samples) const
    {
        const int n=int (samples), size=int (memory[ch].size());
        if (n<1 || n+1>available) return 0;
        const int i=(write+size-n)%size;
        const float a=memory[ch][i];
        return a+(memory[ch][i==0 ? size-1 : i-1]-a)*(samples-n);
    }
    void process (float* L,float* R,int num,const Patch& p,double bpm)
    {
        const int type=int (p[model]), style=int (p[mode]), lock=int (p[locks]);
        if (current!=type) { old=current<0 ? type : current; current=type; blend=old==type ? 1.f : 0.f; }
        constexpr double beats[]={1,.125,.25,.5,1,2,4,8};
        const double hz=p[sync]<.5f ? p[speed] : std::clamp (bpm,30.,320.)/(60*beats[int (p[sync])]);
        const float slew=1.f/(1.f+sr*(.002f+.00004f*p[smooth]*p[smooth]));
        const float amount=style ? .01f*p[intensity]*(1-.009f*p[gravity]) : 0;
        const float out=std::pow (10.f,p[output]*.05f), wet=p[mix]*.01f;
        const float baseCut=p[cutoff], protect=p[body]*.01f;
        const float attack=pole (90), release=pole (2);
        for (int i=0;i<num;++i)
        {
            const float peak=std::max (std::abs (L[i]),std::abs (R[i]));
            env+=(peak-env)*(peak>env ? attack : release);
            if (p[freeze]<.5f)
            {
                if (lastStyle!=style || lastSeed!=int (p[seed]))
                {
                    lastStyle=style; lastSeed=int (p[seed]); phase=0; step=0;
                    target={};
                }
                if (style && (phase==0 || phase>=1))
                {
                    if (phase>=1) { phase-=1; ++step; }
                    const uint32_t key=uint32_t (p[seed])+step*2654435761u;
                    for (int j=0;j<5;++j)
                    {
                        const float r=randomBipolar (key+uint32_t (j)*1493u);
                        target[j]=j>int (p[complexity])-1 ? 0.f :
                            r*(p[entropy]*.01f)+(1.f-p[entropy]*.01f)*float (std::sin (step*1.57+j));
                    }
                }
                if (style) phase+=hz/sr;
                oscillator+=hz/sr; oscillator-=std::floor (oscillator);
                const float wave=float (std::sin (6.283185307*oscillator));
                const float response=p[react]*.01f*std::min (1.f,env*4.f);
                for (int j=0;j<5;++j)
                {
                    float goal=amount*target[j]*(style==1 ? .48f : style==5 ? 1.45f : 1.f);
                    if (j<2) goal+=.01f*p[lfo]*wave+response*(j==0 ? .6f : 1.f);
                    motion[j]+=slew*(((lock>>j)&1 ? 0.f : goal)-motion[j]);
                }
            }
            const float drive=std::exp2 (std::clamp (p[fold]*.054f+motion[0]*2.6f,0.f,6.f));
            const float tonePole=pole (std::min (.44f*sr,baseCut*std::exp2 (motion[1]*2)));
            // Reduce loop gain as the differential gain of the nonlinear stage rises.
            const float regen=std::clamp (.007f*p[feedback]+.28f*motion[2],0.f,.72f)/std::sqrt (drive);
            const float ring=std::clamp (p[resonance]*.01f+std::abs (motion[3])*(style==2 || style==4 ? 1.f : .35f),0.f,.96f);
            const float freq=std::min (.14f*sr,(style==4 ? 1650.f : 520.f)*std::exp2 (motion[1]*1.6f));
            const float f=2*std::sin (3.14159265f*freq/sr);
            const float grain=std::min (.96f,p[grains]*.01f+std::abs (motion[4])*(style==3 || style==6 ? 1.3f : .45f));
            const float t=float (grainPhase), u=t<.5f ? t+.5f : t-.5f;
            const float win=.5f-.5f*std::cos (6.2831853f*t);
            grainPhase+=(style==3 ? 2. : .5)/(.084*sr);
            grainPhase-=std::floor (grainPhase);
            blend=std::min (1.f,blend+100/sr);
            for (int c=0;c<2;++c)
            {
                auto& s=lanes[c];
                float& sample=(c ? R : L)[i];
                const float x=std::clamp (sample,-16.f,16.f);
                const float dry=s.dry[delay], sub=s.sub[delay];
                s.dry[delay]=x;
                s.bass+=bassPole*(x-s.bass); s.sub[delay]=s.bass*protect;
                s.air+=topPole*(x-s.air);
                const float mid=x-s.bass*protect;
                if (tick%uint32_t (std::max (1,int (p[down])))==0)
                    s.held=mid-.32f*(x-s.air);
                const float echo=tap (c,sr*(.119f+.032f*c+.02f*motion[2]));
                const float grainsOut=win*tap (c,sr*(.012f+.084f*t))+(1-win)*tap (c,sr*(.012f+.084f*u));
                const float signal=s.held*(1-.65f*grain)+grainsOut*grain+regen*echo;
                s.sag+=release*(std::abs (signal)-s.sag);
                const float gain=drive/(1+.65f*s.sag);
                float y=s.shape.run (signal*gain,kernel,type,old,blend)/std::sqrt (gain);
                s.dc+=dcPole*(y-s.dc); y-=s.dc;
                s.tone+=tonePole*(y-s.tone);
                s.low+=f*s.band;
                s.band+=f*(s.tone-s.low-(.82f-.70f*ring)*s.band);
                y=s.tone+.33f*ring*s.band;
                s.high+=bassPole*(y-s.high);
                y-=s.high*protect*.70f;
                memory[c][write]=sat (y)*std::min (1.f,env*50.f);
                const float v=(sub+y)*out;
                const float safe=std::abs (v)<.88f ? v : std::copysign (.88f+.10f*sat ((std::abs (v)-.88f)*10),v);
                sample=dry+(safe-dry)*wet;
            }
            delay=(delay+1)%latency;
            write=(write+1)%int (memory[0].size());
            available=std::min (available+1,int (memory[0].size()));
            ++tick;
        }
    }
};
}
