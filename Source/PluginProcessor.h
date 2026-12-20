#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Analyser.h"
#include "OneShot.h"
#include "MidiExport.h"

class BaggiProcessor : public juce::AudioProcessor,
                       public juce::ChangeBroadcaster,
                       private juce::AsyncUpdater
{
public:
    BaggiProcessor();
    ~BaggiProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "BAGGI DRUMS"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    // API para la interfaz (todo desde el hilo de mensajes)
    void loadSong (const juce::File& file);
    void reanalyse();
    bool isBusy() const noexcept { return busy.load(); }
    float getProgress() const noexcept { return progress.load(); }
    juce::String getStatus() const;
    std::shared_ptr<baggi::Session> getSession() const;

    // Resultado ya procesado de un instrumento con la seleccion actual (golpe, CLEAN, recortes...)
    struct Rendered
    {
        juce::AudioBuffer<float> out;    // lo que se escucha / exporta
        juce::AudioBuffer<float> view;   // sin recortar, para dibujar la onda
        double sr = 44100.0, autoMs = 200.0, axisMs = 300.0, startMs = 0.0, endMs = 200.0;
    };
    const Rendered& rendered (int cls);

    int  pickCount (int cls) const;
    int  getPick (int cls) const { return pick[(size_t) cls]; }
    void setPick (int cls, int idx);
    void setTrim (int cls, double startMs, double endMs);   // endMs = 0 -> final automatico

    void audition (int cls);
    juce::File exportShot (int cls);   // .wav temporal con los parametros actuales
    juce::File exportMidi();           // .mid temporal

    juce::AudioProcessorValueTreeState apvts;

private:
    class Worker;
    std::unique_ptr<Worker> worker;

    void runAnalysis();
    bool readFile (const juce::File&, juce::AudioBuffer<float>&, double& sr);
    void setStatus (const juce::String&, float);
    void handleAsyncUpdate() override;
    juce::File tempDir() const;

    juce::File pending, lastFile;
    std::atomic<bool> cancelFlag { false }, busy { false };
    std::atomic<float> progress { 0.0f };
    std::atomic<int> serial { 0 };
    mutable juce::CriticalSection lock;
    juce::String status;
    std::shared_ptr<baggi::Session> session;

    std::array<int, baggi::NumCls> pick {};
    std::array<double, baggi::NumCls> startMs {}, endMs {};

    struct CacheEntry
    {
        bool valid = false, autoValid = false;
        std::array<double, 8> key {};
        std::array<double, 5> autoKey {};
        double autoMs = 200.0;
        Rendered r;
    };
    std::array<CacheEntry, baggi::NumCls> cache;

    // audicion
    juce::SpinLock previewLock;
    juce::AudioBuffer<float> previewBuf, scratch;
    juce::LagrangeInterpolator interp[2];
    double previewRatio = 1.0, hostSr = 44100.0;
    int previewPos = 0;
    bool previewOn = false;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BaggiProcessor)
};
