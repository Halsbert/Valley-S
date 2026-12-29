#include "ChameleonLibrary.h"
#include "BinaryData.h"
#include "Engine/AudioEngine.h"

namespace valley::chameleon
{
Library::Library() = default;

Library::~Library()
{
    for (auto& d : downloads) d->stop.store (true);
    items.removeAllJobs (true, 30000);
    files.removeAllJobs (true, 30000);
}

const std::vector<LibraryItem>& Library::catalogue()
{
    static const auto list = []
    {
        std::vector<LibraryItem> all;
        const auto json = juce::JSON::parse (juce::String::fromUTF8 (BinaryData::Library_json, BinaryData::Library_jsonSize));
        const auto sets = json.getProperty ("sets", {});
        for (int s = 0; s < sets.size(); ++s)
        {
            const auto& set = sets[s];
            const auto spots = set["items"];
            for (int i = 0; i < spots.size(); ++i)
            {
                const auto& x = spots[i];
                LibraryItem item;
                item.set = set["name"].toString();
                item.by = set["by"].toString();
                item.license = set["license"].toString();
                item.base = set["base"].toString();
                item.name = x["name"].toString();
                item.group = x["group"].toString();
                item.path = x["path"].toString();
                item.files = x["files"];
                item.bytes = (juce::int64) x["bytes"];
                item.local = Chameleon::libraryFolder().getChildFile (item.set).getChildFile (item.path);
                all.push_back (std::move (item));
            }
        }
        std::stable_sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
        return all;
    }();
    return list;
}

juce::StringArray Library::groups()
{
    juce::StringArray g;
    for (auto& i : catalogue()) g.addIfNotAlreadyThere (i.group);
    g.sort (true);
    return g;
}

std::vector<LibraryItem> Library::own()
{
    std::vector<LibraryItem> all;
    const auto folder = Chameleon::libraryFolder();
    juce::StringArray sets;
    for (auto& i : catalogue()) sets.addIfNotAlreadyThere (i.set);
    for (const auto& e : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
    {
        const auto f = e.getFile();
        if (! f.hasFileExtension ("sfz") && ! f.hasFileExtension (Chameleon::extension)) continue;
        const auto place = f.getRelativePathFrom (folder).replaceCharacter ('\\', '/');
        if (sets.contains (place.upToFirstOccurrenceOf ("/", false, false)) && place.containsChar ('/')) continue;      // esas ya están en el catálogo
        LibraryItem i;
        i.name = f.getFileNameWithoutExtension();
        i.set = f.getParentDirectory() == folder ? juce::String() : f.getParentDirectory().getFileName();
        i.local = f;
        i.own = true;
        all.push_back (std::move (i));
        if (all.size() >= 2000) break;
    }
    std::stable_sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
    return all;
}

juce::String Library::escaped (const juce::String& path)
{
    juce::String out;
    for (auto* p = path.toRawUTF8(); *p != 0; ++p)
    {
        const auto c = (unsigned char) *p;
        if (std::isalnum (c) || std::strchr ("-_.~/", c) != nullptr) out << juce::String::charToString ((juce::juce_wchar) c);
        else out << "%" << juce::String::toHexString ((int) c).paddedLeft ('0', 2).toUpperCase();
    }
    return out;
}

//==============================================================================
std::shared_ptr<Library::Download> Library::find (const LibraryItem& i) const
{
    for (size_t k = downloads.size(); k-- > 0;) if (downloads[k]->item.set == i.set && downloads[k]->item.path == i.path) return downloads[k];
    return {};
}

std::shared_ptr<Library::Download> Library::start (const LibraryItem& item)
{
    if (auto d = find (item); d != nullptr && d->state.load() <= Download::running) return d;
    auto d = std::make_shared<Download>();
    d->item = item;
    downloads.push_back (d);
    items.addJob ([this, d] { run (*d); });
    return d;
}

bool Library::fetch (Download& d, const juce::String& path, const juce::File& to, juce::MemoryBlock* memory)
{
    for (int turn = 0; turn < 3 && ! d.stop.load(); ++turn)
    {
        if (turn > 0) juce::Thread::sleep (400 * turn);
        int status = 0;
        auto in = juce::URL (d.item.base + escaped (path)).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (15000).withStatusCode (&status).withNumRedirectsToFollow (3));
        if (in == nullptr || (status != 0 && status != 200)) { if (status == 404) return false; continue; }
        // A un archivo aparte que cambia de nombre al acabar: si se corta, no queda uno a medias que parezca bueno
        juce::TemporaryFile part (to);
        const auto expected = in->getTotalLength();
        juce::int64 got = 0;
        {
            std::unique_ptr<juce::OutputStream> out;
            if (memory != nullptr) { memory->reset(); out = std::make_unique<juce::MemoryOutputStream> (*memory, false); }
            else if (to.getParentDirectory().isDirectory()) out = part.getFile().createOutputStream();
            if (out == nullptr) return false;
            juce::HeapBlock<char> block (65536);
            while (! d.stop.load())
            {
                const int n = in->read (block, 65536);
                if (n <= 0) break;
                if (! out->write (block, (size_t) n)) return false;
                got += n;
                if (got > (juce::int64) 600 * 1024 * 1024) return false;
            }
            out->flush();
        }
        if (d.stop.load()) return false;
        if (got == 0 || (expected > 0 && got != expected)) continue;
        if (memory == nullptr) { if (! part.overwriteTargetFileWithTemporary()) return false; d.bytes.fetch_add (got); }
        return true;
    }
    return false;
}

void Library::run (Download& d)
{
    const auto fail = [&d] (const juce::String& why)
    {
        d.error = why;
        d.state.store (d.stop.load() ? Download::cancelled : Download::failed);
    };
    if (d.stop.load()) return fail ({});
    d.state.store (Download::running);

    const auto root = Chameleon::libraryFolder().getChildFile (d.item.set);
    const auto sfzFile = root.getChildFile (d.item.path), folder = sfzFile.getParentDirectory();
    if (! sfzFile.isAChildOf (root)) return fail ("Wrong path.");
    const auto pathOf = [&root] (const juce::File& f) { return f.getRelativePathFrom (root).replaceCharacter ('\\', '/'); };

    // El SFZ y lo que incluya, en memoria: se escriben los últimos, así que si están, está todo
    std::vector<std::pair<juce::File, juce::MemoryBlock>> texts;
    const auto read = [&] (const std::string& name, std::string& text)
    {
        const auto f = folder.getChildFile (juce::String::fromUTF8 (name.c_str()));
        if (! f.isAChildOf (root)) return false;
        juce::MemoryBlock data;
        if (! fetch (d, pathOf (f), f, &data)) return false;
        text.assign (static_cast<const char*> (data.getData()), data.getSize());
        texts.push_back ({ f, std::move (data) });
        return true;
    };
    const auto sfz = readSfz (sfzFile.getFileName().toStdString(), read);
    if (sfz.samples.empty()) return fail (texts.empty() ? "No connection, or the instrument is not there any more." : juce::String (sfz.error));

    juce::Array<juce::File> wanted;
    for (auto& s : sfz.samples)
        if (const auto f = folder.getChildFile (juce::String::fromUTF8 (s.path.c_str())); f.isAChildOf (root)) wanted.addIfNotAlreadyThere (f);
    const auto space = root.getParentDirectory().exists() ? root.getParentDirectory().getBytesFreeOnVolume() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getBytesFreeOnVolume();
    if (space > 0 && space < d.item.bytes + 200 * 1024 * 1024) return fail ("There is not enough space on the disk.");
    d.total.store (wanted.size());
    // Las carpetas, antes de repartir el trabajo: dos hilos creando la misma a la vez se estorban
    for (auto& f : wanted) if (f.getParentDirectory().createDirectory().failed()) return fail (f.getParentDirectory().getFullPathName() + " could not be created.");

    std::atomic<int> left { wanted.size() }, bad { 0 };
    for (auto& f : wanted)
        files.addJob ([this, &d, f, path = pathOf (f), &left, &bad]
        {
            if (! d.stop.load() && bad.load() == 0 && ! (f.existsAsFile() && f.getSize() > 0) && ! fetch (d, path, f, nullptr)) bad.fetch_add (1);
            d.finished.fetch_add (1);
            left.fetch_sub (1);
        });
    while (left.load() > 0) juce::Thread::sleep (20);
    if (d.stop.load() || bad.load() > 0) return fail ("The download was interrupted. What is already here is kept: try again.");

    for (size_t i = texts.size(); i-- > 0;)                         // el SFZ, el último
        if (texts[i].first.getParentDirectory().createDirectory().failed() || ! texts[i].first.replaceWithData (texts[i].second.getData(), texts[i].second.getSize())) return fail (texts[i].first.getFullPathName() + " could not be written.");
    d.state.store (Download::done);
}
}
