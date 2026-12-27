// Autopruebas de manejar la ventana principal: elegir el máster y ponerle efectos, la biblioteca que se desliza entera,
// tocar con el teclado del ordenador (también desde las ventanas de los instrumentos) y renombrar clips.
#include "SelfTestArrange.h"
#include "ClipAudio.h"
#include "Grillo/Grillo.h"
#include "Kick/Kickopotamus.h"
#include "Percu/Percuspin.h"
#include "../UI/ComputerKeyboard.h"
#include "../UI/MainComponent.h"
#include "../UI/ParameterBox.h"

namespace valley
{
namespace
{
    void pump (int ms = 60)   { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    bool waitFor (const std::function<bool()>& done, int ms)
    {
        const auto limit = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        while (! done() && juce::Time::getMillisecondCounter() < limit) pump (20);
        return done();
    }

    /** El primer componente a la vista que cumpla eso. */
    juce::Component* find (juce::Component& c, const std::function<bool (juce::Component&)>& test)
    {
        for (auto* child : c.getChildren())
        {
            if (! child->isVisible()) continue;
            if (test (*child)) return child;
            if (auto* found = find (*child, test)) return found;
        }

        return nullptr;
    }

    template <typename Type>
    Type* find (juce::Component& c)
    {
        return dynamic_cast<Type*> (find (c, [] (juce::Component& x) { return dynamic_cast<Type*> (&x) != nullptr; }));
    }

    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> p, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                 juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, p, now, clicks, false };
    }

    int numAlerts (bool close)
    {
        int n = 0;

        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* alert = dynamic_cast<juce::AlertWindow*> (juce::TopLevelWindow::getTopLevelWindow (i)))
            {
                ++n;
                if (close) alert->exitModalState (0);
            }

        return n;
    }

    /** Un segundo de la mezcla entera, con los efectos del máster. */
    std::vector<float> renderMix (AudioEngine& audio, const juce::File& folder)
    {
        const auto file = folder.getChildFile ("master.wav");
        file.deleteFile();
        juce::WavAudioFormat wav;
        juce::Array<te::Track*> tracks;
        for (auto* t : audio.getTracks()) tracks.add (t);
        te::Renderer::Parameters p (audio.getEdit());
        p.destFile = file;
        p.audioFormat = &wav;
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (1.0) };
        p.tracksToDo = te::toBitSet (tracks);
        p.usePlugins = true;
        p.useMasterPlugins = true;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.ditheringEnabled = false;
        te::Renderer::renderToFile ("master", p);
        std::vector<float> l, r;
        double sr = 0;
        clipaudio::readWav (file, l, r, sr);
        pump (300);
        return l;
    }

    double difference (const std::vector<float>& a, const std::vector<float>& b)
    {
        if (a.empty() || a.size() != b.size()) return -1.0;
        double d = 0;
        for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i]));
        return d;
    }

    bool isNamed (juce::Component& c, const char* type)   { return juce::String (typeid (c).name()).contains (type); }
}

void runUseTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << txt ("  ..    Manejar la ventana: máster, biblioteca, teclado y nombres").toStdString() << std::endl;
    const auto say = [&] (bool ok, const juce::String& what)    { check (ok, txt ("manejar: ") + what); };

    struct Window  : juce::DocumentWindow
    {
        explicit Window (AudioEngine& a)  : DocumentWindow ("Valley S. (autoprueba)", juce::Colours::black, 0)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (a), true);
            const auto screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
            setBounds (screen.withSizeKeepingCentre (juce::jmin (1500, screen.getWidth()), juce::jmin (700, screen.getHeight() - 40)));
            setVisible (true);
        }
    };

    audio.newProject();
    audio.setBpm (120.0);
    const bool keysBefore = audio.getSettings().getBoolValue ("computerKeyboard", true);
    Window window (audio);
    auto& main = *dynamic_cast<MainComponent*> (window.getContentComponent());
    pump (300);
    waitFor ([&] { return numAlerts (true) > 0 || audio.getAudioReport().ok; }, 5000);
    pump (200);

    auto* area = find<TrackArea> (main);
    auto* rack = find<DeviceRack> (main);
    auto* devices = find<DevicePanel> (main);
    auto* library = find<BrowserPanel> (main);
    say (area != nullptr && rack != nullptr && devices != nullptr && library != nullptr, "la ventana, con sus paneles");
    if (area == nullptr || rack == nullptr || devices == nullptr || library == nullptr) return;

    //--- 1. Elegir el máster y ponerle un efecto desde la biblioteca
    std::vector<float> l, r;

    for (int i = 0; i < 48000; ++i)
        l.push_back (0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / 48000.0));

    r = l;
    const auto wav = folder.getChildFile ("tono.wav");
    clipaudio::writeWav (wav, l, r, 48000.0);
    auto* track = audio.addAudioTrack();
    auto* clip = audio.importAudio (wav, *track, te::BeatPosition());
    audio.setMasterTrackShown (true);
    pump (700);
    const auto dry = renderMix (audio, folder);

    const auto header = [&] { return find (*area, [] (juce::Component& c) { return isNamed (c, "MasterHeader"); }); };
    say (header() != nullptr && ! audio.isMasterSelected(), txt ("la pista Máster está en el arreglo, sin elegir"));

    if (auto* h = header())
        h->mouseDown (mouse (*h, { 40.0f, 14.0f }));

    pump (150);
    say (audio.isMasterSelected() && rack->isShowingMaster() && ! audio.isSelected (*track), txt ("un clic en su cabecera la elige y abajo salen sus efectos"));

    if (auto os = folder.getChildFile ("ventana_master.png").createOutputStream(); os != nullptr && os->setPosition (0) && os->truncate().wasOk())
        juce::PNGImageFormat().writeImageToStream (main.createComponentSnapshot (main.getLocalBounds()), *os);

    const auto menuItem = [&] (int id)
    {
        auto m = main.getMenuForIndex (2, {});
        for (juce::PopupMenu::MenuItemIterator it (m); it.next();)
            if (it.getItem().itemID == id) return it.getItem().isEnabled;
        return true;
    };
    say (! menuItem (4) && ! menuItem (5), txt ("con el máster elegido no se puede borrar ni duplicar una pista por error"));

    auto* list = find<juce::ListBox> (*library);
    auto* model = list != nullptr ? list->getListBoxModel() : nullptr;
    say (model != nullptr, "la lista de la biblioteca");
    if (model == nullptr) return;

    const int before = AudioEngine::getEffects (track->pluginList).size();
    const int closed = model->getNumRows();
    model->listBoxItemClicked (0, mouse (*list, { 30.0f, 10.0f }));       // abre la primera familia
    say (model->getNumRows() > closed, "una familia de efectos se despliega");
    model->listBoxItemDoubleClicked (1, mouse (*list, { 30.0f, 30.0f }, 2));
    pump (150);
    say (AudioEngine::getEffects (audio.getMasterPlugins()).size() == 1 && AudioEngine::getEffects (track->pluginList).size() == before,
         txt ("doble clic en un efecto de la biblioteca: va al máster, no a la pista"));

    audio.addEffect (audio.getMasterPlugins(), "valleyRedux");
    pump (150);
    const auto wet = renderMix (audio, folder);
    const double d = difference (dry, wet);
    say (d > 0.001, fmt ("los efectos del máster suenan (cambian la mezcla hasta %.3f)", d));

    const auto file = folder.getChildFile (juce::String ("master") + projectExtension);
    file.deleteFile();
    bool saved = false, done = false;
    audio.saveProjectAs (file, [&] (bool ok) { saved = ok; done = true; });
    waitFor ([&] { return done; }, 10000);
    audio.newProject();
    pump (300);
    say (saved && ! audio.isMasterSelected() && AudioEngine::getEffects (audio.getMasterPlugins()).isEmpty(), "un proyecto nuevo empieza sin ellos");
    audio.openProject (file);
    pump (700);
    say (AudioEngine::getEffects (audio.getMasterPlugins()).size() == 2, txt ("se guardan con el proyecto y vuelven al abrirlo"));
    say (std::abs (difference (wet, renderMix (audio, folder))) < 1.0e-5, "y suena igual");

    audio.selectMaster();
    pump (100);
    audio.selectTrack (audio.getSelectedTrack());
    pump (100);
    say (! audio.isMasterSelected() && ! rack->isShowingMaster(), txt ("al pulsar la pista de antes, vuelven sus dispositivos"));

    //--- 2. La biblioteca, con poca altura
    list = find<juce::ListBox> (*library);
    const auto oldBounds = library->getBounds();
    library->setSize (252, 260);
    auto* view = list->findParentComponentOfClass<juce::Viewport>();       // (el campo de búsqueda tiene otra)
    model = list->getListBoxModel();
    for (int row = 0; row < model->getNumRows() && row < 200; ++row)      // todas las familias abiertas
    {
        const int rows = model->getNumRows();
        model->listBoxItemClicked (row, mouse (*list, { 30.0f, 10.0f }));
        if (model->getNumRows() < rows) model->listBoxItemClicked (row, mouse (*list, { 30.0f, 10.0f }));
    }

    const int rows = model->getNumRows(), hidden = view->getViewedComponent()->getHeight() - view->getHeight();
    say (rows > 20 && hidden > 300, fmt ("biblioteca: %d filas en 260 px, y se desliza", rows));

    juce::MouseWheelDetails wheel { 0.0f, -0.5f, false, false, false };

    for (int i = 0; i < 200; ++i)
        if (auto* under = view->getViewedComponent()->getComponentAt (juce::Point<int> (60, view->getViewPositionY() + view->getHeight() - 20)))
            under->mouseWheelMove (mouse (*under, { 5.0f, 5.0f }), wheel);

    pump (100);
    const int last = list->getRowContainingPosition (20, list->getHeight() - 4);
    say (view->getViewPositionY() == hidden && last == rows - 1 && list->getBounds().getHeight() <= view->getHeight(),
         fmt ("la rueda sobre la lista llega al final (fila %d de %d)", last + 1, rows));
    library->setBounds (oldBounds);

    //--- 3. Tocar con el teclado del ordenador
    auto& keys = ComputerKeyboard::get();
    auto& state = audio.getKeyboardState();
    auto& keyboard = devices->getKeyboard();
    devices->setComputerKeyboardOn (true);
    say (keys.component == &keyboard && keyboard.keyPressed (juce::KeyPress ('a', 0, 0)), "teclado encendido: la A es una nota");
    keys.key (0, true);
    const bool sounded = state.isNoteOn (1, 12 * keys.baseOctave);
    devices->shiftOctave (1);                                             // a media nota: se suelta la que sonaba
    keys.key (0, false);
    bool hanging = false;
    for (int n = 0; n < 128; ++n) hanging = hanging || state.isNoteOn (1, n);
    devices->shiftOctave (-1);
    say (sounded && ! hanging, "la nota suena y se suelta, aunque se cambie de octava en medio");

    main.keyPressed (juce::KeyPress ('m', 0, 'm'));
    keys.key (0, true);
    say (! keys.on && ! keyboard.keyPressed (juce::KeyPress ('a', 0, 0)) && ! state.isNoteOn (1, 12 * keys.baseOctave)
           && ! audio.getSettings().getBoolValue ("computerKeyboard", true), "con la M se apaga, y se recuerda");
    main.keyPressed (juce::KeyPress ('m', 0, 'm'));
    say (keys.on, "y con otra M se enciende");

    if (window.getPeer() != nullptr && window.getPeer()->isFocused())
        if (auto* search = find<juce::TextEditor> (*library))
        {
            search->grabKeyboardFocus();
            pump (400);
            const bool typing = search->hasKeyboardFocus (true);
            main.mouseDown (mouse (*rack, { 5.0f, 5.0f }));
            pump (100);
            say (typing && ! search->hasKeyboardFocus (true), "al escribir no toca, y un clic en otro sitio devuelve las teclas");
        }

   #if JUCE_WEB_BROWSER
    // En las ventanas hechas con una página: la tecla que recibe la página suena en Valley
    for (const char* type : { kick::Kickopotamus::xmlTypeName, kick::Suricaja::xmlTypeName, percu::Percuspin::xmlTypeName })
    {
        auto* t = audio.addInstrumentTrack();
        te::Plugin::Ptr p (audio.setNativeInstrument (*t, type));
        audio.selectTrack (t);
        pump (300);
        p->showWindowExplicitly();
        juce::Component* editor = nullptr;
        const bool loaded = waitFor ([&]
        {
            for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
                if (auto* c = juce::Desktop::getInstance().getComponent (i); c != &window && c->isShowing())
                    if (auto* e = find (*c, [] (juce::Component& x) { return (bool) x.getProperties()["pageReady"]; }))
                        editor = e;
            return editor != nullptr;
        }, 30000);
        const auto name = p->getName() + ": ";
        say (loaded, name + "abre su ventana");
        if (! loaded) continue;

        auto* web = find<juce::WebBrowserComponent> (*editor);
        const int note = 12 * keys.baseOctave + 2;                        // la S, un Re
        const auto press = [&] (const char* event) { web->evaluateJavascript ("document.body.dispatchEvent(new KeyboardEvent('" + juce::String (event) + "', { key: 's', code: 'KeyS', bubbles: true, cancelable: true }))"); };
        press ("keydown");
        const bool on = waitFor ([&] { return state.isNoteOn (1, note); }, 3000);
        press ("keyup");
        say (on && waitFor ([&] { return ! state.isNoteOn (1, note); }, 3000), name + "una tecla en su ventana suena en la pista elegida");

        devices->setComputerKeyboardOn (false);
        pump (300);
        press ("keydown");
        pump (400);
        say (! state.isNoteOn (1, note), name + "apagado, no");
        press ("keyup");
        devices->setComputerKeyboardOn (true);
        pump (100);
        p->windowState->closeWindowExplicitly();
        pump (200);
    }

    // En la de Grillo: clic derecho en un mando → Automatizar en Valley, y lo que se mueve va a su mando de la pista
    {
        auto* t = audio.addInstrumentTrack();
        auto* g = dynamic_cast<grillo::Grillo*> (audio.setNativeInstrument (*t, grillo::Grillo::xmlTypeName));
        audio.selectTrack (t);
        g->setSelected (0);
        pump (300);
        g->showWindowExplicitly();
        juce::Component* editor = nullptr;
        const bool loaded = waitFor ([&]
        {
            for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
                if (auto* c = juce::Desktop::getInstance().getComponent (i); c != &window && c->isShowing())
                    if (auto* e = find (*c, [] (juce::Component& x) { return (bool) x.getProperties()["pageReady"]; }))
                        editor = e;
            return editor != nullptr;
        }, 30000);
        say (loaded, "Grillo: abre su ventana");

        if (loaded)
        {
            auto* web = find<juce::WebBrowserComponent> (*editor);
            const bool automating = audio.isAutomationMode();
            pump (300);
            web->evaluateJavascript ("(() => { const k = [...document.querySelectorAll('.kn')].find((x) => x.querySelector('label').textContent === 'CORTE');"
                                     "k.dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: 300, clientY: 200 }));"
                                     "[...document.querySelectorAll('.menu button')].find((x) => x.textContent === 'Automatizar en Valley').click(); })()");
            const bool shown = waitFor ([&] { return g->findParameter ("s1.cut") != nullptr; }, 3000);
            pump (200);
            auto* cut = g->findParameter ("s1.cut");
            say (shown && ! automating && audio.isAutomationMode() && audio.getLastTouchedParameter() == cut && area->getShownParam (*t) == cut,
                 txt ("Grillo: «Automatizar en Valley» lo enseña en su pista"));

            web->evaluateJavascript ("App.P.sounds[0].p.res = 0.62; App.touchS(0); App.commit();");
            const bool followed = waitFor ([&] { auto* p = g->findParameter ("s1.res"); return p != nullptr && std::abs (p->getCurrentValue() - 0.62f) < 1.0e-4f; }, 3000);
            say (followed && area->getShownParam (*t) == g->findParameter ("s1.res") && std::abs (g->getParam ({ 0, "res" }) - 0.62) < 1.0e-6,
                 txt ("Grillo: con la automatización encendida, el mando que se mueve en su ventana es el de la pista"));
        }

        g->windowState->closeWindowExplicitly();
        pump (300);

        // El menú de la pista, abierto (arriba del todo, para que se vea su cabecera)
        for (int i = audio.getTracks().indexOf (t); --i >= 0;)
            audio.moveTrackBy (*t, -1);

        pump (300);
        area->setShownParam (*t, g->findParameter ("s1.cut"));
        ParameterBox* box = nullptr;
        find (window, [&] (juce::Component& c)
        {
            if (auto* b = dynamic_cast<ParameterBox*> (&c); b != nullptr && b->getText().contains ("Grillo")) box = b;
            return box != nullptr;
        });
        const int windows = juce::Desktop::getInstance().getNumComponents();

        // Se mira nada más abrirse, como el de los clips: con otra ventana delante, JUCE lo cierra a los 10 ms
        if (box != nullptr)
            box->showPopup();

        const bool open = box != nullptr && box->isOpen() && juce::Component::getCurrentlyModalComponent() != nullptr && juce::Desktop::getInstance().getNumComponents() > windows;
        say (open, txt ("Grillo: el menú de la pista se abre"));

        if (open)
        {
            const auto shot = [&folder] (juce::Component& c, const char* name)
            {
                if (auto os = folder.getChildFile (name).createOutputStream(); os != nullptr && os->setPosition (0) && os->truncate().wasOk())
                    juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 1.5f), *os);
            };

            // El menú es la mayor de las ventanas nuevas: las demás son su sombra
            const auto shotMenu = [&] (const char* name)
            {
                juce::Component* menu = nullptr;

                for (int i = windows; i < juce::Desktop::getInstance().getNumComponents(); ++i)
                    if (auto* c = juce::Desktop::getInstance().getComponent (i); menu == nullptr || c->getWidth() * c->getHeight() > menu->getWidth() * menu->getHeight())
                        menu = c;

                if (menu != nullptr) shot (*menu, name);
            };

            shotMenu ("grillo_menu.png");
            shot (*box->getParentComponent(), "grillo_cabecera.png");
        }

        juce::PopupMenu::dismissAllActiveMenus();
        pump (200);
        say (box != nullptr && ! box->isOpen(), txt ("Grillo: y se cierra"));

        // Y sus submenús, cada uno por su cuenta (para las capturas)
        if (open)
        {
            std::vector<std::function<te::AutomatableParameter*()>> actions;
            const auto all = box->createMenu (actions);

            for (const char* wanted : { "Grillo", "● Grillo", "1 · ", "Filtro", "Motor" })
                for (juce::PopupMenu::MenuItemIterator i (all, true); i.next();)
                    if (auto& item = i.getItem(); item.subMenu != nullptr && item.text.startsWith (txt (wanted)))
                    {
                        item.subMenu->showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea ({ 40, 40, 10, 10 }));

                        for (int k = windows; k < juce::Desktop::getInstance().getNumComponents(); ++k)
                            if (auto* c = juce::Desktop::getInstance().getComponent (k); c->getWidth() > 60 && c->getHeight() > 60)
                                if (auto os = folder.getChildFile (juce::File::createLegalFileName ("grillo_menu_" + item.text.retainCharacters ("GrilloFtMo1") + ".png")).createOutputStream(); os != nullptr && os->setPosition (0) && os->truncate().wasOk())
                                    juce::PNGImageFormat().writeImageToStream (c->createComponentSnapshot (c->getLocalBounds()), *os);

                        juce::PopupMenu::dismissAllActiveMenus();
                        pump (200);
                        break;
                    }
        }

        audio.setAutomationMode (false);
        pump (100);
    }
   #endif

    //--- 4. Renombrar: el doble clic en el nombre abre el clip, no pide otro nombre
    te::Clip* named = nullptr;

    for (auto* t : audio.getTracks())
        for (auto* c : t->getClips())
            named = c;

    say (clip != nullptr && named != nullptr, "el clip de la prueba");

    if (named != nullptr)
    {
        auto* t = dynamic_cast<te::AudioTrack*> (named->getTrack());
        int opened = 0;
        const auto open = std::exchange (area->onAudioClipDoubleClicked, [&] (te::WaveAudioClip&) { ++opened; });
        const auto oldRect = area->getBounds();
        area->setSize (area->getWidth(), 600);

        for (const float up : { 16.0f, 10.0f, 0.0f })                     // en la franja del nombre y en el cuerpo
            area->mouseDoubleClick (mouse (*area, { area->getXForBeat (1.0), area->getRowCentre (*t) - up }, 2));

        pump (100);
        say (opened == 3 && numAlerts (false) == 0 && find<juce::TextEditor> (*area) == nullptr, fmt ("doble clic en el nombre de un clip: lo abre, sin pedir otro nombre (%d de 3)", opened));

        // El clic derecho sí lo ofrece: se elige en el menú con las teclas y se escribe encima del clip
        const auto now = juce::Time::getCurrentTime();
        const juce::Point<float> at (area->getXForBeat (1.0), area->getRowCentre (*t));
        area->mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier),
                           juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, area, area, now, at, now, 1, false });
        // Se mira nada más abrirse: si alguien está usando otra ventana, JUCE cierra los menús a los 10 ms
        auto* menu = juce::Component::getCurrentlyModalComponent();
        if (! juce::Process::isForegroundProcess()) std::cout << "  ..    (hay otra ventana delante)" << std::endl;
        say (menu != nullptr, txt ("el clic derecho abre su menú"));

        if (menu != nullptr)
        {
            if (auto os = folder.getChildFile ("menu_clip.png").createOutputStream(); os != nullptr && os->setPosition (0) && os->truncate().wasOk())
                juce::PNGImageFormat().writeImageToStream (menu->createComponentSnapshot (menu->getLocalBounds()), *os);

            menu->exitModalState (10);                                    // «Renombrar»
            pump (400);
            auto* editor = find<juce::TextEditor> (*area);
            say (editor != nullptr, txt ("«Renombrar» deja escribir encima del clip"));

            if (editor != nullptr)
            {
                editor->setText ("otro nombre", false);
                editor->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
                pump (300);
                say (named->getName() == "otro nombre", "y el nombre cambia");
            }
        }

        area->setBounds (oldRect);
        area->onAudioClipDoubleClicked = open;
    }

    audio.getSettings().setValue ("computerKeyboard", keysBefore);
}
}
