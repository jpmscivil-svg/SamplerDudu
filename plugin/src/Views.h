// Sampler Dudu – beta views (WS-C routing, mixer + processing, WS-B preset browser). Each view is an opaque overlay on
// the body of the editor; the Kit view is the M1 pad page underneath. Views read the editor's UI copy of the kit and
// change it only through Processor::editKit (undoable, parameter-coherent). Nothing here runs while the editor is closed.
#pragma once
#include "Processor.h"
#include <set>

namespace sdp
{
class Editor;

// ---------------------------------------------------------------------------------------------- routing (Back view)
class RoutingView : public juce::Component
{
public:
    explicit RoutingView (Editor& e);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void refresh();
    void tick();                          // editor timer: meters
    bool matrix = false;
    std::set<int> selection;              // selected pads (batch routing)
    // routing actions (public: the headless UI tests drive them)
    void routePadsTo (const std::set<int>& pads, int bus, int output);   // bus >= 0 → bus; else output
    void routeBusTo (int bus, int output);
    int addBus();                         // first unused bus, or -1
    void removeBus (int bus);             // its pads go straight to the bus's output
    juce::StringArray warnings() const;   // disabled-output and other routing problems shown in the view
    void showChecksMenu();                // the Checks list (also opened from the editor's problem badge)
    static bool isSerious (const juce::String& check);   // silent audio or sample integrity (not shared-output / empty-bus notes)
    juce::StringArray checks() const;     // checks panel: warnings() + kit checks (muted/empty buses, unmapped pads,
                                          // missing/changed samples, SRC>4). Read-only list; nothing is changed.
    static juce::String outputName (int o);

private:
    Editor& ed;
    juce::TextButton bCables { "Cables" }, bMatrix { "Matrix" }, bAddBus { "+ Bus" }, bSelAll { "Select all" }, bSelNone { "Clear selection" }, bChecks { "Checks" };
    juce::Label status;
    std::vector<int> pads;                // used pads shown (index order)
    juce::Rectangle<int> padCol, busCol, outCol, matrixArea;
    int dragFromPad = -1, dragFromBus = -1, lastClickPad = -1;
    juce::Point<int> dragPos;
    std::array<float, sd::kNumOutputs> outMeter {};
    std::array<float, sd::kMaxBuses> busMeter {};
    juce::Rectangle<int> padRow (int i) const;          // i = position in `pads`
    juce::Rectangle<int> busRow (int b) const;
    juce::Rectangle<int> outRow (int o) const;
    int padHit (juce::Point<int>) const;                  // pad index or -1
    int busHit (juce::Point<int>) const;
    int outHit (juce::Point<int>) const;
    std::vector<int> busesShown() const;
    std::vector<std::pair<int, int>> matrixColumns() const;   // (bus, -1) or (-1, output)
    void busMenu (int bus);
    void paintCables (juce::Graphics&);
    void paintMatrix (juce::Graphics&);
};

// ---------------------------------------------------------------------------------------------- processing chain editor
class FxPanel : public juce::Component
{
public:
    explicit FxPanel (Editor& e);
    enum class Target { Pad, Bus, Master };
    void setTarget (Target t, int index);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    Target target = Target::Pad;
    int index = 0, selectedSlot = 0;
    void addSlot (const juce::String& type);
    void removeSlot (int k);
    void moveSlot (int k, int delta);
    void setSlotEnabled (int k, bool on);
    void setParam (int k, const juce::String& name, double v);

private:
    Editor& ed;
    juce::Label title;
    juce::TextButton bAdd { "+ Add" }, bRemove { "Remove" }, bUp { "Up" }, bDown { "Down" }, bOn { "On" };
    juce::TextButton bLoad { "Load .dudufx" }, bSave { "Save .dudufx" };
    // pad target: VOICE section (per-voice filter, pitch envelope, selected layer's crossfade / probability)
    juce::ComboBox filterType;
    juce::Slider cutoff, res, penvAmt, penvA, penvD, xfLo, xfHi, prob;
    juce::OwnedArray<juce::Label> voiceLabels;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> cutoffAtt;
    juce::Rectangle<int> voiceArea;
    void editPad (const std::function<void (sd::Pad&)>& f);
    void editLayer (const std::function<void (sd::Layer&)>& f);
    juce::OwnedArray<juce::TextButton> slotButtons;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<juce::Label> knobLabels;
    std::unique_ptr<juce::FileChooser> chooser;
    const std::vector<sd::Slot>* chain() const;
    void editChain (const std::function<void (std::vector<sd::Slot>&)>& f);
    bool refreshing = false;
};

// ---------------------------------------------------------------------------------------------- mixer
class MixerView : public juce::Component
{
public:
    explicit MixerView (Editor& e);
    ~MixerView() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void tick();
    int page = 0;                       // 16 pads per page
    FxPanel fx;
    Editor* edPtr() { return &ed; }
    bool refreshing = false;
    int busCaptionX = 0;

private:
    Editor& ed;
    struct Strip;
    juce::OwnedArray<Strip> padStrips, busStrips;
    std::unique_ptr<Strip> masterStrip;
    juce::TextButton bPrevPage { "<" }, bNextPage { ">" };
    juce::Label pageLabel;
    std::array<float, sd::kNumOutputs> outMeter {};
    std::array<float, sd::kMaxBuses> busMeter {};
    void rebuild();
};

// ---------------------------------------------------------------------------------------------- presets
class PresetView : public juce::Component, private juce::ListBoxModel
{
public:
    explicit PresetView (Editor& e);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void runSearch();
    juce::String saveIndex();   // GPT-V021-07: "" or why favourites/recent were not saved (shown, never ignored)
    juce::File presetRoot() const;      // <user data>/Presets (created on first save)
    std::unique_ptr<sd::PresetIndex> index;
    std::vector<sd::PresetIndex::Hit> hits;
    bool showRecent = false;
    bool loadHit (int row, juce::String& error);   // kit → whole kit; pad/fx → selected pad; map → note map

private:
    Editor& ed;
    juce::TextEditor search;
    juce::ComboBox kind, mapBox, mapHow;
    juce::TextButton bRecent { "Recent" }, bFav { "Favourite" }, bTags { "Tags…" }, bLoad { "Load" }, bFolder { "Add folder…" };
    juce::TextButton bSavePad { "Save pad…" }, bSavePadR { "Save pad + routing…" }, bSaveMap { "Save MIDI map…" }, bApplyMap { "Apply map" };
    juce::TextButton bCollect { "Save collected folder…" }, bMono { "Save portable file…" };
    juce::ListBox list;
    juce::Label info;
    juce::StringArray extraFolders;
    std::unique_ptr<juce::FileChooser> chooser;
    int getNumRows() override { return (int) hits.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void saveTo (const juce::String& title, const juce::String& ext, std::function<bool (const juce::File&, juce::String&)> fn);
};
} // namespace sdp
