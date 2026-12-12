#pragma once
#include "PluginProcessor.h"
#include "Ui.h"

//==============================================================================
// Tarjeta de un instrumento: forma de onda, nº de golpes, clic = escuchar, arrastrar = soltar el .wav en el DAW.
class PadCard : public juce::Component
{
public:
    PadCard (BaggiProcessor& p, int c) : proc (p), cls (c) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { dragged = false; }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (! dragged && e.mouseWasClicked()) proc.audition (cls); }

private:
    BaggiProcessor& proc;
    int cls;
    bool dragged = false;
    std::shared_ptr<baggi::Session> cached;
    int cachedW = 0;
    std::vector<float> peaks;
};

// Asa para arrastrar el .mid directo al piano roll
class MidiHandle : public juce::Component
{
public:
    explicit MidiHandle (BaggiProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    BaggiProcessor& proc;
    bool busyDrag = false;
};

//==============================================================================
class BaggiEditor : public juce::AudioProcessorEditor,
                    public juce::FileDragAndDropTarget,
                    private juce::Timer,
                    private juce::ChangeListener
{
public:
    explicit BaggiEditor (BaggiProcessor&);
    ~BaggiEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    void applyTheme (int idx);
    void paintInfo (juce::Graphics&, juce::Rectangle<float>, float s);
    void panel (juce::Graphics&, juce::Rectangle<float>, float s);
    void scaleBpm (double k);

    BaggiProcessor& proc;
    baggi::LnF lnf;

    std::array<std::unique_ptr<baggi::ThemeDot>, 6> dots;
    std::array<std::unique_ptr<PadCard>, baggi::NumCls> pads;
    std::unique_ptr<baggi::Knob> kSens, kAvg, kCeil, kFade, kBpm, kStr;
    juce::ComboBox grid;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> gridAttach;
    juce::TextButton loadBtn { "ABRIR CANCION" }, reBtn { "RE-ANALIZAR" }, halfBtn { "/2" }, dblBtn { "x2" };
    MidiHandle midiHandle;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> infoRect, leftRect, rightRect;
    bool dragOver = false;
    int shownTheme = -1;
    std::shared_ptr<baggi::Session> lastSession;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BaggiEditor)
};
