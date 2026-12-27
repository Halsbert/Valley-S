#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    /** Ventana con la interfaz propia de un plugin externo (o una genérica si no trae). */
    class PluginWindow  : public juce::DocumentWindow,
                          private juce::Timer
    {
    public:
        explicit PluginWindow (te::Plugin&);
        ~PluginWindow() override;

        static std::unique_ptr<juce::Component> create (te::Plugin&);

        void recreateEditor();
        void recreateEditorAsync();

    private:
        void moved() override;

        // Con el foco en esta ventana, las teclas de tocar suenan igual que en la principal
        bool keyPressed (const juce::KeyPress&) override;
        bool keyStateChanged (bool isKeyDown) override;
        void activeWindowStatusChanged() override;
        void closeButtonPressed() override             { plugin.windowState->closeWindowExplicitly(); }
        float getDesktopScaleFactor() const override   { return 1.0f; }

        void setEditor (std::unique_ptr<te::Plugin::EditorComponent>);

        /** Algunos plugins (p. ej. Serum) dibujan su interfaz más grande de lo que dicen, sobre todo con la
            pantalla escalada en Windows: se mide lo que ocupan de verdad y la ventana se agranda para que quepa. */
        void timerCallback() override;
        void fitToNativeEditor();
        int fitChecks = 0, fitAttempts = 0;
        void* ownedPeerHandle = nullptr, * ownerHandle = nullptr;

        te::Plugin& plugin;
        std::unique_ptr<te::Plugin::EditorComponent> editor;
        bool updateStoredBounds = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWindow)
    };

    /** Ventana para buscar plugins (VST3) y ver la lista de los encontrados. */
    struct PluginScanWindow
    {
        static void show (AudioEngine&);
    };
}
