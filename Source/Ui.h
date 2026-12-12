#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>

namespace baggi
{
//==============================================================================
// 3 temas tricolor (franjas cabecera / centro / base) + 3 temas solidos (plomo, negro, lila)
struct Theme
{
    const char* name;
    bool tricolor;
    juce::uint32 band1, band2, band3, panel, edge, ink, inkDim, accent, accent2, knob;
};

inline const std::array<Theme, 6>& allThemes()
{
    static const std::array<Theme, 6> t {{
        //  nombre    tri   band1       band2       band3       panel       edge        ink         inkDim      accent      accent2     knob
        { "MINT",   true,  0xff7ddc6e, 0xfff7f09a, 0xff7ab8ff, 0xffbddcff, 0xff5b88b8, 0xff0d2a14, 0xff3f5e48, 0xff1b7a37, 0xff1c5fa8, 0xff3a4150 },
        { "SUNSET", true,  0xffff6f91, 0xffffc371, 0xffa98bff, 0xffffe2ef, 0xffb0527a, 0xff3a0d2a, 0xff6e3a58, 0xffc2185b, 0xff5b2bbf, 0xff4a2a45 },
        { "OCEAN",  true,  0xff2ec4b6, 0xffbfe3ff, 0xff8fa8ff, 0xffe0f0ff, 0xff4f78a8, 0xff0a1c46, 0xff3b4f7a, 0xff08717f, 0xff3a2fb5, 0xff26334f },
        { "PLOMO",  false, 0xff4a4f57, 0xff4a4f57, 0xff4a4f57, 0xff5b616b, 0xff2c3036, 0xfff4f6f9, 0xffc3c9d2, 0xffc9d1dd, 0xff93a4bd, 0xff25292e },
        { "NEGRO",  false, 0xff0b0b0d, 0xff0b0b0d, 0xff0b0b0d, 0xff18191d, 0xff34363d, 0xfff7f7f7, 0xffb0b3bb, 0xff00e0a4, 0xff00b3ff, 0xff2a2c33 },
        { "LILA",   false, 0xff3b2a5e, 0xff3b2a5e, 0xff3b2a5e, 0xff4c3878, 0xff2a1c47, 0xfff7f0ff, 0xffcdbbe8, 0xffc9a7ff, 0xffff9ee6, 0xff2a1d46 },
    }};
    return t;
}

inline const Theme*& activeTheme() { static const Theme* t = &allThemes()[0]; return t; }
inline juce::Colour col (juce::uint32 c) { return juce::Colour (c); }

// Tipografia gruesa y legible
inline juce::Font boldFont (float px) { return juce::Font (juce::FontOptions (px, juce::Font::bold)); }

//==============================================================================
class LnF : public juce::LookAndFeel_V4
{
public:
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return boldFont ((float) h * 0.45f); }
    juce::Font getComboBoxFont (juce::ComboBox& c) override          { return boldFont ((float) c.getHeight() * 0.5f); }
    juce::Font getPopupMenuFont() override                           { return boldFont (16.0f); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool down) override
    {
        const auto& t = *activeTheme();
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        auto c = col (t.accent);
        if (hover) c = c.brighter (0.15f);
        if (down)  c = c.darker (0.2f);
        g.setColour (c);
        g.fillRoundedRectangle (r, r.getHeight() * 0.28f);
        g.setColour (col (t.edge));
        g.drawRoundedRectangle (r, r.getHeight() * 0.28f, 1.6f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (col (activeTheme()->accent).contrasting (0.95f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, 1);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto& t = *activeTheme();
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
        g.setColour (col (t.panel).brighter (0.1f));
        g.fillRoundedRectangle (r, (float) h * 0.28f);
        g.setColour (col (t.edge));
        g.drawRoundedRectangle (r, (float) h * 0.28f, 1.6f);
        juce::Path p;
        const float cx = (float) w - (float) h * 0.45f, cy = (float) h * 0.5f, s = (float) h * 0.14f;
        p.addTriangle (cx - s, cy - s * 0.6f, cx + s, cy - s * 0.6f, cx, cy + s);
        g.setColour (col (t.ink));
        g.fillPath (p);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override
    {
        const auto& t = *activeTheme();
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float track = r * 0.15f, ang = a0 + pos * (a1 - a0);

        juce::Path bg, val;
        bg.addCentredArc  (c.x, c.y, r - track, r - track, 0.0f, a0, a1, true);
        val.addCentredArc (c.x, c.y, r - track, r - track, 0.0f, a0, ang, true);
        g.setColour (col (t.ink).withAlpha (0.22f));
        g.strokePath (bg, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setGradientFill (juce::ColourGradient (col (t.accent), c.x - r, c.y, col (t.accent2), c.x + r, c.y, false));
        g.strokePath (val, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float kr = r * 0.66f;
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillEllipse (c.x - kr, c.y - kr + kr * 0.10f, kr * 2, kr * 2);
        g.setGradientFill (juce::ColourGradient (col (t.knob).brighter (0.45f), c.x, c.y - kr, col (t.knob).darker (0.4f), c.x, c.y + kr, false));
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);

        juce::Path p;
        p.addRoundedRectangle (-kr * 0.09f, -kr * 0.88f, kr * 0.18f, kr * 0.50f, kr * 0.07f);
        g.setColour (juce::Colours::white);
        g.fillPath (p, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    void applyColours()
    {
        const auto& t = *activeTheme();
        setColour (juce::ComboBox::textColourId, col (t.ink));
        setColour (juce::PopupMenu::backgroundColourId, col (t.panel));
        setColour (juce::PopupMenu::textColourId, col (t.ink));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col (t.accent));
        setColour (juce::PopupMenu::highlightedTextColourId, col (t.accent).contrasting (0.95f));
    }
};

//==============================================================================
class KnobSlider : public juce::Slider
{
public:
    KnobSlider()
    {
        setSliderStyle (RotaryHorizontalVerticalDrag);
        setTextBoxStyle (NoTextBox, true, 0, 0);
        setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        setMouseDragSensitivity (180);
    }
    std::function<void()> onDoubleClick;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
};

// Perilla con titulo + valor. DOBLE CLIC sobre la perilla -> el valor se vuelve editable (escribe y Enter).
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& label,
          int decimals, const juce::String& suffix = {})
        : title (label), dec (decimals), unit (suffix), attach (apvts, id, slider)
    {
        addAndMakeVisible (slider);
        slider.onValueChange = [this] { repaint(); };
        slider.onDoubleClick = [this] { beginEdit(); };
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop ((int) ((float) getHeight() * 0.18f));
        r.removeFromBottom ((int) ((float) getHeight() * 0.20f));
        slider.setBounds (r);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = *activeTheme();
        const float h = (float) getHeight();
        g.setColour (col (t.ink));
        g.setFont (boldFont (h * 0.12f));
        g.drawText (title, 0, 0, getWidth(), (int) (h * 0.18f), juce::Justification::centred);
        g.setFont (boldFont (h * 0.14f));
        g.drawText (juce::String (slider.getValue(), dec) + unit, valueArea(), juce::Justification::centred);
    }

private:
    juce::Rectangle<int> valueArea() const { return { 0, (int) ((float) getHeight() * 0.81f), getWidth(), (int) ((float) getHeight() * 0.19f) }; }

    void beginEdit()
    {
        if (editing) return;
        ed.reset();
        const auto& t = *activeTheme();
        editing = true;
        ed = std::make_unique<juce::TextEditor>();
        addAndMakeVisible (*ed);
        ed->setBounds (valueArea().reduced (getWidth() / 8, 0));
        ed->setFont (boldFont ((float) valueArea().getHeight() * 0.75f));
        ed->setJustification (juce::Justification::centred);
        ed->setColour (juce::TextEditor::backgroundColourId, col (t.panel).brighter (0.2f));
        ed->setColour (juce::TextEditor::textColourId, col (t.ink));
        ed->setColour (juce::TextEditor::outlineColourId, col (t.accent));
        ed->setColour (juce::TextEditor::focusedOutlineColourId, col (t.accent));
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
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<Knob> (this)]
                                         { if (sp != nullptr && ! sp->editing) sp->ed.reset(); });
        repaint();
    }

    juce::String title;
    int dec;
    juce::String unit;
    KnobSlider slider;
    juce::AudioProcessorValueTreeState::SliderAttachment attach;
    std::unique_ptr<juce::TextEditor> ed;
    bool editing = false;
};

//==============================================================================
class ThemeDot : public juce::Component
{
public:
    explicit ThemeDot (int i) : idx (i) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void (int)> onPick;
    bool selected = false;

    void paint (juce::Graphics& g) override
    {
        const auto& t = allThemes()[(size_t) idx];
        auto r = getLocalBounds().toFloat().reduced (5.0f);
        juce::Path circle;
        circle.addEllipse (r);

        g.saveState();
        g.reduceClipRegion (circle, {});
        if (t.tricolor)
        {
            const float th = r.getHeight() / 3.0f;
            g.setColour (col (t.band1)); g.fillRect (r.getX(), r.getY(), r.getWidth(), th + 1);
            g.setColour (col (t.band2)); g.fillRect (r.getX(), r.getY() + th, r.getWidth(), th + 1);
            g.setColour (col (t.band3)); g.fillRect (r.getX(), r.getY() + 2 * th, r.getWidth(), th + 1);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (col (t.panel), r.getX(), r.getY(), col (t.band1), r.getRight(), r.getBottom(), false));
            g.fillRect (r);
        }
        g.restoreState();

        g.setColour (col (activeTheme()->ink).withAlpha (selected ? 1.0f : 0.35f));
        g.drawEllipse (r.expanded (selected ? 2.5f : 0.0f), selected ? 3.0f : 1.5f);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onPick) onPick (idx); }

private:
    int idx;
};

} // namespace baggi
