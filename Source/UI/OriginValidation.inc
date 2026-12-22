// Included from DeviceRack.cpp so the test drives the same preset and A/B
// callbacks as the editor. Only used by --origin-test with a virtual driver.
struct OriginValidation final : private juce::Timer
{
    AudioEngine& audio;
    VirtualAudioDriver& driver;
    std::function<void(bool)> done;
    std::unique_ptr<DeviceRack> rack;
    std::unique_ptr<DeviceRack::Box> box;
    std::unique_ptr<OriginPage> panel;
    std::vector<fx::Effect*> instruments;
    int count=1, actions=0;
    enum class Phase { warmup, play, changes, reopened };
    Phase phase=Phase::warmup;
    double start=0, cpu=0;
    bool ok=true;
    float minCut=20000, maxCut=0;

    OriginValidation(AudioEngine& a, VirtualAudioDriver& d, std::function<void(bool)> callback)
        : audio(a), driver(d), done(std::move(callback))
    {
        startTimer(100);
    }

    void releaseEditor()
    {
        panel.reset();
        box.reset();
        rack.reset();
        instruments.clear();
    }

    void attach(fx::Effect& instrument)
    {
        rack=std::make_unique<DeviceRack>(audio);
        box=std::make_unique<DeviceRack::Box>(*rack,instrument,false);
        panel=std::make_unique<OriginPage>(audio,instrument,box->presets);
    }

    bool build()
    {
        releaseEditor();
        audio.newProject();
        audio.setBpm(140);
        auto& tempo=audio.getEdit().tempoSequence;
        const int sounds[]={29,30,31,26,27,28,24,16};
        for(int i=0;i<count;++i)
        {
            auto* track=audio.addInstrumentTrack();
            if(!track)return false;
            auto* synth=dynamic_cast<fx::Effect*>(audio.setNativeInstrument(*track,"valleyOrigin"));
            if(!synth)return false;
            instruments.push_back(synth);
            if(i==0)
            {
                attach(*synth);
                panel->entries[28]->onClick();
                panel->switchSound(true);
                panel->entries[25]->onClick();
                panel->switchSound(false);
            }
            else
            {
                DeviceRack::Box preset(*rack,*synth,false);
                preset.presets.setSelectedId(sounds[i],juce::sendNotificationSync);
            }
            auto clip=track->insertMIDIClip("Origin validation",tempo.toTime(te::BeatRange(
                te::BeatPosition(),te::BeatDuration::fromBeats(64))),nullptr);
            if(!clip)return false;
            for(int beat=0;beat<64;++beat)
                clip->getSequence().addNote(50+i*2+(beat%3)*3,te::BeatPosition::fromBeats(beat),
                    te::BeatDuration::fromBeats(.85),78,0,nullptr);
            auto& curve=synth->getParam(24).getCurve();
            for(int point=0;point<=64;++point)
                curve.addPoint(tempo.toTime(te::BeatPosition::fromBeats(point*.5)),
                               point%2 ? 3100.f : 320.f,0.f,nullptr);
        }
        minCut=20000;
        maxCut=0;
        actions=0;
        audio.getTransport().setPosition(te::TimePosition());
        audio.getTransport().play(false);
        phase=Phase::warmup;
        start=now();
        return true;
    }

    static double now(){return juce::Time::getMillisecondCounterHiRes()*.001;}

    void measure(Phase next)
    {
        phase=next;
        driver.getStats(true);
        cpu=getProcessCpuSeconds();
        start=now();
    }

    void report(const char* label)
    {
        const auto stats=driver.getStats(false);
        const auto cores=(getProcessCpuSeconds()-cpu)/std::max(.001,now()-start);
        std::cout<<"ORIGIN_METRIC buffer="<<driver.getBlockSize()<<" instances="<<count<<" phase="<<label
                 <<" blocks="<<stats.blocks<<" load="<<stats.averageLoad()<<" worst="<<stats.maxLoad
                 <<" late="<<stats.overruns<<" invalid="<<stats.badBlocks<<" peak="<<stats.peak
                 <<" cores="<<cores<<" cutoffRange="<<maxCut-minCut<<" changes="<<actions<<std::endl;
        if(stats.blocks==0 || stats.badBlocks || stats.peak<.00001 || !audio.getTransport().isPlaying())ok=false;
        if(phase==Phase::play && maxCut-minCut<100)ok=false;
    }

    bool reopen()
    {
        const auto file=juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getNonexistentChildFile("OriginValidation",projectExtension,false);
        if(!te::EditFileOperations(audio.getEdit()).writeToFile(file,false))return false;
        const auto alternate=panel->engine.state.getProperty("originAlternate").toString();
        const auto expected=panel->readPatch();
        releaseEditor();
        if(!audio.openProject(file))return false;
        for(auto* track:audio.getTracks())
        {
            auto* synth=dynamic_cast<fx::Effect*>(AudioEngine::getInstrumentOf(*track));
            if(!synth || synth->getNumParams()!=origin::end)continue;
            if(synth->getParam(24).getCurve().getNumPoints()!=65)return false;
            instruments.push_back(synth);
            if(synth->state.getProperty("originAlternate").toString()==alternate && alternate.isNotEmpty())
                attach(*synth);
        }
        if(int(instruments.size())!=count || !panel)return false;
        const auto actual=panel->readPatch();
        int mismatches=0;
        for(int i=0;i<origin::end;++i)
            if(i!=24 && std::abs(actual[size_t(i)]-expected[size_t(i)])>.0001f)++mismatches;
        std::cout<<"ORIGIN_REOPEN instances="<<count<<" points=65 differences="<<mismatches<<std::endl;
        if(mismatches)return false;
        audio.getTransport().setPosition(te::TimePosition());
        audio.getTransport().play(false);
        measure(Phase::reopened);
        return true;
    }

    void finish(bool success)
    {
        stopTimer();
        audio.getTransport().stop(false,false);
        releaseEditor();
        std::cout<<(success?"ORIGIN_OK":"ORIGIN_FAILED")<<" buffer="<<driver.getBlockSize()
                 <<" instances="<<count<<std::endl;
        done(success);
    }

    void timerCallback() override
    {
        if(!panel){if(!build())finish(false);return;}
        const double elapsed=now()-start;
        if(phase==Phase::warmup)
        {
            if(elapsed>=1.5)measure(Phase::play);
            return;
        }
        const float cutoff=instruments.back()->getParam(24).getCurrentValue();
        minCut=std::min(minCut,cutoff);
        maxCut=std::max(maxCut,cutoff);
        if(phase==Phase::play && elapsed>=5)
        {
            report("play");
            measure(Phase::changes);
        }
        else if(phase==Phase::changes)
        {
            if(actions<16 && elapsed>=actions*.25)
            {
                if(actions%2==0)panel->switchSound(!panel->onB());
                else panel->entries[23+(actions/2)]->onClick();
                ++actions;
            }
            if(elapsed<5)return;
            report("switch");
            if(actions!=16)ok=false;
            audio.getTransport().stop(false,false);
            if(count==4){if(!reopen())finish(false);return;}
            if(count==8){finish(ok);return;}
            count=4;
            if(!build())finish(false);
        }
        else if(phase==Phase::reopened && elapsed>=3)
        {
            report("reopened");
            audio.getTransport().stop(false,false);
            count=8;
            if(!build())finish(false);
        }
    }
};

std::shared_ptr<void> validateOrigin(AudioEngine& audio,VirtualAudioDriver& driver,std::function<void(bool)> done)
{
    return std::make_shared<OriginValidation>(audio,driver,std::move(done));
}
