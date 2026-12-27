#include "KickSamples.h"

namespace valley::kick
{
SampleStore& SampleStore::get()
{
    static SampleStore store;
    return store;
}

juce::File SampleStore::getFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (appFolderName()).getChildFile ("Muestras");
}

juce::File SampleStore::projectSamples (const juce::File& project)
{
    if (project == juce::File())
        return {};

    return project.getParentDirectory().getChildFile (project.getFileNameWithoutExtension() + " - Audio").getChildFile ("Muestras");
}

/** Los identificadores pueden venir de un proyecto de otra persona: nunca se usan tal cual como ruta. */
juce::String SampleStore::fileName (const juce::String& id)
{
    if (id.length() <= 64 && id.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"))
        return id + ".wav";

    return "x" + juce::String::toHexString (id.hashCode64()) + ".wav";
}

juce::File SampleStore::find (const juce::String& id, const juce::File& projectFolder) const
{
    if (id.isEmpty())
        return {};

    for (auto& folder : { projectFolder, getFolder() })
        if (folder != juce::File())
            if (const auto f = folder.getChildFile (fileName (id)); f.existsAsFile())
                return f;

    return {};
}

std::shared_ptr<const Sample> SampleStore::load (const juce::String& id, const juce::File& projectFolder)
{
    if (const auto it = loaded.find (id); it != loaded.end())
        if (auto s = it->second.lock())
            return s;

    const auto file = find (id, projectFolder);

    if (file == juce::File())
        return {};

    auto s = std::make_shared<Sample>();

    if (! clipaudio::readWav (file, s->L, s->R, s->sr))
        return {};

    measure (*s);
    loaded[id] = s;
    return s;
}

bool SampleStore::add (const juce::String& id, std::vector<float> left, std::vector<float> right, double sampleRate, double limit)
{
    if (id.isEmpty() || left.empty() || ! (sampleRate > 0) || (! right.empty() && right.size() != left.size()))
        return false;

    const auto longest = (size_t) std::llround (limit * sampleRate);

    for (auto* channel : { &left, &right })
    {
        if (channel->size() > longest)
            channel->resize (longest);

        for (auto& x : *channel)
            if (! std::isfinite (x)) x = 0;
    }

    auto s = std::make_shared<Sample>();
    s->L = std::move (left);
    s->R = std::move (right);
    s->sr = sampleRate;
    measure (*s);

    const auto file = getFolder().getChildFile (fileName (id));
    const bool saved = file.existsAsFile() || clipaudio::writeWav (file, s->L, s->R, s->sr);

    if (! saved)
        unsaved[id] = s;                                // que suene al menos mientras Valley esté abierto

    loaded[id] = s;
    ++revision;
    return saved;
}

int SampleStore::copyTo (const juce::File& projectFolder, const juce::StringArray& ids)
{
    int failed = 0;

    for (auto& id : ids)
    {
        const auto target = projectFolder.getChildFile (fileName (id));

        if (target.existsAsFile())
            continue;

        if (const auto source = find (id, {}); source != juce::File())
            failed += projectFolder.createDirectory().wasOk() && source.copyFileTo (target) ? 0 : 1;
        else if (const auto it = loaded.find (id); it != loaded.end() && ! it->second.expired())
        {
            // Solo estaba en la carpeta del proyecto anterior (guardar como) o no se pudo escribir
            const auto s = it->second.lock();
            failed += clipaudio::writeWav (target, s->L, s->R, s->sr) ? 0 : 1;
        }
        else
            ++failed;
    }

    return failed;
}

//==============================================================================
juce::String withSampleLayer (const juce::String& kickJson, const juce::String& sampleId, const juce::String& name, bool caja)
{
    Kick k;
    const auto text = kickJson.toStdString();

    if (! parseKick (text, k))
        return {};

    int id = 1;

    for (auto& p : k.parts)
        id = std::max (id, p.id + 1);

    // Los valores de fábrica de una capa: B.PART, B.newPart y B.COLOR
    std::string part = "{\"vol\":-3,";
    if (caja) part += "\"vel\":1,";
    part += "\"pit\":0,\"str\":1,\"off\":0,\"fi\":0,\"end\":2,\"fo\":6,\"fs\":0,\"id\":" + std::to_string (id)
          + ",\"type\":\"muestra\",\"mute\":false,\"solo\":false,\"lock\":false,\"kt\":true,\"pol\":1,"
            "\"p\":{\"ini\":0,\"gan\":0,\"afinar\":0,\"rev\":0,\"norm\":1},"
            "\"c\":{\"eF\":800,\"eG\":0,\"dM\":0,\"dD\":0,\"dX\":1,\"hp\":10,\"lp\":20000},"
            "\"smp\":{\"id\":" + juce::JSON::toString (juce::var (sampleId), true).toStdString()
          + ",\"name\":" + juce::JSON::toString (juce::var (name), true).toStdString() + "}}";

    // Dónde acaba la lista «parts» del bombo (y no otra que se llame igual más adentro)
    int depth = 0;
    std::string key, last;
    size_t end = std::string::npos;
    bool inParts = false, empty = true;

    for (size_t i = 0; i < text.size() && end == std::string::npos; ++i)
    {
        const char ch = text[i];

        if (inParts && depth == 2 && ch != ']' && (unsigned char) ch > ' ')
            empty = false;

        if (ch == '"')
        {
            const size_t from = ++i;
            while (i < text.size() && text[i] != '"') i += text[i] == '\\' ? 2 : 1;
            last = i <= text.size() ? text.substr (from, i - from) : std::string();
        }
        else if (ch == ':')                             { if (depth == 1) key = last; }
        else if (ch == '{' || ch == '[')
        {
            ++depth;
            if (ch == '[' && depth == 2 && key == "parts") inParts = true;
        }
        else if (ch == '}' || ch == ']')
        {
            if (inParts && depth == 2) end = i;
            --depth;
        }
    }

    if (end == std::string::npos)
        return {};

    return juce::String::fromUTF8 ((text.substr (0, end) + (empty ? "" : ",") + part + text.substr (end)).c_str());
}
}
