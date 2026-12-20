#pragma once
// BAGGI DRUMS - sistema visual estilo "GRAVITY": bordes gruesos, sombras duras, verde neon, tipografia en negrita.
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <functional>

namespace baggi
{
//==============================================================================
// 7 temas: solidos NEGRO, CLARO, PLOMO, LILA  +  tricolor VOLT, SUNSET, OCEAN (fondo + acento + segundo acento)
struct Theme
{
    const char* name;
    bool tricolor;
    juce::uint32 bg, ink, accent, accent2, onAccent, panel, muted, dispBg, dispWave, footBg, footInk;
};

inline const std::array<Theme, 7>& allThemes()
{
    static const std::array<Theme, 7> t {{
        //  nombre    tri    bg          ink         accent      accent2     onAccent    panel       muted       dispBg      dispWave    footBg      footInk
        { "NEGRO",  false, 0xff121315, 0xfff0f0e8, 0xffccff00, 0xfff0f0e8, 0xff111111, 0xff25272b, 0xff6b6e75, 0xfff0f0e8, 0xff111111, 0xfff0f0e8, 0xff111111 },
        { "CLARO",  false, 0xfff0f0e8, 0xff111111, 0xffccff00, 0xff111111, 0xff111111, 0xffffffff, 0xff9a9a94, 0xff121315, 0xffccff00, 0xff121315, 0xfff0f0e8 },
        { "PLOMO",  false, 0xff3d4148, 0xfff4f6f9, 0xffc9d6ea, 0xfff4f6f9, 0xff14161a, 0xff4d525b, 0xff8a909b, 0xff1f2226, 0xffc9d6ea, 0xffe6e9ef, 0xff14161a },
        { "LILA",   false, 0xff2a1e47, 0xfff3eaff, 0xffc79bff, 0xfff3eaff, 0xff1a1030, 0xff3b2c63, 0xff8573b0, 0xfff3eaff, 0xff2a1e47, 0xfff3eaff, 0xff1a1030 },
        { "VOLT",   true,  0xff0e0e10, 0xfff0f0e8, 0xffccff00, 0xffff2e93, 0xff111111, 0xff22222a, 0xff6b6e75, 0xff1a1a22, 0xffccff00, 0xffff2e93, 0xff111111 },
        { "SUNSET", true,  0xfffff1e0, 0xff2a0f2e, 0xffff7a3c, 0xff7b3fe4, 0xff1c0a1f, 0xffffffff, 0xffa08aa5, 0xff2a0f2e, 0xffffc371, 0xff7b3fe4, 0xfffff1e0 },
        { "OCEAN",  true,  0xff06193a, 0xffe6f4ff, 0xff2ee6d6, 0xffffd23f, 0xff06193a, 0xff0e2a5c, 0xff5f7aa8, 0xffe6f4ff, 0xff06193a, 0xffffd23f, 0xff06193a },
    }};
    return t;
}

inline const Theme*& activeTheme() { static const Theme* t = &allThemes()[0]; return t; }
inline juce::Colour col (juce::uint32 c) { return juce::Colour (c); }
inline juce::Font boldFont (float px) { return juce::Font (juce::FontOptions (px, juce::Font::bold)); }
inline juce::String U8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

inline float textWidth (const juce::Font& f, const juce::String& s)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, s, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}

// caja gruesa con sombra dura inferior
inline void chunkyBox (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour fill,
                       juce::Colour line, float thick, float shadow)
{
    if (shadow > 0.0f) { g.setColour (line); g.fillRoundedRectangle (r.translated (0.0f, shadow), radius); }
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (line);
    g.drawRoundedRectangle (r.reduced (thick * 0.5f), radius, thick);
}

// etiqueta redonda (pildora) con texto; devuelve su rectangulo
inline juce::Rectangle<float> drawBadge (juce::Graphics& g, const juce::String& text, juce::Point<float> centre,
                                         float px, juce::Rectangle<float> limit = {})
{
    const auto& t = *activeTheme();
    auto f = boldFont (px);
    const float w = textWidth (f, text) + px * 1.5f, h = px * 1.75f;
    juce::Rectangle<float> r (w, h);
    r.setCentre (centre);
    if (! limit.isEmpty()) r = r.constrainedWithin (limit);
    chunkyBox (g, r, h * 0.5f, col (t.accent), col (t.onAccent), std::max (1.5f, px * 0.14f), 0.0f);
    g.setColour (col (t.onAccent));
    g.setFont (f);
    g.drawText (text, r.toNearestInt(), juce::Justification::centred);
    return r;
}

// Logotipo en bloques: BAGGI (acento) + DRUMS (segundo acento), con contorno grueso y sombra dura
inline void drawLogo (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto& t = *activeTheme();
    juce::Font f (juce::FontOptions (area.getHeight() * 0.95f, juce::Font::bold));
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, "BAGGI DRUMS", area.getX(), area.getBottom() - area.getHeight() * 0.2f);
    const float off = area.getHeight() * 0.06f;

    for (int pass = 0; pass < 3; ++pass)
        for (int i = 0; i < ga.getNumGlyphs(); ++i)
        {
            auto& gl = ga.getGlyph (i);
            if (gl.isWhitespace()) continue;
            juce::Path p;
            gl.createPath (p);
            const auto fill = i >= 6 ? col (t.accent2) : col (t.accent);
            if (pass == 0)      { g.setColour (col (t.ink));      auto q = p; q.applyTransform (juce::AffineTransform::translation (off, off));
                                  g.fillPath (q); g.strokePath (q, juce::PathStrokeType (off * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            else if (pass == 1) { g.setColour (col (t.onAccent)); g.strokePath (p, juce::PathStrokeType (off * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            else                { g.setColour (fill);             g.fillPath (p); }
        }
}

//==============================================================================
class LnF : public juce::LookAndFeel_V4
{
public:
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return boldFont ((float) h * 0.42f); }
    juce::Font getComboBoxFont (juce::ComboBox& c) override          { return boldFont ((float) c.getHeight() * 0.44f); }
    juce::Font getPopupMenuFont() override                           { return boldFont (16.0f); }
    int getSliderThumbRadius (juce::Slider& s) override              { return (int) ((float) s.getHeight() * 0.46f); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool down) override
    {
        const auto& t = *activeTheme();
        const float sh = down ? 1.0f : 3.0f;
        auto r = b.getLocalBounds().toFloat().reduced (2.0f).withTrimmedBottom (sh);
        auto c = col (t.accent);
        if (hover) c = c.brighter (0.12f);
        chunkyBox (g, r.translated (0.0f, down ? 2.0f : 0.0f), r.getHeight() * 0.3f, c, col (t.onAccent), 2.6f, sh);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down) override
    {
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (col (activeTheme()->onAccent));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().translated (0, down ? 2 : 0), juce::Justification::centred, 1);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto& t = *activeTheme();
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (2.0f).withTrimmedBottom (3.0f);
        chunkyBox (g, r, r.getHeight() * 0.3f, col (t.panel), col (t.ink), 2.4f, 3.0f);
        juce::Path p;
        const float cx = (float) w - (float) h * 0.5f, cy = r.getCentreY(), s = (float) h * 0.13f;
        p.addTriangle (cx - s, cy - s * 0.6f, cx + s, cy - s * 0.6f, cx, cy + s);
        g.setColour (col (t.ink));
        g.fillPath (p);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override
    {
        const auto& t = *activeTheme();
        const float th = (float) h * 0.36f, cy = (float) y + (float) h * 0.5f, tr = (float) h * 0.46f;
        juce::Rectangle<float> track ((float) x + 2.0f, cy - th * 0.5f, (float) w - 4.0f, th);
        g.setColour (col (t.panel));
        g.fillRoundedRectangle (track, th * 0.5f);
        g.setColour (col (t.accent));
        g.fillRoundedRectangle (track.withRight (std::max (track.getX() + th, pos)), th * 0.5f);
        g.setColour (col (t.ink));
        g.drawRoundedRectangle (track.reduced (1.0f), th * 0.5f, 2.2f);

        g.setColour (col (t.accent));
        g.fillEllipse (pos - tr, cy - tr, tr * 2.0f, tr * 2.0f);
        g.setColour (col (t.onAccent));
        g.drawEllipse (pos - tr + 1.4f, cy - tr + 1.4f, tr * 2.0f - 2.8f, tr * 2.0f - 2.8f, 2.8f);
    }

    void applyColours()
    {
        const auto& t = *activeTheme();
        setColour (juce::ComboBox::textColourId, col (t.ink));
        setColour (juce::PopupMenu::backgroundColourId, col (t.panel));
        setColour (juce::PopupMenu::textColourId, col (t.ink));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col (t.accent));
        setColour (juce::PopupMenu::highlightedTextColourId, col (t.onAccent));
    }
};

//==============================================================================
class EditSlider : public juce::Slider
{
public:
    std::function<void()> onDoubleClick;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
};

// Etiqueta + slider + pastilla de valor. DOBLE CLIC en el slider o en la pastilla -> escribes el valor y Enter.
class PillSlider : public juce::Component
{
public:
    PillSlider (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& label,
                int decimals, const juce::String& suffix = {}, float labelW = 3.4f, float valueW = 2.7f)
        : title (label), dec (decimals), unit (suffix), lw (labelW), vw (valueW), attach (apvts, id, slider)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setMouseDragSensitivity (200);
        addAndMakeVisible (slider);
        slider.onValueChange = [this] { repaint(); };
        slider.onDoubleClick = [this] { beginEdit(); };
    }

    void resized() override
    {
        const float h = (float) getHeight();
        const int l = (int) (lw * h), v = (int) (vw * h);
        slider.setBounds (l, 0, std::max (10, getWidth() - l - v - (int) (h * 0.2f)), getHeight());
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = *activeTheme();
        const float h = (float) getHeight();
        g.setColour (col (t.ink));
        g.setFont (boldFont (h * 0.40f));
        g.drawText (title, 0, 0, (int) (lw * h), getHeight(), juce::Justification::centredLeft);

        auto r = valueRect().toFloat().reduced (1.0f, h * 0.10f);
        chunkyBox (g, r, r.getHeight() * 0.5f, col (t.accent), col (t.onAccent), 2.2f, 0.0f);
        g.setColour (col (t.onAccent));
        g.setFont (boldFont (h * 0.40f));
        g.drawText (juce::String (slider.getValue(), dec) + unit, r.toNearestInt(), juce::Justification::centred);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override { if (valueRect().contains (e.getPosition())) beginEdit(); }

private:
    juce::Rectangle<int> valueRect() const
    {
        const int v = (int) (vw * (float) getHeight());
        return { getWidth() - v, 0, v, getHeight() };
    }

    void beginEdit()
    {
        if (editing) return;
        ed.reset();
        const auto& t = *activeTheme();
        editing = true;
        ed = std::make_unique<juce::TextEditor>();
        addAndMakeVisible (*ed);
        ed->setBounds (valueRect().reduced (2, (int) ((float) getHeight() * 0.10f)));
        ed->setFont (boldFont ((float) getHeight() * 0.42f));
        ed->setJustification (juce::Justification::centred);
        ed->setColour (juce::TextEditor::backgroundColourId, col (t.accent));
        ed->setColour (juce::TextEditor::textColourId, col (t.onAccent));
        ed->setColour (juce::TextEditor::outlineColourId, col (t.onAccent));
        ed->setColour (juce::TextEditor::focusedOutlineColourId, col (t.onAccent));
        ed->setColour (juce::CaretComponent::caretColourId, col (t.onAccent));
        ed->setText (juce::String (slider.getValue(), dec), false);
        ed->selectAll();
        ed->onReturnKey = [this] { endEdit (true); };
        ed->onEscapeKey = [this] { endEdit (false); };
        ed->onFocusLost = [this] { endEdit (true); };
        ed->grabKeyboardFocus();
    }

    void endEdit (bool commit)
    {
        if (! editing) return;
        editing = false;
        if (commit)
        {
            auto txt = ed->getText().retainCharacters ("0123456789.,-").replaceCharacter (',', '.');
            if (txt.isNotEmpty()) slider.setValue (txt.getDoubleValue(), juce::sendNotificationSync);   // se limita al rango
        }
        ed->setVisible (false);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PillSlider> (this)]
                                         { if (sp != nullptr && ! sp->editing) sp->ed.reset(); });
        repaint();
    }

    juce::String title;
    int dec;
    juce::String unit;
    float lw, vw;
    EditSlider slider;
    juce::AudioProcessorValueTreeState::SliderAttachment attach;
    std::unique_ptr<juce::TextEditor> ed;
    bool editing = false;
};

//==============================================================================
class TabButton : public juce::Component
{
public:
    explicit TabButton (const juce::String& t) : title (t) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    juce::String title, sub;
    bool selected = false, hasData = true;
    std::function<void()> onClick;

    void paint (juce::Graphics& g) override
    {
        const auto& t = *activeTheme();
        const float h = (float) getHeight(), sh = selected ? h * 0.07f : h * 0.04f;
        auto r = getLocalBounds().toFloat().reduced (3.0f).withTrimmedBottom (sh);
        const auto line = selected ? col (t.onAccent) : (hasData ? col (t.ink) : col (t.muted));
        chunkyBox (g, r, h * 0.26f, selected ? col (t.accent) : col (t.panel), line, 3.0f, sh);

        const auto txt = selected ? col (t.onAccent) : (hasData ? col (t.ink) : col (t.muted));
        g.setColour (txt);
        g.setFont (boldFont (h * 0.36f));
        g.drawText (title, r.withTrimmedBottom (r.getHeight() * 0.36f).toNearestInt(), juce::Justification::centredBottom);
        g.setFont (boldFont (h * 0.19f));
        g.drawText (sub, r.withTrimmedTop (r.getHeight() * 0.66f).toNearestInt(), juce::Justification::centredTop);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
};

class RoundButton : public juce::Component
{
public:
    explicit RoundButton (bool right) : isRight (right) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onClick;

    void paint (juce::Graphics& g) override
    {
        const auto& t = *activeTheme();
        auto r = getLocalBounds().toFloat().reduced (3.0f).withTrimmedBottom (3.0f);
        const float d = std::min (r.getWidth(), r.getHeight());
        auto c = juce::Rectangle<float> (d, d).withCentre (r.getCentre());
        g.setColour (col (t.onAccent)); g.fillEllipse (c.translated (0.0f, 3.0f));
        g.setColour (col (t.accent));   g.fillEllipse (c);
        g.setColour (col (t.onAccent)); g.drawEllipse (c.reduced (1.4f), 2.8f);
        juce::Path p;
        const float k = d * 0.16f, cx = c.getCentreX(), cy = c.getCentreY(), dir = isRight ? 1.0f : -1.0f;
        p.startNewSubPath (cx - dir * k * 0.6f, cy - k * 1.5f);
        p.lineTo (cx + dir * k * 0.9f, cy);
        p.lineTo (cx - dir * k * 0.6f, cy + k * 1.5f);
        g.strokePath (p, juce::PathStrokeType (d * 0.12f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
private:
    bool isRight;
};

// Boton "ARRASTRAR A FL": arrastrarlo fuera suelta el archivo en el DAW (Playlist, Piano roll...).
class DragButton : public juce::Component
{
public:
    explicit DragButton (const juce::String& t) : text (t) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    std::function<juce::File()> getFile;
    std::function<bool()> active = [] { return true; };

    void paint (juce::Graphics& g) override
    {
        const auto& t = *activeTheme();
        const bool on = active();
        const float h = (float) getHeight(), sh = h * 0.08f;
        auto r = getLocalBounds().toFloat().reduced (3.0f).withTrimmedBottom (sh);
        chunkyBox (g, r, h * 0.28f, col (t.accent).withAlpha (on ? 1.0f : 0.35f), col (t.onAccent).withAlpha (on ? 1.0f : 0.5f), 3.0f, sh);

        g.setColour (col (t.onAccent).withAlpha (on ? 1.0f : 0.5f));
        const float dx = h * 0.13f, x0 = r.getX() + h * 0.42f, y0 = r.getCentreY() - dx;
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 3; ++j)
                g.fillEllipse (x0 + (float) i * dx, y0 + (float) j * dx - dx * 0.5f, dx * 0.55f, dx * 0.55f);
        g.setFont (boldFont (h * 0.38f));
        g.drawText (text, r.withTrimmedLeft (h * 0.9f).toNearestInt(), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent&) override { dragged = false; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragged || e.getDistanceFromDragStart() < 8 || ! active() || ! getFile) return;
        dragged = true;
        auto f = getFile();
        if (f.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
    }
private:
    juce::String text;
    bool dragged = false;
};

// Boton de tema: "◐ CLARO" (muestra el tema al que cambiaras)
class ThemePill : public juce::Component
{
public:
    ThemePill() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    juce::String label;
    std::function<void()> onClick;

    void paint (juce::Graphics& g) override
    {
        const auto& t = *activeTheme();
        const float h = (float) getHeight(), sh = h * 0.08f;
        auto r = getLocalBounds().toFloat().reduced (3.0f).withTrimmedBottom (sh);
        chunkyBox (g, r, r.getHeight() * 0.5f, col (t.ink), col (t.ink), 2.0f, 0.0f);

        const float d = r.getHeight() * 0.46f;
        auto ic = juce::Rectangle<float> (d, d).withCentre ({ r.getX() + r.getHeight() * 0.62f, r.getCentreY() });
        g.setColour (col (t.bg));
        g.drawEllipse (ic, 2.2f);
        juce::Path half;
        half.addPieSegment (ic, juce::MathConstants<float>::pi, juce::MathConstants<float>::twoPi, 0.0f);
        g.fillPath (half);

        g.setColour (col (t.bg));
        g.setFont (boldFont (h * 0.40f));
        g.drawText (label, r.withTrimmedLeft (r.getHeight() * 1.05f).toNearestInt(), juce::Justification::centredLeft);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
};

} // namespace baggi
