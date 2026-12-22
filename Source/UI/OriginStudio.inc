static bool writeOriginWav(const juce::File& file,const std::vector<float>& samples,int sr)
{
        juce::MemoryOutputStream wav;
        const int bytes=int(samples.size())*3;
        wav.write("RIFF",4);wav.writeInt(36+bytes+(bytes&1));wav.write("WAVEfmt ",8);wav.writeInt(16);
        wav.writeShort(1);wav.writeShort(1);wav.writeInt(sr);wav.writeInt(sr*3);
        wav.writeShort(3);wav.writeShort(24);wav.write("data",4);wav.writeInt(bytes);
        for(float x:samples)
        {
            const unsigned v=unsigned(juce::roundToInt(juce::jlimit(-1.f,1.f,x)*8388607.f));
            for(int shift:{0,8,16})wav.writeByte(char(v>>shift));
        }
        if(bytes&1)wav.writeByte(0);
        return file.replaceWithData(wav.getData(),wav.getDataSize());
}

juce::TextButton frameA {"Ciclo A"}, frameB {"Ciclo B"}, tableSave {"Crear tabla"};
juce::TextButton record {"Grabar 4 s"}, useRecording {"Usar toma"}, patchSave {"Guardar"}, patchOpen {"Abrir"};
std::array<float,64> frames[2] {};
int selectedFrame=0;

void choosePatch(bool saving)
{
    chooser=std::make_unique<juce::FileChooser>("Origin",juce::File{},"*.origin");
    const auto flags=saving ? juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting
                            : juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles;
    chooser->launchAsync(flags,[weak=juce::Component::SafePointer<OriginPage>(this),saving](const juce::FileChooser& dialog)
    {
        if(!weak || dialog.getResult()==juce::File{})return;
        auto& synth=weak->engine;
        if(saving)
        {
            auto path=dialog.getResult();
            if(!path.hasFileExtension("origin"))path=path.getNonexistentSibling().withFileExtension("origin");
            if(path!=dialog.getResult())path=path.getNonexistentSibling();
            juce::XmlElement xml("OriginPatch");
            for(int i=0;i<synth.getNumParams();++i)
                xml.setAttribute(synth.getSpecs()[size_t(i)].id,double(synth.getParam(i).getCurrentValue()));
            xml.setAttribute("originFile",synth.state.getProperty("originFile").toString());
            weak->patchSave.setButtonText(xml.writeTo(path)?"Guardado":"Error");
        }
        else
        {
            const auto path=dialog.getResult();
            if(path.getSize()>1024*1024)return;
            auto xml=juce::XmlDocument::parse(path);
            if(!xml || !xml->hasTagName("OriginPatch")) { weak->patchOpen.setButtonText("Error");return; }
            std::vector<float> values;
            for(const auto& spec:synth.getSpecs())
            {
                const auto x=xml->getDoubleAttribute(spec.id,spec.def);
                if(!std::isfinite(x) || x<spec.min || x>spec.max)
                {
                    weak->patchOpen.setButtonText("Error");
                    return;
                }
                values.push_back(float(x));
            }
            const auto source=xml->getStringAttribute("originFile");
            if(source.isNotEmpty() && (!juce::File::isAbsolutePath(source) || !synth.importSource(juce::File(source))))
            {
                weak->patchOpen.setButtonText("Sin audio");
                return;
            }
            if(source.isEmpty())synth.clearOriginSource();
            synth.getUndoManager()->beginNewTransaction("Origin preset");
            for(int i=0;i<synth.getNumParams();++i)
                synth.getParam(i).setParameter(values[size_t(i)],juce::sendNotificationSync);
            synth.state.setProperty("originSoundName",path.getFileNameWithoutExtension(),synth.getUndoManager());
            weak->patchOpen.setButtonText("Abrir");
        }
    });
}

void saveSource(bool table)
{
    chooser=std::make_unique<juce::FileChooser>("Origin WAV",juce::File{},"*.wav");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting,
        [weak=juce::Component::SafePointer<OriginPage>(this),table](const juce::FileChooser& dialog)
    {
        if(!weak || dialog.getResult()==juce::File{})return;
        auto file=dialog.getResult();
        if(!file.hasFileExtension("wav"))file=file.withFileExtension("wav").getNonexistentSibling();
        std::vector<float> samples;
        int sr=48000;
        if(table)
        {
            samples.resize(16*2048);
            for(int frame=0;frame<16;++frame)
            {
                auto* cycle=samples.data()+2048*frame;
                float average=0;
                for(int i=0;i<2048;++i)
                {
                    auto read=[&](int side)
                    {
                        const auto& points=weak->frames[side];
                        const int j=i/32;
                        return points[size_t(j)]+(points[size_t((j+1)%64)]-points[size_t(j)])*(i%32)/32.f;
                    };
                    cycle[i]=read(0)*(1-frame/15.f)+read(1)*frame/15.f;
                    average+=cycle[i]/2048;
                }
                for(int i=0;i<2048;++i)cycle[i]=(cycle[i]-average)*.5f;
            }
        }
        else if(!weak->engine.copyOriginTake(samples,sr))return;
        if(!writeOriginWav(file,samples,sr) || !weak->engine.importSource(file))
        {
            weak->tableSave.setButtonText("Error WAV");
            return;
        }
        weak->engine.getUndoManager()->beginNewTransaction("Origin audio");
        weak->write(6,table?6.f:5.f);
        weak->write(10,0);
        weak->tableSave.setButtonText("Crear tabla");
    });
}

void drawCycle(const juce::MouseEvent& e)
{
    auto area=plot.toFloat().reduced(12,9);
    auto& points=frames[selectedFrame];
    int k=juce::jlimit(0,63,juce::roundToInt(64*(e.position.x-area.getX())/area.getWidth()));
    float v=juce::jlimit(-1.f,1.f,2*(area.getCentreY()-e.position.y)/area.getHeight());
    if(lastNode>=0 && lastNode!=k)
        for(int i=std::min(lastNode,k);i<=std::max(lastNode,k);++i)
            points[size_t(i)]=lastValue+(v-lastValue)*(i-lastNode)/(k-lastNode);
    points[size_t(k)]=v;lastNode=k;lastValue=v;repaint(plot);
}
