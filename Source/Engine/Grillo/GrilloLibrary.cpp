#include "GrilloLibrary.h"
#include "GrilloSamples.h"
#include "BinaryData.h"

namespace valley::grillo
{
namespace
{
    const juce::String factoryPrefix ("fabrica-");

    const json::Value& demoFile()
    {
        static const json::Value root = []
        {
            json::Value v;
            json::parse (std::string (BinaryData::GrilloDemo_json, (size_t) BinaryData::GrilloDemo_jsonSize), v);
            return v;
        }();

        return root;
    }

    juce::String text (const json::Value* v)            { return v != nullptr ? utf8 (toText (*v)) : juce::String(); }

    /** Un WAV en coma flotante dañado puede traer infinitos y valores no válidos. */
    void clean (Sample& s)
    {
        for (auto* channel : { &s.left, &s.right })
            for (auto& x : *channel)
                if (! std::isfinite (x)) x = 0;
    }
}

Library& Library::get()
{
    static Library library;
    return library;
}

Library::Library()
{
    if (auto* list = demoFile().get ("samples"); list != nullptr)
        for (auto& s : list->arr)
            factory[utf8 (s.stringOr ("id", ""))] = { text (&s) };
}

juce::String Library::getDemoProject()                  { return text (demoFile().get ("project")); }

juce::File Library::getFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (appFolderName()).getChildFile ("Grillo");
}

juce::File Library::projectSamples (const juce::File& project)
{
    if (project == juce::File())
        return {};

    return project.getParentDirectory().getChildFile (project.getFileNameWithoutExtension() + " - Audio").getChildFile ("Grillo");
}

/** Los identificadores pueden venir de un proyecto de otra persona: nunca se usan tal cual como ruta. */
juce::String Library::fileName (const juce::String& id)
{
    if (id.isNotEmpty() && id.length() <= 64 && id.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"))
        return id;

    return "x" + juce::String::toHexString (id.hashCode64());
}

juce::File Library::find (const juce::String& id, const juce::File& projectFolder, const char* extension) const
{
    const auto name = fileName (id) + extension;

    if (const auto f = getFolder().getChildFile (name); f.existsAsFile())
        return f;

    if (projectFolder != juce::File())
        if (const auto f = projectFolder.getChildFile (name); f.existsAsFile())
            return f;

    return {};
}

void Library::loadFactory()
{
    if (factoryReady)
        return;

    factoryReady = true;

    for (auto& f : makeFactorySamples())
    {
        auto s = std::make_shared<Sample>();
        s->id = (factoryPrefix + f.key).toStdString();
        s->left = std::move (f.left);
        s->right = std::move (f.right);
        s->sampleRate = factorySampleRate;
        analyse (*s);
        loaded[utf8 (s->id)] = std::move (s);
    }
}

SamplePtr Library::load (const juce::String& id, const juce::File& projectFolder)
{
    const std::lock_guard l (lock);

    if (factory.count (id) != 0)
        loadFactory();

    if (const auto it = loaded.find (id); it != loaded.end())
        return it->second;

    const auto file = find (id, projectFolder, ".wav");

    if (file == juce::File())
        return {};

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.createInputStream().release(), true));

    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > (juce::int64) 1 << 28 || ! (reader->sampleRate > 0))
        return {};

    auto s = std::make_shared<Sample>();
    const auto n = (int) reader->lengthInSamples;
    s->id = id.toStdString();
    s->sampleRate = reader->sampleRate;
    s->left.resize ((size_t) n);
    if (reader->numChannels > 1) s->right.resize ((size_t) n);

    float* channels[] = { s->left.data(), s->right.empty() ? nullptr : s->right.data() };

    if (! reader->read (channels, s->right.empty() ? 1 : 2, 0, n))
        return {};

    clean (*s);
    analyse (*s);
    loaded[id] = s;
    return s;
}

bool Library::add (const juce::String& id, const juce::String& info, std::vector<float> left, std::vector<float> right, double sampleRate)
{
    if (id.isEmpty() || left.empty() || ! (sampleRate > 0) || (! right.empty() && right.size() != left.size()))
        return false;

    auto s = std::make_shared<Sample>();
    s->id = id.toStdString();
    s->sampleRate = sampleRate;
    s->left = std::move (left);
    s->right = std::move (right);

    clean (*s);
    analyse (*s);

    // En 32 bits de coma flotante: exactamente lo que suena. Primero a un archivo aparte, por si algo falla a medias
    const auto file = getFolder().getChildFile (fileName (id) + ".wav");
    juce::TemporaryFile temp (file);
    bool saved = false;

    if (getFolder().createDirectory().wasOk())
    {
        if (std::unique_ptr<juce::OutputStream> out = temp.getFile().createOutputStream(); out != nullptr)
        {
            juce::WavAudioFormat wav;
            const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (s->right.empty() ? 1 : 2).withBitsPerSample (32)
                                                                 .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);

            if (auto writer = wav.createWriterFor (out, options))
            {
                const float* channels[] = { s->left.data(), s->right.empty() ? nullptr : s->right.data() };
                saved = writer->writeFromFloatArrays (channels, s->right.empty() ? 1 : 2, s->length());
                writer.reset();
                saved = saved && temp.overwriteTargetFileWithTemporary();
            }
        }
    }

    {
        const std::lock_guard l (lock);
        loaded[id] = s;                                 // aunque no se haya podido guardar, que suene
    }

    return setInfo (id, info) && saved;
}

bool Library::setInfo (const juce::String& id, const juce::String& info)
{
    ++revision;

    if (factory.count (id) != 0)
        return true;                                    // las de fábrica no cambian

    return getFolder().createDirectory().wasOk() && getFolder().getChildFile (fileName (id) + ".json").replaceWithText (info);
}

void Library::remove (const juce::String& id)
{
    for (auto* extension : { ".wav", ".json" })
        if (const auto f = getFolder().getChildFile (fileName (id) + extension); f.existsAsFile())
            f.moveToTrash();

    const std::lock_guard l (lock);

    if (factory.count (id) == 0)
        loaded.erase (id);

    ++revision;
}

juce::String Library::getList (const juce::File& projectFolder)
{
    juce::StringArray infos;
    juce::StringArray seen;

    for (auto& [id, f] : factory)
    {
        infos.add (f.info);
        seen.add (id);
    }

    for (auto& folder : { getFolder(), projectFolder })
    {
        if (folder == juce::File() || ! folder.isDirectory())
            continue;

        for (auto& file : folder.findChildFiles (juce::File::findFiles, false, "*.json"))
        {
            json::Value v;
            const auto info = file.loadFileAsString();

            if (! json::parse (info.toStdString(), v) || ! v.isObject())
                continue;

            const auto id = utf8 (v.stringOr ("id", ""));

            if (id.isEmpty() || seen.contains (id) || ! file.withFileExtension (".wav").existsAsFile())
                continue;

            infos.add (info);
            seen.add (id);
        }
    }

    return "[" + infos.joinIntoString (",") + "]";
}

juce::String Library::getName (const juce::String& id, const juce::File& projectFolder)
{
    juce::String info;

    if (const auto it = factory.find (id); it != factory.end())
        info = it->second.info;
    else
        info = find (id, projectFolder, ".json").loadFileAsString();

    json::Value v;
    return json::parse (info.toStdString(), v) ? utf8 (v.stringOr ("name", "")) : juce::String();
}

void Library::releaseUnused()
{
    const std::lock_guard l (lock);

    for (auto it = loaded.begin(); it != loaded.end();)
    {
        // Las voces no cuentan en el shared_ptr: puede que alguna todavía la esté apagando
        if (it->second.use_count() == 1 && it->second->voices.load() == 0 && factory.count (it->first) == 0)
            it = loaded.erase (it);
        else
            ++it;
    }
}

int Library::copyTo (const juce::File& projectFolder, const juce::StringArray& ids)
{
    int failed = 0;

    for (auto& id : ids)
    {
        if (factory.count (id) != 0)
            continue;

        for (auto* extension : { ".wav", ".json" })
        {
            const auto target = projectFolder.getChildFile (fileName (id) + extension);
            const auto source = find (id, projectFolder, extension);

            if (source == juce::File())
                ++failed;
            else if (source != target && ! (target.existsAsFile() && target.getSize() == source.getSize()))
                failed += projectFolder.createDirectory().wasOk() && source.copyFileTo (target) ? 0 : 1;
        }
    }

    return failed;
}
}
