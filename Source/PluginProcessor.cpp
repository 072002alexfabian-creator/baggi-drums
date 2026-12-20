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
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "clean", 1 }, "Clean", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "theme", 1 }, "Tema",
                 StringArray { "NEGRO", "CLARO", "PLOMO", "LILA", "VOLT", "SUNSET", "OCEAN" }, 0));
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
        ++serial;
        setStatus ("Listo", 1.0f);
    }
    busy = false;
    triggerAsyncUpdate();
}

void BaggiProcessor::handleAsyncUpdate()
{
    pick.fill (0);
    startMs.fill (0.0);
    endMs.fill (0.0);
    if (auto s = getSession())
        if (auto* p = apvts.getParameter ("bpm"))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (40.0, 240.0, s->bpm)));
    sendChangeMessage();
}

//==============================================================================
int BaggiProcessor::pickCount (int cls) const
{
    auto s = getSession();
    return s != nullptr ? (int) s->shots[(size_t) cls].size() : 0;
}

void BaggiProcessor::setPick (int cls, int idx)
{
    pick[(size_t) cls] = juce::jmax (0, idx);
    startMs[(size_t) cls] = 0.0;
    endMs[(size_t) cls] = 0.0;
}

void BaggiProcessor::setTrim (int cls, double s, double e) { startMs[(size_t) cls] = s; endMs[(size_t) cls] = e; }

const BaggiProcessor::Rendered& BaggiProcessor::rendered (int cls)
{
    static const Rendered empty;
    auto s = getSession();
    if (s == nullptr || s->shots[(size_t) cls].empty()) return empty;

    auto& ce = cache[(size_t) cls];
    const int idx = juce::jlimit (0, (int) s->shots[(size_t) cls].size() - 1, pick[(size_t) cls]);
    const double clean = apvts.getRawParameterValue ("clean")->load() / 100.0;
    const double ceilDb = apvts.getRawParameterValue ("ceil")->load();
    const double fadeMs = apvts.getRawParameterValue ("fade")->load();
    const double st = startMs[(size_t) cls], en = endMs[(size_t) cls];

    const std::array<double, 8> key { (double) serial.load(), (double) idx, clean, ceilDb, fadeMs, st, en, 0.0 };
    if (ce.valid && ce.key == key) return ce.r;

    const auto& sh = s->shots[(size_t) cls][(size_t) idx];
    const int n = std::min (sh.raw.getNumSamples(), sh.clean.getNumSamples());
    juce::AudioBuffer<float> mix (2, n);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < n; ++i)
            mix.setSample (ch, i, (float) ((1.0 - clean) * sh.raw.getSample (ch, i) + clean * sh.clean.getSample (ch, i)));

    // vista sin recortar + duracion automatica (solo dependen de golpe / clean / techo)
    const std::array<double, 5> akey { (double) serial.load(), (double) idx, clean, ceilDb, 0.0 };
    if (! ce.autoValid || ce.autoKey != akey)
    {
        auto a = baggi::finishOneShot (mix, s->sr, cls, { (float) ceilDb, (float) fadeMs, 0.0f, 0.0f });
        ce.autoMs = a.getNumSamples() > 0 ? a.getNumSamples() * 1000.0 / s->sr : 200.0;
        ce.r.view = baggi::finishOneShot (mix, s->sr, cls, { (float) ceilDb, 5.0f, 0.0f, (float) (baggi::clsSeconds (cls) * 1000.0) });
        ce.autoKey = akey;
        ce.autoValid = true;
    }

    const double viewMs = ce.r.view.getNumSamples() * 1000.0 / s->sr;
    ce.r.sr = s->sr;
    ce.r.autoMs = ce.autoMs;
    ce.r.axisMs = juce::jlimit (80.0, std::max (80.0, viewMs), ce.autoMs * 1.6);
    ce.r.startMs = st;
    ce.r.endMs = std::max (en > 0.0 ? en : ce.autoMs, st + 8.0);
    ce.r.out = baggi::finishOneShot (mix, s->sr, cls,
                                     { (float) ceilDb, (float) fadeMs, (float) st, en > 0.0 ? (float) std::max (8.0, en - st) : 0.0f });
    ce.key = key;
    ce.valid = true;
    return ce.r;
}

void BaggiProcessor::audition (int cls)
{
    const auto& r = rendered (cls);
    auto s = getSession();
    if (s == nullptr || r.out.getNumSamples() == 0) return;

    const juce::SpinLock::ScopedLockType l (previewLock);
    previewBuf = r.out;
    previewRatio = s->sr / hostSr;
    previewPos = 0;
    previewOn = true;
    interp[0].reset();
    interp[1].reset();
}

juce::File BaggiProcessor::exportShot (int cls)
{
    auto s = getSession();
    const auto& r = rendered (cls);
    if (s == nullptr || r.out.getNumSamples() == 0) return {};

    auto f = tempDir().getChildFile (juce::File::createLegalFileName (
                 s->name + "_" + baggi::clsName (cls) + "_" + juce::String (pick[(size_t) cls] + 1) + ".wav"));
    return baggi::writeWav (f, r.out, s->sr) ? f : juce::File();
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
