float renderReactor(Voice& voice,const ReactorConfig& config,const float* rx,double hz)
{
    auto& state=voice.reactor;
    const auto* depth=voice.motion.depth;
    const float index=std::clamp(rx[1]*.01f+depth[28],0.f,1.f);
    const int algorithm=int(rx[5]);
    const double pm=algorithm==1?0.:(algorithm==0?.86:.43);
    const double fm=algorithm==0?0.:(algorithm==1?5.:2.5);
    const float drive=std::clamp(rx[3]+100.f*depth[30],0.f,100.f);
    const float fold=std::clamp(rx[4]*.01f+depth[31],0.f,1.f);
    float gain[8];
    for(int i=0;i<8;++i)
    {
        const auto& op=config.ops[i];
        auto& env=state.envelope[i];
        if(!state.initialised)env=op.attackSeconds>0?float(std::min(1.,voice.age/op.attackSeconds)):1.f;
        else if(voice.age<=op.attackSeconds+1/rate)env=std::min(1.f,env+op.attack);
        else env*=op.release;
        const double rolloff=std::clamp((.48-hz*op.ratio/rate)*12.,0.,1.);
        gain[i]=env*op.level*float(rolloff);
    }
    state.initialised=true;
    float filtered=0;
    for(int step=0;step<2;++step)
    {
        float next[8], sum=0;
        for(int i=0;i<8;++i)
        {
            const auto& op=config.ops[i];
            float modulation=0;
            for(int j=0;j<op.count;++j)
                modulation+=op.weights[j]*state.previous[op.inputs[j]];
            modulation=std::clamp(modulation*index,-2.f,2.f);
            auto& phase=state.phase[i];
            phase+=std::clamp(hz*op.ratio*(1.+fm*modulation)/(2*rate),-.48,.48);
            phase-=std::floor(phase);
            const double angle=phase+pm*modulation;
            next[i]=gain[i]*sineAt(angle-std::floor(angle));
            sum+=next[i]*op.out;
        }
        std::copy_n(next,8,state.previous);
        const float driven=std::tanh(sum*(1.f+.035f*drive));
        const float colour=fold;
        const float sample=colour>0?driven+colour*(std::sin(driven*(1+4*colour))-driven):driven;
        filtered+=.25f*(state.last+sample);
        state.last=sample;
    }
    return filtered;
}
