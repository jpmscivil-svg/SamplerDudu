// Sampler Dudu – front panel (M1: functional and styled; spec 13 §7).
#pragma once
#include "Processor.h"
#include "Views.h"
#include <set>

namespace sdp
{
class Editor;

struct Theme
{
    static juce::Colour bg()      { return juce::Colour (0xff121419); }
    static juce::Colour panel()   { return juce::Colour (0xff1b1e25); }
    static juce::Colour panel2()  { return juce::Colour (0xff232731); }
    static juce::Colour line()    { return juce::Colour (0xff2e3340); }
    static juce::Colour text()    { return juce::Colour (0xffe6e8ee); }
    static juce::Colour dim()     { return juce::Colour (0xff8a91a3); }
    static juce::Colour accent()  { return juce::Colour (0xfff2b134); }
    static juce::Colour accent2() { return juce::Colour (0xff3fd0c9); }
    static juce::Colour bad()     { return juce::Colour (0xffe4572e); }
    static juce::Colour warn()    { return juce::Colour (0xfff28c28); }
};

class LnF : public juce::LookAndFeel_V4
{
public:
    LnF();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getTextButtonFont (juce::TextButton& b, int) override { return juce::Font (juce::FontOptions (b.getWidth() < 30 ? 10.0f : 13.0f, juce::Font::bold)); }   // BETA-G-03: narrow M/S buttons
    juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (13.0f)); }
};

// ---------------------------------------------------------------------------------------------- pad grid
class PadGrid : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit PadGrid (Editor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void fileDragMove (const juce::StringArray&, int x, int y) override { dropPad = padAt ({ x, y }); dropShift = juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown(); repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropPad = -1; repaint(); }
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    int padAt (juce::Point<int>) const;
    juce::Rectangle<float> padBounds (int pad) const;
    int columns() const;
    int rows() const;
    std::array<float, sd::kMaxPads> flash {};
    int dropPad = -1, pressedPad = -1;
    bool dropShift = false;
    int dragPad = -1;       // v0.2.4 (T-07): pad being dragged onto another
private:
    Editor& ed;
    juce::Point<int> downAt;
};

// ---------------------------------------------------------------------------------------------- waveform
class Waveform : public juce::Component
{
public:
    explicit Waveform (Editor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void setData (std::shared_ptr<const sd::SampleData> d);
    // beta WS-F (non-destructive editing; public for the headless UI tests)
    void setView (juce::int64 a, juce::int64 b);          // visible frame range (zoom/scroll)
    juce::int64 viewStart() const { return viewA; }
    juce::int64 viewEnd() const { return viewB; }
    void zoomAt (float x, double factor);                 // factor < 1 zooms in around x
    void zoomToSelection();
    static double normaliseGainDb (const sd::SampleData& d, juce::int64 start, juce::int64 end, double targetDb = -0.3);
private:
    Editor& ed;
    std::shared_ptr<const sd::SampleData> data;
    std::vector<float> peaksMin, peaksMax;
    int dragging = 0;   // 1 start, 2 end, 3 fade in, 4 fade out
    juce::int64 dragStart = 0, dragEnd = 0;
    double dragFadeMs = 0;
    juce::int64 viewA = 0, viewB = 0;
    void computePeaks();
    void menu();
    float xOf (juce::int64 frame) const;
    juce::int64 frameAt (float x) const;
};

// ---------------------------------------------------------------------------------------------- editor
class Editor : public juce::AudioProcessorEditor, private juce::ChangeListener, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics&) override {}
    void paintRoot (juce::Graphics&);
    void resized() override;

    Processor& proc;
    bool padExceedsValidatedRatio (int pad) const;   // GPT-M1-12
    sd::Kit kit;                                   // UI copy, refreshed from the processor
    std::vector<std::vector<LayerState>> states;
    int selectedPad = 0, selectedLayer = 0;
    void selectPad (int p);
    void selectLayer (int l);
    void edit (const std::function<void (sd::Pad&)>& f);
    void editLayer (const std::function<void (sd::Layer&)>& f);
    void renderSelectedPadToFile();                 // WS-F: one hit into a new WAV (never overwrites)
    int padStatus (int pad) const;                 // 0 ok/empty, 1 changed/unverified, 2 missing/unreadable
    static juce::String noteName (int n);
    void refreshForShots() { refreshFromProcessor(); }
    // MIDI Listen / Learn (spec 07 §7, tests T-M01…M08). Public so the headless UI harness can drive them.
    void onMidiEvent (const sd::ListenEvent& e);
    void startLearn (bool on);
    void resolveLearnConflict (bool move);
    void assignLastNoteToSelected();
    void noteUserInteraction() { lastInteractionMs = juce::Time::getMillisecondCounterHiRes(); }
    void clearPinForTests() { lastInteractionMs = 0; }
    bool isLearning() const { return learnPad >= 0; }
    bool hasLearnConflict() const { return conflictNote >= 0; }
    bool canAssignLast() const { return lastUnmapped >= 0; }
    juce::String midiStripText() const { return midiLog.getText(); }
    void showLoadDialog();
    void showSaveDialog (bool saveAs);
    // beta views: 0 Kit (pad page), 1 Routing, 2 Mixer, 3 Presets
    void showView (int v);
    int currentView() const { return view; }
    RoutingView& routingView() { return *routing; }
    MixerView& mixerView() { return *mixer; }
    PresetView& presetView() { return *presets; }
    Waveform& waveform() { return wave; }
    void copySelectedPad();
    bool pasteToSelectedPad (bool withRouting);
    // v0.2.4 (T-07/T-08 and the right-click menu). Public so the headless UI tests can drive them.
    void clickPad (int p, bool ctrl, bool shift);              // plain click selects one; Ctrl toggles; Shift selects a range
    std::vector<int> selectedPads() const;                     // the multi-selection (always contains selectedPad)
    bool isPadInSelection (int p) const { return multi.count (p) > 0; }
    std::vector<int> menuTargets (int clickedPad);             // the selection if the pad is in it, else just that pad
    enum MenuAction { MCopy = 1, MPaste, MRename, MMute, MSolo, MSplitVel, MClear, MColour0 = 100, MOutput0 = 200, MBus0 = 300, MChoke0 = 400 };
    void runPadMenuAction (int action, const std::vector<int>& targets);
    void pruneSelection();                                     // R24-3: the selection only holds pads of the current view
    void showPadMenu (int clickedPad);
    void dropPadOnPad (int src, int dst, bool merge);
    void setMessage (const juce::String& m) { message.setText (m, juce::dontSendNotification); }
    juce::String messageText() const { return message.getText(); }
    bool listenFollows() const { return tListen.getToggleState(); }
    void setListenFollows (bool on) { tListen.setToggleState (on, juce::dontSendNotification); }   // tests: not remembered
    bool padMuted (int p) const;
    bool padSoloed (int p) const;

private:
    std::unique_ptr<juce::Component> root;         // owns the scaled layout; declared first so it is destroyed last
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshFromProcessor();
    void refreshPadControls();
    void attachPadParams();
    void layoutPadPanel (juce::Rectangle<int>);
    void addLayerFromChooser();
public:
    void addLayerFiles (const juce::StringArray& files);       // the Add layer chooser result (testable without the dialog)
private:

    LnF lnf;
    // top bar
    juce::TextButton bNew { "New" }, bLoad { "Load" }, bSave { "Save" }, bSaveAs { "Save As" }, bFind { "Find missing" };
    juce::TextButton bStop { "Stop all" };      // v0.2.1: panic (R3-01 decision)
    juce::TextButton bProblems;                 // v0.2.1: serious checks, shown in every view (GPT review §7)
public:
    int seriousProblemCount() const { return problemCount; }
    juce::String problemBadgeText() const { return bProblems.getButtonText() + " | " + problemFirst; }
private:
    int problemCount = 0; juce::String problemFirst;
    juce::Label kitName;
    juce::ComboBox layoutBox, qualityBox;
    juce::Slider master { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAtt;
    juce::Label stats;
    // grid
    PadGrid grid { *this };
    // pad panel
    juce::Label padName, padTitle;
    juce::TextButton bColour { "" }, bPlay { "Play" };
    juce::ToggleButton tMute { "Mute" }, tSolo { "Solo" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAtt, soloAtt;
    juce::Slider kLevel, kPan, kTune, kVel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> levelAtt, panAtt, tuneAtt;
    juce::Label lLevel, lPan, lTune, lVel;
    Waveform wave { *this };
    juce::ListBox layerList;
    struct LayerModel;
    std::unique_ptr<LayerModel> layerModel;
    juce::TextButton bAddLayer { "+ Layer" }, bRemoveLayer { "Remove" }, bLocate { "Locate" }, bAccept { "Accept audio" };
    juce::Slider sFadeIn, sFadeOut, sGain, sLTune, sVelLo, sVelHi;
    juce::Label lFadeIn, lFadeOut, lGain, lLTune, lVelLo, lVelHi;
    juce::ToggleButton tReverse { "Reverse layer" };
    juce::Slider sA, sH, sD, sS, sR;
    juce::Label lA, lH, lD, lS, lR, lEnv;
    juce::ComboBox playMode, layerMode, randomMode, chokeBox, polyBox, outputBox, noteBox, chanBox;
    juce::Label lPlay, lLayerMode, lRandom, lChoke, lPoly, lOutput, lNote, lChan;
    juce::TextButton bLearn { "Learn" };
    juce::TextButton bPrev { "<" }, bNext { ">" }, bRand { "?" };
    juce::TextButton bAssign { "Assign to pad" }, bMove { "Move" }, bShare { "Share" };
    double lastInteractionMs = 0, learnArmedMs = 0;
    int lastUnmapped = -1, lastUnmappedCh = 0, conflictNote = -1, conflictCh = 0;
    void mouseDown (const juce::MouseEvent&) override { noteUserInteraction(); }
    // MIDI strip
    juce::ToggleButton tListen { "Listen" };
    juce::Label midiLog, message;
    juce::StringArray recentNotes;
    int learnPad = -1;
    std::array<std::uint64_t, sd::kMaxPads> lastActivity {};
    bool refreshing = false;
    int tick = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> topArea, gridArea, panelArea, stripArea, tabArea, bodyArea;
    juce::TextButton tabKit { "Kit" }, tabRouting { "Routing" }, tabMixer { "Mixer" }, tabPresets { "Presets" };
    juce::TextButton bUndo { "Undo" }, bRedo { "Redo" }, bCopy { "Copy pad" }, bPaste { "Paste pad" };
    std::unique_ptr<RoutingView> routing;
    std::unique_ptr<MixerView> mixer;
    std::unique_ptr<PresetView> presets;
    int view = 0;
    std::set<int> multi { 0 };
    int anchorPad = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
} // namespace sdp
