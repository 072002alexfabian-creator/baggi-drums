#include "PluginEditor.h"

using namespace baggi;

//==============================================================================
// PadCard
//==============================================================================
void PadCard::mouseDrag (const juce::MouseEvent& e)
{
    if (dragged || e.getDistanceFromDragStart() < 8) return;
    dragged = true;
    auto f = proc.exportShot (cls);
    if (f.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

void PadCard::paint (juce::Graphics& g)
{
    const auto& t = *activeTheme();
    const float u = (float) getWidth() / 130.0f;
    auto r = getLocalBounds().toFloat();

    g.setColour (col (t.panel));
    g.fillRoundedRectangle (r, 12.0f * u);
    g.setColour (col (t.edge));
    g.drawRoundedRectangle (r.reduced (0.8f), 12.0f * u, 1.6f);

    auto in = r.reduced (10.0f * u);
    g.setColour (col (t.ink));
    g.setFont (boldFont (19.0f * u));
    g.drawText (clsName (cls), in.removeFromTop (26.0f * u).toNearestInt(), juce::Justification::centred);

    auto wave = in.removeFromTop (96.0f * u);
    g.setColour (col (t.ink).withAlpha (0.10f));
    g.fillRoundedRectangle (wave, 8.0f * u);

    auto s = proc.getSession();
    const bool has = s != nullptr && s->shots[(size_t) cls].getNumSamples() > 0;

    if (has)
    {
        const int w = (int) wave.getWidth();
        if (cached != s || cachedW != w)
        {
            cached = s; cachedW = w;
            const auto& b = s->shots[(size_t) cls];
            const int n = b.getNumSamples();
            peaks.assign ((size_t) w, 0.0f);
            float mx = 1e-9f;
            for (int x = 0; x < w; ++x)
            {
                const int a = (int) ((int64_t) x * n / w), e = std::max (a + 1, (int) ((int64_t) (x + 1) * n / w));
                float p = 0.0f;
                for (int i = a; i < e && i < n; ++i) p = std::max (p, std::abs (b.getSample (0, i)));
                peaks[(size_t) x] = p; mx = std::max (mx, p);
            }
            for (auto& p : peaks) p /= mx;
        }
        juce::Path p;
        const float mid = wave.getCentreY(), hh = wave.getHeight() * 0.46f;
        for (int x = 0; x < w; ++x)
        {
            p.startNewSubPath (wave.getX() + (float) x, mid - peaks[(size_t) x] * hh);
            p.lineTo (wave.getX() + (float) x, mid + peaks[(size_t) x] * hh);
        }
        g.setColour (col (t.accent));
        g.strokePath (p, juce::PathStrokeType (1.5f * u));
    }
    else
    {
        g.setColour (col (t.inkDim));
        g.setFont (boldFont (14.0f * u));
        g.drawText ("sin datos", wave.toNearestInt(), juce::Justification::centred);
    }

    in.removeFromTop (6.0f * u);
    g.setColour (col (t.ink));
    g.setFont (boldFont (15.0f * u));
    g.drawText (has ? juce::String (s->used[(size_t) cls]) + " de " + juce::String (s->total[(size_t) cls]) + " golpes" : "--",
                in.removeFromTop (22.0f * u).toNearestInt(), juce::Justification::centred);

    g.setColour (col (t.inkDim));
    g.setFont (boldFont (12.5f * u));
    g.drawFittedText ("clic: escuchar\narrastra: soltar .wav", in.toNearestInt(), juce::Justification::centredTop, 2);
}

//==============================================================================
// MidiHandle
//==============================================================================
void MidiHandle::mouseDrag (const juce::MouseEvent& e)
{
    if (busyDrag || e.getDistanceFromDragStart() < 8) return;
    busyDrag = true;
    auto f = proc.exportMidi();
    if (f.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
    busyDrag = false;
}

void MidiHandle::paint (juce::Graphics& g)
{
    const auto& t = *activeTheme();
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool ok = proc.getSession() != nullptr;
    g.setGradientFill (juce::ColourGradient (col (t.accent), r.getX(), 0, col (t.accent2), r.getRight(), 0, false));
    g.setOpacity (ok ? 1.0f : 0.35f);
    g.fillRoundedRectangle (r, r.getHeight() * 0.3f);
    g.setColour (col (t.edge));
    g.drawRoundedRectangle (r, r.getHeight() * 0.3f, 1.8f);
    g.setColour (col (t.accent).contrasting (0.95f).withAlpha (ok ? 1.0f : 0.5f));
    g.setFont (boldFont (r.getHeight() * 0.36f));
    g.drawText (ok ? "ARRASTRA EL MIDI AL PIANO ROLL" : "MIDI (analiza una cancion)", getLocalBounds(), juce::Justification::centred);
}

//==============================================================================
// Editor
//==============================================================================
BaggiEditor::BaggiEditor (BaggiProcessor& p)
    : AudioProcessorEditor (&p), proc (p), midiHandle (p)
{
    setLookAndFeel (&lnf);

    for (int i = 0; i < 6; ++i)
    {
        dots[(size_t) i] = std::make_unique<ThemeDot> (i);
        dots[(size_t) i]->onPick = [this] (int idx)
        {
            if (auto* prm = proc.apvts.getParameter ("theme")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) idx));
        };
        addAndMakeVisible (*dots[(size_t) i]);
    }
    for (int c = 0; c < NumCls; ++c) { pads[(size_t) c] = std::make_unique<PadCard> (proc, c); addAndMakeVisible (*pads[(size_t) c]); }

    auto& a = proc.apvts;
    kSens = std::make_unique<Knob> (a, "sens", "SENSIBILIDAD", 2);
    kAvg  = std::make_unique<Knob> (a, "avg",  "PROMEDIO", 0, " golpes");
    kCeil = std::make_unique<Knob> (a, "ceil", "TECHO", 1, " dBTP");
    kFade = std::make_unique<Knob> (a, "fade", "FADE FINAL", 0, " ms");
    kBpm  = std::make_unique<Knob> (a, "bpm",  "TEMPO", 2, " bpm");
    kStr  = std::make_unique<Knob> (a, "qstr", "CUANTIZAR", 0, " %");
    for (auto* k : { kSens.get(), kAvg.get(), kCeil.get(), kFade.get(), kBpm.get(), kStr.get() }) addAndMakeVisible (*k);

    grid.addItemList ({ "1/8", "1/16", "1/32", "1/8T", "1/16T" }, 1);
    gridAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (a, "qgrid", grid);
    addAndMakeVisible (grid);

    for (auto* b : { &loadBtn, &reBtn, &halfBtn, &dblBtn }) addAndMakeVisible (*b);
    addAndMakeVisible (midiHandle);

    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Elige una cancion", juce::File(), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadSong (fc.getResult()); });
    };
    reBtn.onClick  = [this] { proc.reanalyse(); };
    halfBtn.onClick = [this] { scaleBpm (0.5); };
    dblBtn.onClick  = [this] { scaleBpm (2.0); };

    proc.addChangeListener (this);

    setResizable (true, true);
    setResizeLimits (640, 427, 2400, 1600);
    getConstrainer()->setFixedAspectRatio (1.5);
    setSize (960, 640);

    applyTheme ((int) proc.apvts.getRawParameterValue ("theme")->load());
    startTimerHz (20);
}

BaggiEditor::~BaggiEditor()
{
    stopTimer();
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void BaggiEditor::scaleBpm (double k)
{
    if (auto* prm = proc.apvts.getParameter ("bpm"))
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) juce::jlimit (40.0, 240.0, (double) proc.apvts.getRawParameterValue ("bpm")->load() * k)));
}

void BaggiEditor::applyTheme (int idx)
{
    idx = juce::jlimit (0, 5, idx);
    shownTheme = idx;
    activeTheme() = &allThemes()[(size_t) idx];
    lnf.applyColours();
    for (int i = 0; i < 6; ++i) dots[(size_t) i]->selected = (i == idx);
    sendLookAndFeelChange();
    repaint();
}

void BaggiEditor::timerCallback()
{
    const int th = (int) proc.apvts.getRawParameterValue ("theme")->load();
    if (th != shownTheme) applyTheme (th);

    auto s = proc.getSession();
    if (s != lastSession)
    {
        lastSession = s;
        for (auto& p : pads) p->repaint();
        midiHandle.repaint();
    }
    if (proc.isBusy()) repaint (infoRect);
}

bool BaggiEditor::isInterestedInFileDrag (const juce::StringArray& f)
{
    for (auto& s : f)
        if (juce::File (s).hasFileExtension ("wav;mp3;flac;aif;aiff;ogg")) return true;
    return false;
}

void BaggiEditor::filesDropped (const juce::StringArray& f, int, int)
{
    dragOver = false;
    for (auto& s : f)
        if (juce::File (s).hasFileExtension ("wav;mp3;flac;aif;aiff;ogg")) { proc.loadSong (juce::File (s)); break; }
    repaint();
}

//==============================================================================
void BaggiEditor::panel (juce::Graphics& g, juce::Rectangle<float> r, float s)
{
    const auto& t = *activeTheme();
    g.setColour (col (t.panel));
    g.fillRoundedRectangle (r, 14.0f * s);
    g.setColour (col (t.edge));
    g.drawRoundedRectangle (r.reduced (0.8f), 14.0f * s, 1.8f);
}

void BaggiEditor::paintInfo (juce::Graphics& g, juce::Rectangle<float> r, float s)
{
    const auto& t = *activeTheme();
    panel (g, r, s);
    auto in = r.reduced (14.0f * s);
    auto sess = proc.getSession();

    g.setColour (col (t.ink));
    if (proc.isBusy())
    {
        g.setFont (boldFont (22.0f * s));
        g.drawText ("ANALIZANDO", in.removeFromTop (34.0f * s).toNearestInt(), juce::Justification::centredLeft);
        g.setFont (boldFont (14.5f * s));
        g.setColour (col (t.inkDim));
        g.drawFittedText (proc.getStatus(), in.removeFromTop (44.0f * s).toNearestInt(), juce::Justification::topLeft, 2);
        auto bar = in.removeFromTop (16.0f * s);
        g.setColour (col (t.ink).withAlpha (0.18f));
        g.fillRoundedRectangle (bar, bar.getHeight() * 0.5f);
        g.setColour (col (t.accent));
        g.fillRoundedRectangle (bar.withWidth (std::max (bar.getHeight(), bar.getWidth() * proc.getProgress())), bar.getHeight() * 0.5f);
    }
    else if (sess == nullptr)
    {
        g.setFont (boldFont (23.0f * s));
        g.drawFittedText ("SUELTA UNA CANCION AQUI", in.removeFromTop (74.0f * s).toNearestInt(), juce::Justification::centred, 2);
        g.setFont (boldFont (14.0f * s));
        g.setColour (col (t.inkDim));
        g.drawFittedText ("wav  mp3  flac  aiff  ogg\n\nSe detectan tempo, tonalidad,\nkick, snare, clap, hat y perc.\nSe clonan en alta calidad + MIDI.",
                          in.toNearestInt(), juce::Justification::centredTop, 6);
    }
    else
    {
        g.setFont (boldFont (15.0f * s));
        g.drawText (sess->name, in.removeFromTop (22.0f * s).toNearestInt(), juce::Justification::centredLeft);
        in.removeFromTop (8.0f * s);

        auto big = [&] (const juce::String& label, const juce::String& value)
        {
            g.setColour (col (t.inkDim));
            g.setFont (boldFont (13.0f * s));
            g.drawText (label, in.removeFromTop (18.0f * s).toNearestInt(), juce::Justification::centredLeft);
            g.setColour (col (t.ink));
            g.setFont (boldFont (34.0f * s));
            g.drawText (value, in.removeFromTop (46.0f * s).toNearestInt(), juce::Justification::centredLeft);
        };
        big ("TEMPO DETECTADO", juce::String (sess->bpm, 2) + " BPM");
        big ("TONALIDAD", sess->keyName);

        int total = 0;
        for (int c = 0; c < NumCls; ++c) total += sess->total[(size_t) c];
        g.setColour (col (t.inkDim));
        g.setFont (boldFont (13.5f * s));
        g.drawText (juce::String (total) + " golpes detectados", in.removeFromTop (20.0f * s).toNearestInt(), juce::Justification::centredLeft);
    }

    if (dragOver)
    {
        g.setColour (col (t.accent));
        g.drawRoundedRectangle (r.reduced (3.0f), 14.0f * s, 4.0f);
    }
}

void BaggiEditor::paint (juce::Graphics& g)
{
    const auto& t = *activeTheme();
    const float s = (float) getWidth() / 960.0f;
    const int h1 = (int) (64 * s), h2 = (int) (364 * s);

    g.fillAll (col (t.band3));
    g.setColour (col (t.band1)); g.fillRect (0, 0, getWidth(), h1);
    g.setColour (col (t.band2)); g.fillRect (0, h1, getWidth(), h2 - h1);
    g.setColour (col (t.band3)); g.fillRect (0, h2, getWidth(), getHeight() - h2);

    // logo
    g.setColour (col (t.ink));
    g.setFont (juce::Font (juce::FontOptions (36.0f * s, juce::Font::bold).withKerningFactor (0.16f)));
    g.drawText ("BAGGI", (int) (20 * s), (int) (6 * s), (int) (190 * s), (int) (46 * s), juce::Justification::centredLeft);
    g.fillRect ((int) (24 * s), (int) (52 * s), (int) (92 * s), std::max (2, (int) (4 * s)));
    g.setColour (col (t.accent2));
    g.setFont (juce::Font (juce::FontOptions (36.0f * s, juce::Font::bold).withKerningFactor (0.16f)));
    g.drawText ("DRUMS", (int) (200 * s), (int) (6 * s), (int) (200 * s), (int) (46 * s), juce::Justification::centredLeft);

    paintInfo (g, infoRect.toFloat(), s);

    panel (g, leftRect.toFloat(), s);
    panel (g, rightRect.toFloat(), s);

    g.setColour (col (t.ink));
    g.setFont (boldFont (13.0f * s));
    g.drawText ("EXTRACCION", leftRect.getX() + (int) (14 * s), leftRect.getY() + (int) (6 * s), (int) (200 * s), (int) (18 * s), juce::Justification::centredLeft);
    g.drawText ("MIDI / REJILLA", rightRect.getX() + (int) (14 * s), rightRect.getY() + (int) (6 * s), (int) (200 * s), (int) (18 * s), juce::Justification::centredLeft);
}

void BaggiEditor::resized()
{
    const float s = (float) getWidth() / 960.0f;
    auto I = [s] (float v) { return (int) std::round (v * s); };

    auto r = getLocalBounds();
    auto header = r.removeFromTop (I (64));
    auto mid    = r.removeFromTop (I (300));
    auto bottom = r;

    auto d = header.reduced (I (14), I (12));
    for (int i = 5; i >= 0; --i) { dots[(size_t) i]->setBounds (d.removeFromRight (I (38))); d.removeFromRight (I (4)); }

    auto m = mid.reduced (I (14), I (14));
    infoRect = m.removeFromLeft (I (250));
    m.removeFromLeft (I (12));
    const int gap = I (10), cw = (m.getWidth() - 4 * gap) / 5;
    for (int i = 0; i < NumCls; ++i) { pads[(size_t) i]->setBounds (m.removeFromLeft (cw)); m.removeFromLeft (gap); }

    auto b = bottom.reduced (I (14), I (14));
    leftRect = b.removeFromLeft (I (560));
    b.removeFromLeft (I (12));
    rightRect = b;

    auto lk = leftRect.reduced (I (10)).withTrimmedTop (I (16));
    auto btnRow = lk.removeFromBottom (I (44));
    const int kw = lk.getWidth() / 4;
    kSens->setBounds (lk.removeFromLeft (kw));
    kAvg->setBounds  (lk.removeFromLeft (kw));
    kCeil->setBounds (lk.removeFromLeft (kw));
    kFade->setBounds (lk.removeFromLeft (kw));
    loadBtn.setBounds (btnRow.removeFromLeft (I (210)));
    btnRow.removeFromLeft (I (10));
    reBtn.setBounds (btnRow.removeFromLeft (I (180)));

    auto rk = rightRect.reduced (I (10)).withTrimmedTop (I (16));
    midiHandle.setBounds (rk.removeFromBottom (I (50)));
    rk.removeFromBottom (I (8));
    kBpm->setBounds (rk.removeFromLeft (I (112)));
    kStr->setBounds (rk.removeFromLeft (I (112)));
    auto col3 = rk.reduced (I (6), I (10));
    grid.setBounds (col3.removeFromTop (I (38)));
    col3.removeFromTop (I (10));
    halfBtn.setBounds (col3.removeFromLeft (col3.getWidth() / 2 - I (3)));
    col3.removeFromLeft (I (6));
    dblBtn.setBounds (col3);
}
