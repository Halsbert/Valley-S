#include "VirtualDevice.h"

namespace valley
{
namespace
{
    std::atomic<VirtualAudioDriver*> currentDriver { nullptr };

    double nowSeconds()
    {
        return juce::Time::getMillisecondCounterHiRes() * 0.001;
    }
}

VirtualAudioDriver::VirtualAudioDriver (AudioEngine& a, double sr, int bs)
    : juce::Thread ("Valley S - tarjeta virtual"), audio (a), sampleRate (sr), blockSize (bs)
{
    auto& hosted = audio.getEngine().getDeviceManager().getHostedAudioDeviceInterface();

    te::HostedAudioDeviceInterface::Parameters p;
    p.sampleRate = sampleRate;
    p.blockSize = blockSize;
    p.inputChannels = 2;
    p.outputChannels = 2;
    p.useMidiDevices = false;
    hosted.initialise (p);
    hosted.prepareToPlay (sampleRate, blockSize);

    currentDriver = this;
}

VirtualAudioDriver::~VirtualAudioDriver()
{
    stop();

    if (currentDriver == this)
        currentDriver = nullptr;
}

VirtualAudioDriver* VirtualAudioDriver::getCurrent()
{
    return currentDriver.load();
}

void VirtualAudioDriver::start (bool shouldRunInRealTime)
{
    stop();
    realTime = shouldRunInRealTime;
    getStats (true);
    lastBlockEnd = nowSeconds();

    // Como el hilo de una tarjeta de sonido: prioridad de tiempo real
    if (! startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (10)
                                   .withApproximateAudioProcessingTime (blockSize, sampleRate)))
        startThread (juce::Thread::Priority::highest);
}

void VirtualAudioDriver::stop()
{
    stopThread (4000);
}

VirtualAudioDriver::Stats VirtualAudioDriver::getStats (bool resetAfterwards)
{
    const juce::SpinLock::ScopedLockType sl (statsLock);
    auto s = stats;
    s.wallSeconds = statsStart > 0.0 ? nowSeconds() - statsStart : 0.0;

    if (resetAfterwards)
    {
        stats = {};
        statsStart = nowSeconds();
    }

    return s;
}

double VirtualAudioDriver::secondsSinceLastBlock() const
{
    return nowSeconds() - lastBlockEnd.load();
}

double VirtualAudioDriver::currentBlockSeconds() const
{
    const double start = blockStart.load();
    return start > 0.0 ? nowSeconds() - start : 0.0;
}

void VirtualAudioDriver::run()
{
    auto& hosted = audio.getEngine().getDeviceManager().getHostedAudioDeviceInterface();
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    const double blockSeconds = blockSize / sampleRate;
    double nextDeadline = nowSeconds();
    const juce::ScopedNoDenormals noDenormals;

    while (! threadShouldExit())
    {
        buffer.clear();
        midi.clear();

        const double t0 = nowSeconds();
        blockStart = t0;
        hosted.processBlock (buffer, midi);
        const double t1 = nowSeconds();
        blockStart = 0.0;
        const double load = (t1 - t0) / blockSeconds;

        // ¿Valores válidos? (un NaN o un infinito en la salida es un fallo del motor o de un efecto)
        float peak = 0.0f;
        bool bad = false;

        for (int c = 0; c < buffer.getNumChannels(); ++c)
        {
            const auto* d = buffer.getReadPointer (c);

            for (int i = 0; i < blockSize; ++i)
            {
                const float v = d[i];

                if (! std::isfinite (v))
                    bad = true;
                else
                    peak = std::max (peak, std::abs (v));
            }
        }

        {
            const juce::SpinLock::ScopedLockType sl (statsLock);
            ++stats.blocks;
            stats.sumLoad += load;
            stats.maxLoad = std::max (stats.maxLoad, load);
            stats.peak = std::max (stats.peak, (double) peak);

            if (load > 1.0)   ++stats.overruns;
            if (load > 0.98)  ++stats.overloads;
            if (bad)          ++stats.badBlocks;
        }

        ++totalBlocks;
        lastBlockEnd = t1;

        if (realTime)
        {
            // Como una tarjeta: el siguiente bloque cuando le toca. Si vamos tarde, se recupera
            // procesando seguido (la carga de cada bloque se mide igual).
            nextDeadline += blockSeconds;
            const double now = nowSeconds();

            if (now - nextDeadline > 0.5)
                nextDeadline = now;   // muy atrasados (p. ej. un parón del sistema): se vuelve a sincronizar

            const double wait = nextDeadline - now;

            if (wait > 0.002)
                juce::Thread::sleep ((int) ((wait - 0.001) * 1000.0));
            else if (wait > 0.0)
                juce::Thread::yield();
        }
    }
}
}
