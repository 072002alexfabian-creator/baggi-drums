#pragma once
#include "PluginProcessor.h"
#include "Ui.h"

//==============================================================================
// Pantalla grande: zona de suelta (vacio) / progreso / onda del one-shot con asas de inicio y final.
//   - clic en la onda: escuchar      - arrastrar la onda fuera: soltar el .wav en el DAW
//   - arrastrar las asas: recortar inicio y final (la linea diagonal marca el fade final)
class WaveDisplay : public juce::Component
{
public:
    explicit WaveDisplay (BaggiProcessor& p) : proc (p) {}

    int cls = 0;
    bool dropHighlight = false;
    std::function<void()> onChooseFile;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    struct Geo { juce::Rectangle<float> wa; double axisMs = 300, startMs = 0, endMs = 200; float xs = 0, xe = 0, xf = 0; };
    Geo geo() const;
    int hitHandle (juce::Point<float>) const;
    void moveHandle (float x);
    void paintEmpty (juce::Graphics&, juce::Rectangle<float>, float u);
    bool isLoaded() const;

    BaggiProcessor& proc;
    int dragMode = 0;
    bool dragged = false;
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
    void fileDragEnter (const juce::StringArray&, int, int) override { display.dropHighlight = true; display.repaint(); }
    void fileDragExit (const juce::StringArray&) override { display.dropHighlight = false; display.repaint(); }

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshSession(); }
    void applyTheme (int idx);
    void refreshSession();
    void selectClass (int c);
    void stepPick (int d);
    void scaleBpm (double k);
    void openChooser();

    BaggiProcessor& proc;
    baggi::LnF lnf;
    int curCls = 0, shownTheme = -1;
    std::shared_ptr<baggi::Session> lastSession;

    baggi::ThemePill themePill;
    juce::TextButton openBtn { "ABRIR" }, reBtn { "RE-ANALIZAR" }, halfBtn { "/2" }, dblBtn { "x2" };
    std::array<std::unique_ptr<baggi::TabButton>, baggi::NumCls> tabs;
    WaveDisplay display;
    baggi::RoundButton prevBtn { false }, nextBtn { true };
    baggi::DragButton flBtn { "ARRASTRAR A FL" }, midiBtn { "ARRASTRAR MIDI" };
    std::unique_ptr<baggi::PillSlider> sClean, sSens, sAvg, sCeil, sFade, sBpm, sQstr;
    juce::ComboBox grid;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> gridAttach;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> golpeRect, keyRect, footRect;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BaggiEditor)
};
