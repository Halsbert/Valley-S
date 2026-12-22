#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace valley::origin
{
struct Forge
{
    static constexpr int frames=16, size=2048, bins=48, points=256;
    static constexpr double tau=6.283185307179586;
    struct Frame
    {
        std::array<float,bins> amplitude {}, phase {};
    };
    using Trace=std::array<float,points>;
    std::array<Frame,frames> bank {};

    Forge()
    {
        for(int i=0;i<frames;++i)
            for(int k=0;k<bins;++k)
                bank[i].amplitude[k]=k==0?1.f:float(i)/((frames-1)*(k+1));
    }

    static Frame analyse(const Trace& samples,bool align)
    {
        Frame result;
        for(int k=0;k<bins;++k)
        {
            double sine=0, cosine=0;
            for(int i=0;i<points;++i)
            {
                const double angle=tau*(k+1)*i/points;
                sine+=samples[i]*std::sin(angle);
                cosine+=samples[i]*std::cos(angle);
            }
            result.amplitude[k]=float(2*std::hypot(sine,cosine)/points);
            result.phase[k]=float(std::atan2(cosine,sine));
        }
        if(align && result.amplitude[0]>.0001f)
        {
            const double reference=result.phase[0];
            for(int k=0;k<bins;++k)
                result.phase[k]=float(std::remainder(result.phase[k]-reference*(k+1),tau));
        }
        return result;
    }

    // Audio mode selects the strongest cycle near each time anchor.
    // Table mode preserves phase and reads one complete 2048-sample frame.
    bool load(const std::vector<float>& audio,double period,bool table)
    {
        if(table) period=size;
        if(!std::isfinite(period) || period<4 || period>audio.size() || (table && audio.size()%size!=0))
            return false;
        std::array<Frame,frames> next {};
        float peak=0;
        for(int f=0;f<frames;++f)
        {
            const double t=double(f)/(frames-1);
            double start=table ? std::round(t*(audio.size()/size-1))*size : t*(audio.size()-period);
            if(!table)
            {
                const double span=double(audio.size()-period)/(frames-1);
                double best=-1;
                for(int offset=-8;offset<=8;++offset)
                {
                    const double candidate=std::clamp(t*(audio.size()-period)+offset*span/16,0.,audio.size()-period);
                    double power=0;
                    for(int i=0;i<64;++i)
                    {
                        const float x=audio[size_t(candidate+period*i/64)];
                        power+=x*x;
                    }
                    if(power>best){best=power;start=candidate;}
                }
            }
            Trace wave {};
            for(int i=0;i<points;++i)
            {
                const double pos=start+period*i/points;
                const auto j=size_t(pos);
                wave[i]=audio[j]+float(pos-j)*(audio[std::min(j+1,audio.size()-1)]-audio[j]);
            }
            next[f]=analyse(wave,!table);
            for(float x:next[f].amplitude) peak=std::max(peak,x);
        }
        if(peak<.000001f) return false;
        bank=next;
        return true;
    }

    void deform(int f,bool disperse)
    {
        auto& frame=bank[f];
        for(int k=1;k<bins;++k)
        {
            if(disperse)
                frame.phase[k]=float(std::remainder(frame.phase[k]+.067*k*k,tau));
            else
                frame.amplitude[k]=std::min(1.f,frame.amplitude[k]*float(std::pow(k+1,.18)));
        }
    }

    void bridge()
    {
        for(int f=1;f<frames-1;++f)
        {
            const float t=float(f)/(frames-1);
            for(int k=0;k<bins;++k)
            {
                const auto& a=bank.front();
                const auto& b=bank.back();
                bank[f].amplitude[k]=a.amplitude[k]+t*(b.amplitude[k]-a.amplitude[k]);
                const double delta=std::remainder(double(b.phase[k]-a.phase[k]),tau);
                bank[f].phase[k]=float(std::remainder(a.phase[k]+t*delta,tau));
            }
        }
    }

    // Use the same normalisation for the drawing and the exported frame.
    static void render(const Frame& frame,float* dst)
    {
        std::fill_n(dst,size,0.f);
        for(int k=0;k<bins;++k)
        {
            if(frame.amplitude[k]<.000001f) continue;
            const double step=tau*(k+1)/size;
            const double c=std::cos(step), s=std::sin(step);
            double x=std::cos(frame.phase[k]), y=std::sin(frame.phase[k]);
            for(int i=0;i<size;++i)
            {
                dst[i]+=float(y*frame.amplitude[k]);
                const double temp=x*c-y*s;
                y=y*c+x*s;
                x=temp;
            }
        }
        float peak=.94f;
        for(int i=0;i<size;++i)peak=std::max(peak,std::abs(dst[i]));
        for(int i=0;i<size;++i)dst[i]*=.94f/peak;
    }

    std::vector<float> exportTable() const
    {
        std::vector<float> data(frames*size);
        for(int f=0;f<frames;++f)render(bank[f],data.data()+f*size);
        return data;
    }
};
}
