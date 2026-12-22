static bool parseScale(const juce::File& file,std::array<float,128>& cents)
{
    juce::StringArray lines;
    for(auto line:juce::StringArray::fromLines(file.loadFileAsString()))
    {
        line=line.upToFirstOccurrenceOf("!",false,false).trim();
        if(line.isNotEmpty()) lines.add(line);
    }
    if(lines.size()<3) return false;
    const int count=lines[1].getIntValue();
    if(count<1 || count>512 || lines.size()<count+2) return false;
    std::vector<double> degrees {0.0};
    for(int i=0;i<count;++i)
    {
        auto word=lines[i+2].upToFirstOccurrenceOf(" ",false,false).trim();
        double v=word.getDoubleValue();
        if(word.containsChar('/') || !word.containsChar('.'))
        {
            double divisor=word.containsChar('/')?word.fromFirstOccurrenceOf("/",false,false).getDoubleValue():1.;
            if(divisor<=0 || v<=0) return false;
            v=1200*std::log2(v/divisor);
        }
        if(!std::isfinite(v) || v<=degrees.back()) return false;
        degrees.push_back(v);
    }
    for(int note=0;note<128;++note)
    {
        const int relative=note-69;
        const int octave=int(std::floor(double(relative)/count));
        double correction=degrees[size_t(relative-octave*count)]+octave*degrees.back()-100*relative;
        if(std::abs(correction)>9600) return false;
        cents[size_t(note)]=float(correction);
    }
    return true;
}
void tune(const std::array<float,128>& cents)
{
    engine.getUndoManager()->beginNewTransaction("Origin Scala");
    for(int i=0;i<128;++i) write(origin::tuning+i,cents[size_t(i)]);
}
void chooseScale()
{
    chooser=std::make_unique<juce::FileChooser>("Scala",juce::File{},"*.scl");
    chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
        [weak=juce::Component::SafePointer<OriginPage>(this)](const juce::FileChooser& dialog)
        {
            if(!weak || !dialog.getResult().existsAsFile())return;
            std::array<float,128> result {};
            const bool valid=parseScale(dialog.getResult(),result);
            if(valid)weak->tune(result);
            weak->scaleButton.setButtonText(valid?"Scala OK":"Error .scl");
        });
}
using Patch=std::array<float,origin::end>;
Patch readPatch()
{
    Patch result {};
    for(int i=0;i<origin::end;++i)result[size_t(i)]=engine.getParam(i).getCurrentValue();
    return result;
}
void morph(float x,float y)
{
    for(int i=0;i<origin::end;++i)
    {
        if(i>=origin::tuning && i<origin::spectrum) continue;
        const size_t k=size_t(i);
        const auto& spec=engine.getSpecs()[k];
        float v=(1-y)*((1-x)*corners[0][k]+x*corners[1][k])+y*((1-x)*corners[2][k]+x*corners[3][k]);
        if(spec.unit==fx::Unit::choice || spec.unit==fx::Unit::bits)
            v=corners[size_t((x>.5f?1:0)+(y>.5f?2:0))][k];
        if(std::abs(engine.getParam(i).getCurrentValue()-v)>.0001f)
            engine.getParam(i).setParameter(v,juce::sendNotificationSync);
    }
    morphX=x;morphY=y;
}
void vary()
{
    engine.getUndoManager()->beginNewTransaction("Origin variacion");
    for(int i:{1,2,3,4,10,16,22,24,25,26,28,34,37,38,39,49,56,61,67,73,170,171,182})
    {
        auto& param=engine.getParam(i);
        float change=(juce::Random::getSystemRandom().nextFloat()-.5f)*.24f;
        write(i,param.valueRange.convertFrom0to1(juce::jlimit(0.f,1.f,param.getCurrentNormalisedValue()+change)));
    }
}
