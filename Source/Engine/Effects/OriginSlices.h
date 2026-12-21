#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace valley::origin
{
    // Offline edit. The original source stays unchanged. All operations keep the
    // duration of the selected region, including repeats inside each slice.
    struct SliceEdit
    {
        double left=0, right=1;
        int count=8, order=0, repeats=1, reverse=0;
        unsigned seed=1;
        float fadeMs=3;

        std::vector<float> render(const std::vector<float>& data,int sr) const
        {
            if(sr<8000 || sr>384000 || data.empty() || !std::isfinite(left) || !std::isfinite(right)
                || !std::isfinite(fadeMs))return {};
            const int size=int(std::min(data.size(),size_t(20*sr)));
            const int a=int(std::round(std::clamp(left,0.,1.)*size));
            const int n=int(std::round(std::clamp(right,0.,1.)*size))-a;
            const int pieces=std::clamp(count,1,32), taps=std::clamp(repeats,1,8);
            if(n<16*pieces*taps)return {};
            int sequence[32] {};
            unsigned state=seed;
            for(int i=0;i<pieces;++i)
            {
                sequence[i]=i;
                if(order==1) sequence[i]=pieces-1-i;
                if(order==2) sequence[i]=(i%2==0?i/2:pieces-1-i/2);
                if(order==3)
                {
                    state=state*1664525u+1013904223u;
                    std::swap(sequence[i],sequence[(state>>8)%unsigned(i+1)]);
                }
            }
            std::vector<float> result(size_t(n),0.f);
            for(int i=0;i<pieces;++i)
            {
                const int start=i*n/pieces, end=(i+1)*n/pieces;
                const int source=a+sequence[i]*n/pieces, stop=a+(sequence[i]+1)*n/pieces;
                const bool backward=reverse==1 || (reverse==2 && (i&1));
                for(int k=0;k<taps;++k)
                {
                    const int pos=start+(end-start)*k/taps;
                    const int len=start+(end-start)*(k+1)/taps-pos;
                    const int edge=std::min(len/2,int(sr*.001*std::clamp(fadeMs,0.f,50.f)));
                    for(int j=0;j<len;++j)
                    {
                        const int d=std::min(j,len-1-j);
                        const float env=d<edge ? float(.5-.5*std::cos(3.141592653589793*d/edge)):1.f;
                        const int idx=backward?std::max(source,stop-1-j):std::min(stop-1,source+j);
                        const float sample=data[size_t(idx)];
                        result[size_t(pos+j)]=std::isfinite(sample)?sample*env:0.f;
                    }
                }
            }
            return result;
        }
    };
}
