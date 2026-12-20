#include "PluginEditor.h"

using namespace baggi;

//==============================================================================
// WaveDisplay
//==============================================================================
bool WaveDisplay::isLoaded() const
{
    auto s = proc.getSession();
    return s != nullptr && ! proc.isBusy() && ! s->shots[(size_t) cls].empty();
}

WaveDisplay::Geo WaveDisplay::geo() const
{
    Geo q;
    const float u = (float) getHeight() / 250.0f;
    auto r = getLocalBounds().toFloat().reduced (3.0f * u);
    q.wa = r.reduced (36.0f * u, 0.0f).withTrimmedTop (52.0f * u).withTrimmedBottom (48.0f * u);

    const auto& rd = proc.rendered (cls);
    q.axisMs = rd.axisMs; q.startMs = rd.startMs; q.endMs = rd.endMs;
    auto X = [&] (double ms) { return q.wa.getX() + (float) (ms / q.axisMs) * q.wa.getWidth(); };
    q.xs = X (q.startMs);
    q.xe = X (q.endMs);
    const double fade = proc.apvts.getRawParameterValue ("fade")->load();
    const float fpx = juce::jmin ((float) (fade / q.axisMs) * q.wa.getWidth(), (q.xe - q.xs) * 0.4f);
    q.xf = q.xe - fpx;
    return q;
}

int WaveDisplay::hitHandle (juce::Point<float> p) const
{
    if (! isLoaded()) return 0;
    const float u = (float) getHeight() / 250.0f;
    auto q = geo();
    const float rad = 16.0f * u;
    if (p.getDistanceFrom ({ q.xf, q.wa.getY() }) < rad) return 2;
    if (p.getDistanceFrom ({ q.xs, q.wa.getY() }) < rad) return 1;
    return 0;
}

void WaveDisplay::moveHandle (float x)
{
    auto q = geo();
    auto toMs = [&] (float px) { return juce::jlimit (0.0, q.axisMs, (double) ((px - q.wa.getX()) / q.wa.getWidth()) * q.axisMs); };
    double s = q.startMs, e = q.endMs;
    if (dragMode == 1)
        s = juce::jlimit (0.0, q.endMs - 8.0, toMs (x));
    else
    {
        const double fadeShown = (double) ((q.xe - q.xf) / q.wa.getWidth()) * q.axisMs;
        e = juce::jlimit (q.startMs + 8.0, q.axisMs, toMs (x) + fadeShown);
    }
    proc.setTrim (cls, s, e);
    repaint();
}

void WaveDisplay::mouseDown (const juce::MouseEvent& e) { dragMode = hitHandle (e.position); dragged = false; }

void WaveDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMode != 0) { moveHandle (e.position.x); return; }
    if (dragged || e.getDistanceFromDragStart() < 8 || ! isLoaded()) return;
    dragged = true;
    auto f = proc.exportShot (cls);
    if (f.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

void WaveDisplay::mouseUp (const juce::MouseEvent& e)
{
    if (dragMode == 0 && ! dragged && e.mouseWasClicked())
    {
        if (isLoaded()) proc.audition (cls);
        else if (! proc.isBusy() && proc.getSession() == nullptr && onChooseFile) onChooseFile();
    }
    dragMode = 0;
}

void WaveDisplay::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (hitHandle (e.position) != 0 ? juce::MouseCursor::LeftRightResizeCursor
                    : isLoaded() ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::PointingHandCursor);
}

void WaveDisplay::paintEmpty (juce::Graphics& g, juce::Rectangle<float> r, float u)
{
    const auto& t = *activeTheme();
    auto sess = proc.getSession();

    juce::Path rr, dashed;
    rr.addRoundedRectangle (r.reduced (4.0f * u), 24.0f * u);
    const float dash[] { 11.0f * u, 8.0f * u };
    juce::PathStrokeType (3.0f * u).createDashedStroke (dashed, rr, dash, 2);
    g.setColour (dropHighlight ? col (t.accent) : col (t.ink));
    g.fillPath (dashed);
    if (dropHighlight) { g.setColour (col (t.accent).withAlpha (0.14f)); g.fillRoundedRectangle (r.reduced (6.0f * u), 22.0f * u); }

    auto c = r.getCentre();
    g.setColour (col (t.ink));

    if (proc.isBusy())
    {
        g.setFont (boldFont (30.0f * u));
        g.drawText ("ANALIZANDO", juce::Rectangle<float> (r.getWidth(), 40.0f * u).withCentre ({ c.x, c.y - 34.0f * u }).toNearestInt(), juce::Justification::centred);
        g.setFont (boldFont (15.0f * u));
        g.setColour (col (t.muted));
        g.drawText (proc.getStatus(), juce::Rectangle<float> (r.getWidth(), 24.0f * u).withCentre ({ c.x, c.y + 4.0f * u }).toNearestInt(), juce::Justification::centred);
        auto bar = juce::Rectangle<float> (r.getWidth() * 0.5f, 18.0f * u).withCentre ({ c.x, c.y + 42.0f * u });
        chunkyBox (g, bar, bar.getHeight() * 0.5f, col (t.panel), col (t.ink), 2.4f * u, 0.0f);
        auto fill = bar.reduced (3.0f * u);
        g.setColour (col (t.accent));
        g.fillRoundedRectangle (fill.withWidth (std::max (fill.getHeight(), fill.getWidth() * proc.getProgress())), fill.getHeight() * 0.5f);
        return;
    }

    if (sess != nullptr)   // hay cancion pero no golpes de este instrumento
    {
        g.setFont (boldFont (26.0f * u));
        g.drawText ("SIN GOLPES DE ESTE TIPO", r.toNearestInt(), juce::Justification::centred);
        g.setFont (boldFont (14.0f * u));
        g.setColour (col (t.muted));
        g.drawText ("sube la SENSIBILIDAD y pulsa RE-ANALIZAR", r.translated (0.0f, 34.0f * u).toNearestInt(), juce::Justification::centred);
        return;
    }

    // flecha de descarga
    juce::Path a;
    const float ax = c.x, ay = c.y - 66.0f * u, k = 11.0f * u;
    a.startNewSubPath (ax, ay);          a.lineTo (ax, ay + k * 1.7f);
    a.startNewSubPath (ax - k, ay + k * 0.7f); a.lineTo (ax, ay + k * 1.7f); a.lineTo (ax + k, ay + k * 0.7f);
    a.startNewSubPath (ax - k * 1.1f, ay + k * 2.4f); a.lineTo (ax + k * 1.1f, ay + k * 2.4f);
    g.strokePath (a, juce::PathStrokeType (3.2f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setFont (boldFont (34.0f * u));
    g.drawText (U8 ("SUELTA UNA CANCI\xC3\x93N"), juce::Rectangle<float> (r.getWidth(), 44.0f * u).withCentre ({ c.x, c.y + 6.0f * u }).toNearestInt(), juce::Justification::centred);
    g.setFont (boldFont (15.0f * u));
    g.drawText (U8 ("o haz clic para elegir un archivo \xC2\xB7 WAV \xC2\xB7 MP3 \xC2\xB7 FLAC \xC2\xB7 AIFF"),
                juce::Rectangle<float> (r.getWidth(), 24.0f * u).withCentre ({ c.x, c.y + 44.0f * u }).toNearestInt(), juce::Justification::centred);
}

void WaveDisplay::paint (juce::Graphics& g)
{
    const auto& t = *activeTheme();
    const float u = (float) getHeight() / 250.0f;
    auto r = getLocalBounds().toFloat().reduced (3.0f * u);

    if (! isLoaded()) { paintEmpty (g, r, u); return; }

    const auto& rd = proc.rendered (cls);
    auto sess = proc.getSession();
    if (rd.view.getNumSamples() == 0) { paintEmpty (g, r, u); return; }

    chunkyBox (g, r, 24.0f * u, col (t.dispBg), col (t.ink), 3.2f * u, 0.0f);
    auto q = geo();
    const auto wave = col (t.dispWave);

    // linea base
    g.setColour (wave.withAlpha (0.28f));
    g.fillRect (q.wa.getX(), q.wa.getCentreY() - 0.75f * u, q.wa.getWidth(), 1.5f * u);

    // onda (min/max por columna), atenuada fuera de [inicio, final]
    const int w = std::max (1, (int) q.wa.getWidth());
    const int axisSamples = std::min (rd.view.getNumSamples(), (int) (q.axisMs * 0.001 * rd.sr));
    const float* L = rd.view.getReadPointer (0);
    const float* R = rd.view.getReadPointer (rd.view.getNumChannels() > 1 ? 1 : 0);
    juce::Path p;
    const float mid = q.wa.getCentreY(), hh = q.wa.getHeight() * 0.5f / 0.9f;
    for (int x = 0; x < w; ++x)
    {
        const int a = (int) ((int64_t) x * axisSamples / w), b = std::max (a + 1, (int) ((int64_t) (x + 1) * axisSamples / w));
        float mn = 0.0f, mx = 0.0f;
        for (int i = a; i < b && i < axisSamples; ++i) { const float v = 0.5f * (L[i] + R[i]); mn = std::min (mn, v); mx = std::max (mx, v); }
        p.startNewSubPath (q.wa.getX() + (float) x, mid - mx * hh);
        p.lineTo (q.wa.getX() + (float) x, mid - mn * hh + 0.6f);
    }
    const juce::PathStrokeType stroke (2.4f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.saveState();
    g.setColour (wave.withAlpha (0.25f));
    g.strokePath (p, stroke);
    g.reduceClipRegion (juce::Rectangle<float> (q.xs, r.getY(), std::max (1.0f, q.xe - q.xs), r.getHeight()).toNearestInt());
    g.setColour (wave);
    g.strokePath (p, stroke);
    g.restoreState();

    // asas: inicio (linea vertical) y final (diagonal = fade)
    const auto handleFill = col (t.dispBg).contrasting (1.0f);
    const float rad = 10.5f * u, top = q.wa.getY(), bot = q.wa.getBottom();
    g.setColour (wave);
    g.drawLine (q.xs, top, q.xs, bot, 2.4f * u);
    g.drawLine (q.xf, top, q.xe, bot, 2.4f * u);
    for (float hx : { q.xs, q.xf })
    {
        g.setColour (handleFill);
        g.fillEllipse (hx - rad, top - rad, rad * 2.0f, rad * 2.0f);
        g.setColour (col (t.accent));
        g.drawEllipse (hx - rad + 1.5f * u, top - rad + 1.5f * u, rad * 2.0f - 3.0f * u, rad * 2.0f - 3.0f * u, 3.0f * u);
    }

    // etiquetas
    auto inner = r.reduced (10.0f * u);
    drawBadge (g, "ARRASTRA LA ONDA A LA PLAYLIST", { r.getCentreX(), r.getY() + 17.0f * u }, 11.5f * u, inner);
    drawBadge (g, "CLONADO DE " + juce::String (sess->used[(size_t) cls]) + " DE " + juce::String (sess->total[(size_t) cls]) + " GOLPES",
               { r.getX() + 120.0f * u, r.getBottom() - 21.0f * u }, 11.5f * u, inner);
    drawBadge (g, juce::String ((int) std::round (q.endMs - q.startMs)) + " ms", { q.xe, r.getBottom() - 21.0f * u }, 12.5f * u, inner);
}

//==============================================================================
// BaggiEditor
//==============================================================================
BaggiEditor::BaggiEditor (BaggiProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p)
{
    setLookAndFeel (&lnf);

    for (int c = 0; c < NumCls; ++c)
    {
        tabs[(size_t) c] = std::make_unique<TabButton> (clsName (c));
        tabs[(size_t) c]->onClick = [this, c] { selectClass (c); };
        addAndMakeVisible (*tabs[(size_t) c]);
    }
    addAndMakeVisible (display);
    display.onChooseFile = [this] { openChooser(); };

    auto& a = proc.apvts;
    sClean = std::make_unique<PillSlider> (a, "clean", "CLEAN", 0, " %", 2.6f, 2.8f);
    sSens  = std::make_unique<PillSlider> (a, "sens",  "SENSIBILIDAD", 2, "", 5.6f, 2.6f);
    sAvg   = std::make_unique<PillSlider> (a, "avg",   "PROMEDIO", 0, " golpes", 4.2f, 4.0f);
    sCeil  = std::make_unique<PillSlider> (a, "ceil",  "TECHO", 1, " dBTP", 3.0f, 4.0f);
    sFade  = std::make_unique<PillSlider> (a, "fade",  "FADE FINAL", 0, " ms", 4.4f, 3.2f);
    sBpm   = std::make_unique<PillSlider> (a, "bpm",   "TEMPO", 2, " bpm", 3.0f, 4.2f);
    sQstr  = std::make_unique<PillSlider> (a, "qstr",  "CUANTIZAR", 0, " %", 4.2f, 2.8f);
    for (auto* s : { sClean.get(), sSens.get(), sAvg.get(), sCeil.get(), sFade.get(), sBpm.get(), sQstr.get() }) addAndMakeVisible (*s);

    grid.addItemList ({ "1/8", "1/16", "1/32", "1/8T", "1/16T" }, 1);
    gridAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (a, "qgrid", grid);
    addAndMakeVisible (grid);

    for (auto* b : { &openBtn, &reBtn, &halfBtn, &dblBtn }) addAndMakeVisible (*b);
    addAndMakeVisible (themePill);
    addAndMakeVisible (prevBtn);
    addAndMakeVisible (nextBtn);
    addAndMakeVisible (flBtn);
    addAndMakeVisible (midiBtn);

    themePill.onClick = [this]
    {
        if (auto* prm = proc.apvts.getParameter ("theme"))
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) ((shownTheme + 1) % (int) allThemes().size())));
    };
    openBtn.onClick = [this] { openChooser(); };
    reBtn.onClick   = [this] { proc.reanalyse(); };
    halfBtn.onClick = [this] { scaleBpm (0.5); };
    dblBtn.onClick  = [this] { scaleBpm (2.0); };
    prevBtn.onClick = [this] { stepPick (-1); };
    nextBtn.onClick = [this] { stepPick (+1); };

    flBtn.getFile = [this] { return proc.exportShot (curCls); };
    flBtn.active  = [this] { return proc.rendered (curCls).out.getNumSamples() > 0; };
    midiBtn.getFile = [this] { return proc.exportMidi(); };
    midiBtn.active  = [this] { return proc.getSession() != nullptr; };

    proc.addChangeListener (this);

    setResizable (true, true);
    setResizeLimits (640, 427, 2400, 1600);
    getConstrainer()->setFixedAspectRatio (1.5);
    setSize (960, 640);

    applyTheme ((int) proc.apvts.getRawParameterValue ("theme")->load());
    refreshSession();
    startTimerHz (20);
}

BaggiEditor::~BaggiEditor()
{
    stopTimer();
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void BaggiEditor::openChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Elige una cancion", juce::File(), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadSong (fc.getResult()); });
}

void BaggiEditor::scaleBpm (double k)
{
    if (auto* prm = proc.apvts.getParameter ("bpm"))
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) juce::jlimit (40.0, 240.0, (double) proc.apvts.getRawParameterValue ("bpm")->load() * k)));
}

void BaggiEditor::applyTheme (int idx)
{
    idx = juce::jlimit (0, (int) allThemes().size() - 1, idx);
    shownTheme = idx;
    activeTheme() = &allThemes()[(size_t) idx];
    lnf.applyColours();
    themePill.label = allThemes()[(size_t) ((idx + 1) % (int) allThemes().size())].name;
    sendLookAndFeelChange();
    repaint();
}

void BaggiEditor::selectClass (int c)
{
    curCls = c;
    display.cls = c;
    for (int i = 0; i < NumCls; ++i) tabs[(size_t) i]->selected = (i == c);
    repaint();
}

void BaggiEditor::stepPick (int d)
{
    const int n = proc.pickCount (curCls);
    if (n <= 1) return;
    proc.setPick (curCls, (proc.getPick (curCls) + d + n) % n);
    repaint();
}

void BaggiEditor::refreshSession()
{
    auto s = proc.getSession();
    lastSession = s;
    for (int c = 0; c < NumCls; ++c)
    {
        auto& tb = *tabs[(size_t) c];
        tb.hasData = s != nullptr && ! s->shots[(size_t) c].empty();
        tb.sub = s != nullptr ? juce::String (s->total[(size_t) c]) + " golpes" : juce::String ("-- golpes");
    }
    if (s != nullptr && s->shots[(size_t) curCls].empty())
        for (int c = 0; c < NumCls; ++c) if (! s->shots[(size_t) c].empty()) { curCls = c; break; }
    selectClass (curCls);
    repaint();
}

void BaggiEditor::timerCallback()
{
    const int th = (int) proc.apvts.getRawParameterValue ("theme")->load();
    if (th != shownTheme) applyTheme (th);
    if (proc.getSession() != lastSession) refreshSession();
    if (proc.isBusy()) { display.repaint(); repaint (footRect); }
}

bool BaggiEditor::isInterestedInFileDrag (const juce::StringArray& f)
{
    for (auto& s : f) if (juce::File (s).hasFileExtension ("wav;mp3;flac;aif;aiff;ogg")) return true;
    return false;
}

void BaggiEditor::filesDropped (const juce::StringArray& f, int, int)
{
    display.dropHighlight = false;
    for (auto& s : f)
        if (juce::File (s).hasFileExtension ("wav;mp3;flac;aif;aiff;ogg")) { proc.loadSong (juce::File (s)); break; }
    repaint();
}

//==============================================================================
void BaggiEditor::paint (juce::Graphics& g)
{
    const auto& t = *activeTheme();
    const float s = (float) getWidth() / 960.0f;
    auto I = [s] (float v) { return (int) std::round (v * s); };

    g.fillAll (col (t.bg));
    drawLogo (g, { (float) I (22), (float) I (10), (float) I (440), (float) I (46) });

    // fila GOLPE
    {
        const int y = I (396), h = I (48);
        g.setColour (col (t.ink));
        g.setFont (boldFont ((float) h * 0.30f));
        g.drawText ("GOLPE", golpeRect.getX(), y, I (70), h, juce::Justification::centredLeft);
        const int n = proc.pickCount (curCls);
        g.setFont (boldFont ((float) h * 0.42f));
        g.drawText (n > 0 ? juce::String (proc.getPick (curCls) + 1) + " / " + juce::String (n) : juce::String ("-/-"),
                    golpeRect.getX() + I (118), y, I (76), h, juce::Justification::centred);
    }

    // pastilla TONO
    {
        auto sess = proc.getSession();
        auto r = keyRect.toFloat().reduced (2.0f).withTrimmedBottom (3.0f);
        chunkyBox (g, r, r.getHeight() * 0.3f, col (t.panel), col (t.ink), 2.4f, 3.0f);
        g.setColour (col (t.ink));
        g.setFont (boldFont (r.getHeight() * 0.46f));
        g.drawText ("TONO   " + (sess != nullptr ? sess->keyName : juce::String ("--")), r.toNearestInt(), juce::Justification::centred);
    }

    // pie
    {
        auto sess = proc.getSession();
        g.setColour (col (t.footBg));
        g.fillRect (footRect);
        g.setColour (col (t.accent));
        g.fillRect (footRect.getX(), footRect.getY(), footRect.getWidth(), std::max (2, I (3)));

        juce::String msg;
        if (proc.isBusy())            msg = proc.getStatus();
        else if (sess == nullptr)     msg = U8 ("Arrastra una canci\xC3\xB3n para empezar");
        else                          msg = U8 ("Arrastra el WAV a la Playlist \xC2\xB7 32 bits float / ") + juce::String (sess->sr / 1000.0, 1) + " kHz";
        g.setColour (col (t.footInk));
        g.setFont (boldFont ((float) I (13.5f)));
        g.drawText (msg, footRect.getX() + I (22), footRect.getY() + I (3), I (640), footRect.getHeight() - I (3), juce::Justification::centredLeft);

        juce::Rectangle<float> b ((float) I (190), (float) I (22));
        b.setCentre ({ (float) (footRect.getRight() - I (22) - I (95)), (float) footRect.getCentreY() + (float) I (1.5f) });
        chunkyBox (g, b, b.getHeight() * 0.5f, col (t.accent), col (t.onAccent), 2.2f, 0.0f);
        g.setColour (col (t.onAccent));
        g.setFont (boldFont ((float) I (12.0f)));
        g.drawText ("CLON PRO: ACTIVADO", b.toNearestInt(), juce::Justification::centred);
    }
}

void BaggiEditor::resized()
{
    const float s = (float) getWidth() / 960.0f;
    auto I = [s] (float v) { return (int) std::round (v * s); };
    const int mx = I (20), W = getWidth();

    // cabecera
    themePill.setBounds (W - mx - I (176), I (11), I (176), I (44));
    openBtn.setBounds (themePill.getX() - I (118), I (11), I (108), I (44));

    // pestañas
    const int gap = I (12), tw = (W - 2 * mx - 4 * gap) / 5;
    for (int i = 0; i < NumCls; ++i) tabs[(size_t) i]->setBounds (mx + i * (tw + gap), I (70), tw, I (62));

    // pantalla
    display.setBounds (mx, I (138), W - 2 * mx, I (250));

    // fila 1: golpe / clean / arrastrar
    const int y1 = I (396), h1 = I (48);
    golpeRect = { mx, y1, I (250), h1 };
    prevBtn.setBounds (mx + I (68), y1, h1, h1);
    nextBtn.setBounds (mx + I (200), y1, h1, h1);
    flBtn.setBounds (W - mx - I (300), y1 - I (2), I (300), h1 + I (4));
    sClean->setBounds (mx + I (282), y1 + I (6), W - 2 * mx - I (282) - I (300) - I (22), I (34));

    // opciones (2 columnas)
    const int colGap = I (20), colW = (W - 2 * mx - colGap) / 2, rx = mx + colW + colGap;
    const int rowH = I (32), r0 = I (456), step = I (38);
    auto row = [&] (int k) { return r0 + k * step; };
    sSens->setBounds (mx, row (0), colW, rowH);
    sAvg->setBounds  (mx, row (1), colW, rowH);
    sCeil->setBounds (mx, row (2), colW, rowH);
    sFade->setBounds (mx, row (3), colW, rowH);

    sBpm->setBounds (rx, row (0), colW - I (96), rowH);
    halfBtn.setBounds (rx + colW - I (90), row (0), I (42), rowH);
    dblBtn.setBounds  (rx + colW - I (44), row (0), I (44), rowH);
    sQstr->setBounds (rx, row (1), colW - I (104), rowH);
    grid.setBounds   (rx + colW - I (98), row (1), I (98), rowH);
    keyRect = { rx, row (2), colW / 2 - I (6), rowH };
    reBtn.setBounds (rx + colW / 2 + I (6), row (2), colW / 2 - I (6), rowH);
    midiBtn.setBounds (rx, row (3) - I (2), colW, rowH + I (6));

    footRect = { 0, I (608), W, getHeight() - I (608) };
}
