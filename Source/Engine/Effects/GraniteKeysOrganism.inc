// Lorenz attractor and three damped followers. Advance on a 32-sample clock.
struct Organism
{
    struct Point { double x=1, y=2, z=20; };
    Point state;
    float position[3] {}, velocity[3] {};
    int clock=0;
    bool started=false;

    void advance(const float* cfg,double sampleRate,float variation)
    {
        clock=(clock+1)%32;
        if(clock!=1) return;
        if(!started)
        {
            state.x+=variation*6;
            state.y-=variation*4;
            started=true;
        }
        const double seconds=32./sampleRate;
        const double speed=cfg[1]*(1.+variation*.07);
        const double rho=24.+.12*cfg[2];
        const int steps=std::max(1,int(std::ceil(seconds*speed/.005)));
        const double dt=seconds*speed/steps;
        auto move=[rho](Point p,Point at,double h)
        {
            return Point{p.x+h*10*(at.y-at.x),
                         p.y+h*(at.x*(rho-at.z)-at.y),
                         p.z+h*(at.x*at.y-(8./3.)*at.z)};
        };
        for(int i=0;i<steps;++i)
            state=move(state,move(state,state,.5*dt),dt);

        const double targets[]={state.x/15.,state.y/20.,(state.z-rho+2.)/15.};
        const float h=float(seconds*6.28318530718*1000./cfg[3]);
        const float damping=2.f-.016f*cfg[4];
        for(int i=0;i<3;++i)
        {
            const float force=float(targets[i])-position[i]-damping*velocity[i];
            velocity[i]+=h*force;
            position[i]+=h*velocity[i];
        }
    }
};
