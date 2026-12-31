#pragma once
#include "MutationDSP.h"
#include <atomic>
#include <memory>
#include <mutex>

namespace valley::mutation
{
// Only prepare and the GUI acquire the mutex. The audio writer owns the active
// buffer until the next prepare. One second of headroom for the GUI snapshot.
class Capture
{
    struct Ring
    {
        explicit Ring (int hz) : rate (hz), frames (size_t (hz)*31) {}
        int rate;
        std::vector<std::array<std::atomic<float>,2>> frames;
        std::atomic<uint64_t> head {0};
    };
    std::mutex guard;
    std::shared_ptr<Ring> active;
protected:
    void allocateCapture (int hz)
    {
        std::lock_guard<std::mutex> g (guard);
        active=std::make_shared<Ring> (hz);
    }
    void captureBlock (const float* l,const float* r,int n)
    {
        auto& b=*active;
        auto at=b.head.load (std::memory_order_relaxed);
        for (int i=0;i<n;++i)
        {
            auto& frame=b.frames[at++%b.frames.size()];
            frame[0].store (l[i],std::memory_order_relaxed);
            frame[1].store (r[i],std::memory_order_relaxed);
        }
        b.head.store (at,std::memory_order_release);
    }
public:
    virtual ~Capture()=default;
    int readCapture (std::vector<float>& left,std::vector<float>& right)
    {
        std::shared_ptr<Ring> b;
        { std::lock_guard<std::mutex> g (guard); b=active; }
        if (!b) return 0;
        const auto end=b->head.load (std::memory_order_acquire);
        const auto n=std::min<uint64_t> (end,uint64_t (30*b->rate));
        if (!n) return 0;
        left.resize (size_t (n)); right.resize (size_t (n));
        for (size_t i=0;i<n;++i)
        {
            const auto& frame=b->frames[(end-n+i)%b->frames.size()];
            left[i]=frame[0].load (std::memory_order_relaxed);
            right[i]=frame[1].load (std::memory_order_relaxed);
        }
        return b->head.load (std::memory_order_acquire)-(end-n)>b->frames.size() ? 0 : b->rate;
    }
};
}
