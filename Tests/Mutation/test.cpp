#include "../../Source/Engine/Effects/MutationCapture.h"
#include <cassert>
#include <cstdio>
#include <chrono>
using namespace valley::mutation;
Patch defaults {23,19,2850,1,53,1,0,65,75,2,4,5,14,31,85,137,0,0,0,7,0,0,0};
struct TestCapture : Capture { using Capture::captureBlock; using Capture::allocateCapture; };
int main()
{
    TestCapture cap;
    cap.allocateCapture (100);
    std::vector<float> a(4000),b(4000);
    for (int i=0;i<4000;++i) a[i]=float(i);
    cap.captureBlock (a.data(),b.data(),4000);
    assert (cap.readCapture (a,b)==100 && a.size()==3000 && a[0]==1000 && a.back()==3999);
    auto start=std::chrono::steady_clock::now();
    for (float sr:{44100.f,48000.f,96000.f,192000.f})
    {
        Engine e; e.prepare (sr);
        for (int modelNo=1;modelNo<=20;++modelNo)
        {
            auto p=defaults;
            p[model]=float(modelNo); p[mode]=float(modelNo%7);
            p[feedback]=90; p[resonance]=100; p[grains]=85;
            p[mix]=100; p[fold]=100; p[valley::mutation::sync]=1; p[intensity]=100;
            const int n=24000;
            std::vector<float> x(n),y(n),ref;
            for (int block:{257,32})
            {
                e.reset();
                for (int j=0;j<n;++j) { x[j]=randomBipolar (j)*2; y[j]=-x[j]; }
                for (int j=0;j<n;j+=block) e.process (&x[j],&y[j],std::min(n-j,block),p,174);
                for (int j=0;j<n;++j) assert (std::abs(x[j])<=.981f && std::abs(y[j])<=.981f);
                if (block==257) ref=x; else assert (x==ref);
            }
        }
        e.reset();
        auto p=defaults; p[mix]=0;
        float x[128]{1},y[128]{};
        e.process (x,y,128,p,120);
        for (int i=0;i<128;++i) assert (x[i]==(i==Engine::latency ? 1.f : 0.f));
    }
    std::printf ("OK: %.2f seconds for 3.84M stereo frames\n",std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());
}
