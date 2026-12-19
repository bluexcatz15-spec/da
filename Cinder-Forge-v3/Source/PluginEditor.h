#pragma once
#include "PluginProcessor.h"

// ---------------------------------------------------------------------------
//  Look: a casting foundry. Sand-mould browns, cast-iron plates, brass lettering,
//  verdigris for "selected", and ember orange reserved for things that are hot.
// ---------------------------------------------------------------------------
namespace Pal
{
    const Colour sand    (0xff2b2723), sandDark (0xff211d1a), iron (0xff3a3531), ironHi (0xff57504a), ironLo (0xff26221f);
    const Colour brass   (0xffb4914f), brassDim (0xff7c6636), verdi (0xff5f9486), verdiDark (0xff2f4a43);
    const Colour ember   (0xffe85a1e), molten (0xffffa63d), bone (0xffe2d8c3), dim (0xff9a8f7e), ink (0xff161311);
}

inline Font foundryFont (float h, bool bold = false)
{ return Font (FontOptions ("Bahnschrift", h, bold ? Font::bold : Font::plain)); }

class CinderLNF : public LookAndFeel_V4
{
public:
    CinderLNF();
    void drawRotarySlider (Graphics&, int, int, int, int, float, float, float, Slider&) override;
    void drawButtonBackground (Graphics&, Button&, const Colour&, bool, bool) override;
    void drawButtonText (Graphics&, TextButton&, bool, bool) override;
    void drawToggleButton (Graphics&, ToggleButton&, bool, bool) override;
    void drawComboBox (Graphics&, int, int, bool, int, int, int, int, ComboBox&) override;
    void positionComboBoxText (ComboBox&, Label&) override;
    Font getComboBoxFont (ComboBox&) override { return foundryFont (13.f); }
    Font getTextButtonFont (TextButton&, int) override { return foundryFont (14.f, true); }
    Font getPopupMenuFont() override { return foundryFont (14.f); }
    void drawBubble (Graphics&, BubbleComponent&, const Point<float>&, const Rectangle<float>&) override;
};

class Knob : public Component
{
public:
    Knob (AudioProcessorValueTreeState&, const String& id, const String& title, bool bipolar = false);
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (16)); }
    void paint (Graphics&) override;
    Slider slider;
private:
    String title;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

class Choice : public ComboBox
{
public:
    Choice (AudioProcessorValueTreeState&, const String& id);
private:
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

class Switch : public ToggleButton
{
public:
    Switch (AudioProcessorValueTreeState&, const String& id, const String& text);
private:
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> att;
};

class WavePicker : public Component
{
public:
    WavePicker (AudioProcessorValueTreeState&, const String& id, bool lfo);
    void paint (Graphics&) override;
    void mouseDown (const MouseEvent&) override;
private:
    RangedAudioParameter& param; ParameterAttachment att; int idx = 0; bool isLfo;
};

// Spectrum bars plus a triggered, afterglow oscilloscope. Click to cycle: both / wave / spectrum.
class Furnace : public Component, private Timer
{
public:
    Furnace (CinderProcessor& p);
    void paint (Graphics&) override;
    void mouseDown (const MouseEvent&) override { mode = (mode + 1) % 3; repaint(); }
    void timerCallback() override;
private:
    CinderProcessor& proc; int mode = 0;
    dsp::FFT fft { 11 }; dsp::WindowingFunction<float> window { 2048, dsp::WindowingFunction<float>::hann, false };
    float bars[64] {}, peaks[64] {}, gain = 1.f;
    std::vector<float> wave; std::vector<std::vector<float>> trails;
};

// Shows the shape of an ADSR as you turn the knobs.
class EnvView : public Component, private Timer
{
public:
    EnvView (AudioProcessorValueTreeState& s, const String& prefix);
    void paint (Graphics&) override;
    void timerCallback() override;
private:
    AudioProcessorValueTreeState& state; String pre; float a = 0, d = 0, su = 0, r = 0, hash = -1.f;
};

// Segmented "heat" meter for the output level.
class HeatGauge : public Component, private Timer
{
public:
    HeatGauge (CinderProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (Graphics&) override;
    void timerCallback() override { const float l = proc.level.load(); shown = jmax (l, shown * 0.88f); hold = jmax (shown, hold - 0.012f); repaint(); }
private: CinderProcessor& proc; float shown = 0, hold = 0;
};

// Match tab: the sample, the pitch it found, and a live graph of the search getting closer.
class MatchView : public Component, private Timer
{
public:
    MatchView (CinderProcessor& p) : proc (p) { startTimerHz (20); }
    void paint (Graphics&) override;
    void timerCallback() override { repaint(); }
private: CinderProcessor& proc;
};

class DragChip : public Component
{
public:
    DragChip (const String& t, std::function<File()> f) : text (t), provider (std::move (f)) { setMouseCursor (MouseCursor::DraggingHandCursor); }
    void paint (Graphics&) override;
    void mouseDrag (const MouseEvent&) override;
    void mouseUp (const MouseEvent&) override { dragging = false; }
private: String text; std::function<File()> provider; bool dragging = false;
};

class WaveRoll : public Component, private Timer
{
public:
    WaveRoll (CinderProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (Graphics&) override;
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override;
    void mouseDown (const MouseEvent& e) override { dragX = e.x; dragStart = viewStart; }
    void mouseDrag (const MouseEvent&) override;
    void mouseDoubleClick (const MouseEvent&) override { viewLen = 0; viewStart = 0; repaint(); }
    void timerCallback() override { if (proc.isPreviewing() || wasPlaying) repaint(); wasPlaying = proc.isPreviewing(); }
private:
    CinderProcessor& proc; double viewStart = 0, viewLen = 0, dragStart = 0; int dragX = 0; bool wasPlaying = false;
};

class HostedWindow : public DocumentWindow
{
public:
    HostedWindow (AudioProcessorEditor* ed, const String& name, std::function<void()> onClose);
    void closeButtonPressed() override { if (closeCb) closeCb(); }
private: std::function<void()> closeCb;
};

class CinderEditor : public AudioProcessorEditor, public DragAndDropContainer, public FileDragAndDropTarget,
                     private ChangeListener, private Timer
{
public:
    explicit CinderEditor (CinderProcessor&);
    ~CinderEditor() override;
    void paint (Graphics&) override;
    void paintOverChildren (Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const StringArray&) override;
    void filesDropped (const StringArray&, int, int) override;

private:
    struct Ember { float x, y, vy, vx, life, size; };
    void changeListenerCallback (ChangeBroadcaster*) override;
    void timerCallback() override;
    void showTab (int);
    void openHostedWindow();
    template <typename T> T* add (OwnedArray<T>& arr, std::vector<Component*>& page, T* c) { arr.add (c); page.push_back (c); addAndMakeVisible (c); return c; }
    Knob* knob (std::vector<Component*>& page, const String& id, const String& title, bool bipolar = false)
    { return add (knobs, page, new Knob (proc.apvts, id, title, bipolar)); }
    Choice* choice (std::vector<Component*>& page, const String& id) { return add (choices, page, new Choice (proc.apvts, id)); }
    Switch* toggle (std::vector<Component*>& page, const String& id, const String& t) { return add (switches, page, new Switch (proc.apvts, id, t)); }
    TextButton* button (std::vector<Component*>& page, const String& t) { auto* b = new TextButton (t); buttons.add (b); page.push_back (b); addAndMakeVisible (b); return b; }
    void drawPanel (Graphics&, Rectangle<int>, const String&);

    CinderProcessor& proc;
    CinderLNF lnf;
    Image texture;
    int tab = 0; bool built = false;
    std::vector<Component*> forgePage, moldPage, matchPage;
    OwnedArray<Knob> knobs; OwnedArray<Choice> choices; OwnedArray<Switch> switches; OwnedArray<TextButton> buttons;
    OwnedArray<WavePicker> pickers;
    std::vector<std::pair<Rectangle<int>, String>> forgePanels, moldPanels;
    std::vector<Ember> embers; Random rng;

    TextButton tabMold { "Mold" }, tabForge { "Forge" }, tabMatch { "Match" }, presetBtn { "Presets" }, rollBtn { "Randomise" };
    std::unique_ptr<Choice> sourceBox;
    // forge
    std::unique_ptr<Furnace> furnace; std::unique_ptr<HeatGauge> gauge; OwnedArray<EnvView> envs; float heat = 0.f;
    MidiKeyboardComponent keyboard;
    // mold
    std::unique_ptr<WaveRoll> roll;
    std::unique_ptr<DragChip> midiChip;
    TextButton *loadBtn, *moldBtn, *playBtn, *stopBtn, *saveMidiBtn, *loadPlugBtn, *openPlugBtn, *unloadPlugBtn;
    Label plugLabel;
    std::unique_ptr<FileChooser> chooser;
    std::unique_ptr<HostedWindow> hostedWin;
    std::unique_ptr<MatchView> matchView; TextButton *loadSmpBtn, *matchBtn, *stopMatchBtn, *hearOrigBtn, *hearMatchBtn, *hearBothBtn;
    double fitHash = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CinderEditor)
};
