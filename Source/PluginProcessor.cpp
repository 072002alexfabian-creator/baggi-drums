#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
class BaggiProcessor::Worker : public juce::Thread
{
public:
    explicit Worker (BaggiProcessor& p) : juce::Thread ("BAGGI analysis"), proc (p) {}
    void run() override { proc.runAnalysis(); }
private:
    BaggiProcessor& proc;
};

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout BaggiProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "bpm", 1 },   "BPM",         NormalisableRange<float> (40.0f, 240.0f, 0.01f), 120.0f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "sens", 1 },  "Sensibilidad", NormalisableRange<float> (0.5f, 2.0f, 0.01f), 1.0f));
    p.push_back (std::make_unique<AudioParameterInt>   (ParameterID { "avg", 1 },   "Golpes promediados", 1, 8, 4));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "ceil", 1 },  "Techo (dBTP)", NormalisableRange<float> (-6.0f, 0.0f, 0.1f), -1.0f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "fade", 1 },  "Fade final",   NormalisableRange<float> (5.0f, 80.0f, 1.0f), 25.0f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "qstr", 1 },  "Cuantizacion", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "qgrid", 1 }, "Rejilla", StringArray { "1/8", "1/16", "1/32", "1/8T", "1/16T" }, 1));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "theme", 1 }, "Tema",
                 StringArray { "MINT", "SUNSET", "OCEAN", "PLOMO", "NEGRO", "LILA" }, 0));
    return { p.begin(), p.end() };
}

//==============================================================================
BaggiProcessor::BaggiProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BAGGI", createLayout()),
      worker (std::make_unique<Worker> (*this))
{
    status = "Suelta una cancion aqui";
}

BaggiProcessor::~BaggiProcessor()
{
    cancelPendingUpdate();
    cancelFlag = true;
    worker->stopThread (10000);
}

//==============================================================================
void BaggiProcessor::prepareToPlay (double sr, int block)
{
    hostSr = sr;
    scratch.setSize (1, std::max (block, 8192));
}

bool BaggiProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == l.getMainInputChannelSet()
        && (l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
         || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono());
}

void BaggiProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;   // el audio de entrada pasa intacto; solo se suma la audicion

    const juce::SpinLock::ScopedTryLockType l (previewLock);
    if (! l.isLocked() || ! previewOn) return;

    const int n = buf.getNumSamples(), avail = previewBuf.getNumSamples() - previewPos;
    if (avail <= 0 || n > scratch.getNumSamples()) { previewOn = false; return; }

    int usedFirst = 0;
    for (int ch = 0; ch < std::min (2, buf.getNumChannels()); ++ch)
    {
        const int used = interp[ch].process (previewRatio, previewBuf.getReadPointer (std::min (ch, previewBuf.getNumChannels() - 1)) + previewPos,
                                             scratch.getWritePointer (0), n, avail, 0);
        buf.addFrom (ch, 0, scratch, 0, 0, n);
        if (ch == 0) usedFirst = used;
    }
    previewPos += usedFirst;
}

juce::AudioProcessorEditor* BaggiProcessor::createEditor() { return new BaggiEditor (*this); }

void BaggiProcessor::getStateInformation (juce::MemoryBlock& d)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d);
}

void BaggiProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::String BaggiProcessor::getStatus() const { const juce::ScopedLock sl (lock); return status; }
void BaggiProcessor::setStatus (const juce::String& s, float p) { { const juce::ScopedLock sl (lock); status = s; } progress = p; }
std::shared_ptr<baggi::Session> BaggiProcessor::getSession() const { const juce::ScopedLock sl (lock); return session; }

juce::File BaggiProcessor::tempDir() const
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("BAGGI DRUMS");
    d.createDirectory();
    return d;
}

bool BaggiProcessor::readFile (const juce::File& f, juce::AudioBuffer<float>& out, double& sr)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples < 4096) return false;

    sr = r->sampleRate;
    const int n = (int) juce::jmin<juce::int64> (r->lengthInSamples, (juce::int64) (sr * 600.0));   // max 10 min
    out.setSize (2, n);
    r->read (&out, 0, n, 0, true, true);
    if (r->numChannels < 2) out.copyFrom (1, 0, out, 0, 0, n);
    return true;
}

void BaggiProcessor::loadSong (const juce::File& f)
{
    cancelFlag = true;
    worker->stopThread (10000);
    cancelFlag = false;
    pending = f;
    lastFile = f;
    busy = true;
    setStatus ("Leyendo audio...", 0.0f);
    worker->startThread();
    sendChangeMessage();
}

void BaggiProcessor::reanalyse() { if (lastFile.existsAsFile()) loadSong (lastFile); }

void BaggiProcessor::runAnalysis()
{
    juce::AudioBuffer<float> song;
    double sr = 44100.0;
    if (! readFile (pending, song, sr))
    {
        setStatus ("No se pudo leer el archivo", 0.0f);
        busy = false;
        triggerAsyncUpdate();
        return;
    }

    baggi::Analyser an;
    baggi::Analyser::Settings st;
    st.sensitivity  = apvts.getRawParameterValue ("sens")->load();
    st.averageHits  = (int) apvts.getRawParameterValue ("avg")->load();

    auto res = an.run (song, sr, pending.getFileNameWithoutExtension(), st,
                       [this] (float p, const juce::String& m) { setStatus (m, p); }, cancelFlag);

    if (res != nullptr && ! cancelFlag)
    {
        { const juce::ScopedLock sl (lock); session = res; }
        setStatus ("Listo", 1.0f);
    }
    busy = false;
    triggerAsyncUpdate();
}

void BaggiProcessor::handleAsyncUpdate()
{
    if (auto s = getSession())
        if (auto* p = apvts.getParameter ("bpm"))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (40.0, 240.0, s->bpm)));
    sendChangeMessage();
}

//==============================================================================
void BaggiProcessor::audition (int cls)
{
    auto s = getSession();
    if (s == nullptr || s->shots[(size_t) cls].getNumSamples() == 0) return;

    baggi::FinishSettings fs { apvts.getRawParameterValue ("ceil")->load(), apvts.getRawParameterValue ("fade")->load() };
    auto fin = baggi::finishOneShot (s->shots[(size_t) cls], s->sr, cls, fs);
    if (fin.getNumSamples() == 0) return;

    const juce::SpinLock::ScopedLockType l (previewLock);
    previewBuf = std::move (fin);
    previewRatio = s->sr / hostSr;
    previewPos = 0;
    previewOn = true;
    interp[0].reset();
    interp[1].reset();
}

juce::File BaggiProcessor::exportShot (int cls)
{
    auto s = getSession();
    if (s == nullptr || s->shots[(size_t) cls].getNumSamples() == 0) return {};

    baggi::FinishSettings fs { apvts.getRawParameterValue ("ceil")->load(), apvts.getRawParameterValue ("fade")->load() };
    auto fin = baggi::finishOneShot (s->shots[(size_t) cls], s->sr, cls, fs);
    auto f = tempDir().getChildFile (juce::File::createLegalFileName (s->name + "_" + baggi::clsName (cls) + ".wav"));
    return baggi::writeWav (f, fin, s->sr) ? f : juce::File();
}

juce::File BaggiProcessor::exportMidi()
{
    auto s = getSession();
    if (s == nullptr) return {};

    static const int steps[] { 2, 4, 8, 3, 6 };
    const int grid = (int) apvts.getRawParameterValue ("qgrid")->load();
    const double bpm = apvts.getRawParameterValue ("bpm")->load();
    const float str = apvts.getRawParameterValue ("qstr")->load() / 100.0f;

    auto f = tempDir().getChildFile (juce::File::createLegalFileName (s->name + "_BAGGI_DRUMS.mid"));
    return baggi::writeMidi (*s, bpm, steps[juce::jlimit (0, 4, grid)], str, f) ? f : juce::File();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BaggiProcessor(); }
