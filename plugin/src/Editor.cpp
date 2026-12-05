#include "Editor.h"
#include "sd/DropRules.h"

namespace sdp
{
using namespace sd;
namespace
{
constexpr int kW = 1120, kH = 720;            // logical layout; the whole UI scales (840 / 1120 / 1680 = 0.75 / 1 / 1.5)
const juce::uint32 kPadColours[] = { 0xff6e7f8d, 0xffe4572e, 0xfff2b134, 0xff9bc53d, 0xff29a3d1, 0xffb07cc6, 0xff3fd0c9, 0xffff7aa2 };

struct Root : juce::Component
{
    std::function<void (juce::Graphics&)> painter;
    void paint (juce::Graphics& g) override { if (painter) painter (g); }
};

void setupLabel (juce::Label& l, const juce::String& t, float size = 11.0f, juce::Colour c = Theme::dim())
{
    l.setText (t, juce::dontSendNotification);
    l.setFont (juce::Font (juce::FontOptions (size)));
    l.setColour (juce::Label::textColourId, c);
    l.setJustificationType (juce::Justification::centredLeft);
}
} // namespace

// ============================================================================================== look and feel
LnF::LnF()
{
    setColour (juce::ResizableWindow::backgroundColourId, Theme::bg());
    setColour (juce::TextButton::buttonColourId, Theme::panel2());
    setColour (juce::TextButton::textColourOffId, Theme::text());
    setColour (juce::TextButton::textColourOnId, Theme::bg());
    setColour (juce::ComboBox::backgroundColourId, Theme::panel2());
    setColour (juce::ComboBox::textColourId, Theme::text());
    setColour (juce::ComboBox::outlineColourId, Theme::line());
    setColour (juce::ComboBox::arrowColourId, Theme::dim());
    setColour (juce::PopupMenu::backgroundColourId, Theme::panel());
    setColour (juce::PopupMenu::textColourId, Theme::text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Theme::accent().withAlpha (0.25f));
    setColour (juce::Label::textColourId, Theme::text());
    setColour (juce::Label::textWhenEditingColourId, Theme::text());
    setColour (juce::TextEditor::backgroundColourId, Theme::panel2());
    setColour (juce::TextEditor::textColourId, Theme::text());
    setColour (juce::TextEditor::highlightColourId, Theme::accent().withAlpha (0.35f));
    setColour (juce::ListBox::backgroundColourId, Theme::panel2());
    setColour (juce::Slider::textBoxTextColourId, Theme::text());
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ToggleButton::textColourId, Theme::text());
}

void LnF::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    if (! std::isfinite (pos) || ! std::isfinite (start) || ! std::isfinite (end) || w <= 0 || h <= 0) return;   // never loop on a bad value
    pos = juce::jlimit (0.0f, 1.0f, pos);
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float a = start + pos * (end - start);
    juce::Path track; track.addCentredArc (c.x, c.y, r - 2, r - 2, 0, start, end, true);
    g.setColour (Theme::line()); g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float from = bipolar ? start + (float) ((0 - s.getMinimum()) / (s.getMaximum() - s.getMinimum())) * (end - start) : start;
    juce::Path val; val.addCentredArc (c.x, c.y, r - 2, r - 2, 0, juce::jmin (from, a), juce::jmax (from, a), true);
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId, true) == juce::Colour() ? Theme::accent() : Theme::accent());
    g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Theme::panel2()); g.fillEllipse (b.withSizeKeepingCentre (r * 1.3f, r * 1.3f));
    juce::Path tick; tick.addRoundedRectangle (-1.5f, -r * 0.62f, 3.0f, r * 0.34f, 1.5f);
    g.setColour (Theme::text()); g.fillPath (tick, juce::AffineTransform::rotation (a).translated (c.x, c.y));
}

void LnF::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle st, juce::Slider& s)
{
    if (st != juce::Slider::LinearHorizontal && st != juce::Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, st, s); return; }
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto track = b.withSizeKeepingCentre (b.getWidth(), 4.0f);
    g.setColour (Theme::line()); g.fillRoundedRectangle (track, 2.0f);
    g.setColour (Theme::accent()); g.fillRoundedRectangle (track.withRight (pos), 2.0f);
    g.setColour (Theme::text()); g.fillEllipse (juce::Rectangle<float> (10, 10).withCentre ({ pos, b.getCentreY() }));
}

void LnF::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    if (b.getName() == "colour") { g.setColour (c.withMultipliedBrightness (over ? 1.15f : 1.0f)); g.fillRoundedRectangle (r.reduced (3), 4.0f); return; }
    const bool on = b.getToggleState();
    g.setColour (on ? Theme::accent() : (down ? Theme::line() : (over ? Theme::panel2().brighter (0.08f) : Theme::panel2())));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Theme::line()); g.drawRoundedRectangle (r, 5.0f, 1.0f);
}

void LnF::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const auto col = b.getName() == "solo" ? Theme::accent2() : (b.getName() == "mute" ? Theme::bad() : Theme::accent());
    g.setColour (on ? col : (over ? Theme::panel2().brighter (0.08f) : Theme::panel2()));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? col : Theme::line()); g.drawRoundedRectangle (r, 5.0f, 1.0f);
    g.setColour (on ? Theme::bg() : Theme::text());
    g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void LnF::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (Theme::panel2()); g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Theme::line()); g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path p; const float cx = (float) w - 11, cy = (float) h * 0.5f;
    p.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
    g.setColour (Theme::dim()); g.fillPath (p);
}

// ============================================================================================== pad grid
int PadGrid::columns() const { return ed.kit.layout == 16 ? 4 : 8; }
int PadGrid::rows() const { return ed.kit.layout == 64 ? 8 : 4; }

juce::Rectangle<float> PadGrid::padBounds (int pad) const
{
    const int c = columns(), r = rows();
    const float gap = 6.0f;
    const float cw = ((float) getWidth() - gap * (float) (c - 1)) / (float) c, ch = ((float) getHeight() - gap * (float) (r - 1)) / (float) r;
    const int col = pad % c, row = pad / c;
    return { (float) col * (cw + gap), (float) row * (ch + gap), cw, ch };
}

int PadGrid::padAt (juce::Point<int> p) const
{
    for (int i = 0; i < ed.kit.layout; ++i) if (padBounds (i).contains (p.toFloat())) return i;
    return -1;
}

void PadGrid::paint (juce::Graphics& g)
{
    for (int i = 0; i < ed.kit.layout; ++i)
    {
        const auto b = padBounds (i);
        const auto& p = ed.kit.pads[(size_t) i];
        const bool sel = i == ed.selectedPad;
        const auto colour = juce::Colour (p.colour);
        g.setColour (Theme::panel2().interpolatedWith (colour, 0.10f + 0.55f * flash[(size_t) i]));
        g.fillRoundedRectangle (b, 7.0f);
        g.setColour (colour); g.fillRoundedRectangle (b.withHeight (4.0f).reduced (6.0f, 0).translated (0, 3), 2.0f);
        const bool inMulti = ! sel && ed.isPadInSelection (i);
        const bool dragTarget = dragPad >= 0 && i == dropPad && i != dragPad;
        if (inMulti) { g.setColour (Theme::accent().withAlpha (0.10f)); g.fillRoundedRectangle (b, 7.0f); }
        g.setColour (sel ? Theme::accent() : (i == dropPad || dragTarget ? Theme::accent2() : (inMulti ? Theme::accent().withAlpha (0.75f) : Theme::line())));
        g.drawRoundedRectangle (b.reduced (0.5f), 7.0f, sel || i == dropPad || inMulti ? 2.0f : 1.0f);
        const bool small = b.getHeight() < 60;
        auto inner = b.reduced (8.0f, small ? 5.0f : 8.0f).withTrimmedTop (4);
        const bool empty = ! p.used || p.layers.empty();
        g.setColour (empty ? Theme::dim() : Theme::text());
        g.setFont (juce::Font (juce::FontOptions (small ? 11.0f : 13.0f, juce::Font::bold)));
        g.drawFittedText (empty ? juce::String ("Drop sample") : p.name, inner.removeFromTop (small ? 15.0f : 18.0f).toNearestInt(), juce::Justification::centredLeft, 1);
        g.setFont (juce::Font (juce::FontOptions (small ? 9.5f : 11.0f)));
        g.setColour (Theme::dim());
        juce::String info = juce::String (i + 1);
        if (! p.notes.empty()) info << "  " << Editor::noteName (p.notes[0].note) << (p.notes[0].channel > 0 ? " ch" + juce::String (p.notes[0].channel) : juce::String());
        g.drawText (info, inner.removeFromBottom (small ? 12.0f : 14.0f).toNearestInt(), juce::Justification::centredLeft);
        juce::String tags;
        if (p.bus >= 0 && ed.kit.buses[(size_t) p.bus].used)   // beta: routed into a bus – show the bus, and its output if that is off
        {
            const auto& bu = ed.kit.buses[(size_t) p.bus];
            tags << (bu.name.isNotEmpty() ? bu.name.toUpperCase().substring (0, 10) : "BUS " + juce::String (p.bus + 1)) << (ed.proc.isOutputEnabled (bu.output) ? "  " : " OFF (silent)  ");
        }
        else if (p.output > 0) tags << "OUT " << (p.output + 1) << (ed.proc.isOutputEnabled (p.output) ? "  " : " OFF (silent)  ");   // GPT-M1-09
        if (p.chokeGroup > 0) tags << "CH" << p.chokeGroup << "  ";
        if (p.layers.size() > 1) tags << p.layers.size() << "L";
        if (ed.padExceedsValidatedRatio (i)) tags << "  SRC>4";   // GPT-M1-12: outside the validated anti-aliasing range
        auto tagRow = inner.removeFromBottom (small ? 13.0f : 15.0f);
        const int st = ed.padStatus (i);
        if (st > 0)
        {   // status pill on the tag row (left), tags follow it
            const auto badge = tagRow.removeFromLeft (small ? 30.0f : 50.0f).withSizeKeepingCentre (small ? 30.0f : 50.0f, 12.0f);
            tagRow.removeFromLeft (4);
            g.setColour (st == 2 ? Theme::bad() : Theme::warn()); g.fillRoundedRectangle (badge, 3.0f);
            g.setColour (Theme::bg()); g.setFont (juce::Font (juce::FontOptions (8.5f, juce::Font::bold)));
            g.drawText (st == 2 ? (small ? "MISS" : "MISSING") : (small ? "CHG" : "CHANGED"), badge.toNearestInt(), juce::Justification::centred);
            g.setFont (juce::Font (juce::FontOptions (small ? 9.5f : 11.0f)));
        }
        g.setColour (Theme::dim());
        if (! small || st == 0) g.drawText (tags, tagRow.toNearestInt(), juce::Justification::centredLeft);
        const auto* pp = ed.proc.params().getRawParameterValue (padParamId (i, "mute"));
        if (i < kV1Pads && pp != nullptr && pp->load() > 0.5f) { g.setColour (Theme::bad().withAlpha (0.8f)); g.fillEllipse (b.getRight() - 12, b.getBottom() - 12, 6, 6); }
        // v0.2.4: what a drop here will do (T-05 file drops, T-04/T-07 pad drags)
        juce::String hint;
        if (dragPad >= 0 && i == dropPad && i != dragPad) hint = juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown() ? "+ Layers" : "Copy here";
        else if (dragPad < 0 && i == dropPad && ! empty) hint = dropShift ? "+ Layer" : "Replace  (Shift: + layer)";
        if (hint.isNotEmpty())
        {
            const auto hb = b.reduced (6.0f).withTrimmedTop (b.getHeight() * 0.35f).withHeight (18.0f);
            g.setColour (Theme::bg().withAlpha (0.85f)); g.fillRoundedRectangle (hb, 4.0f);
            g.setColour (Theme::accent2()); g.setFont (juce::Font (juce::FontOptions (small ? 9.5f : 11.0f, juce::Font::bold)));
            g.drawFittedText (hint, hb.toNearestInt(), juce::Justification::centred, 1);
        }
        if (i == dragPad) { g.setColour (Theme::bg().withAlpha (0.35f)); g.fillRoundedRectangle (b, 7.0f); }
    }
}

void PadGrid::mouseDown (const juce::MouseEvent& e)
{
    const int p = padAt (e.getPosition());
    if (p < 0) return;
    dragPad = -1; downAt = e.getPosition();
    if (e.mods.isPopupMenu()) { ed.showPadMenu (p); return; }   // v0.2.4: right click = pad menu
    const bool ctrl = e.mods.isCtrlDown() || e.mods.isCommandDown(), shift = e.mods.isShiftDown();
    ed.clickPad (p, ctrl, shift);
    if (ctrl || shift) return;                                   // selecting several pads does not play them
    pressedPad = p;
    const int vel = juce::jlimit (1, 127, 40 + juce::roundToInt (87.0f * (1.0f - (float) (e.y - padBounds (p).getY()) / padBounds (p).getHeight())));
    ed.proc.engine().audition (p, vel);   // higher on the pad = louder
}

void PadGrid::mouseDrag (const juce::MouseEvent& e)
{
    // v0.2.4 (T-07): a plain click that moves becomes a pad drag; the click's audition is released
    if (pressedPad < 0 || e.mods.isPopupMenu()) return;
    if (dragPad < 0 && e.getPosition().getDistanceFrom (downAt) < 6) return;
    if (dragPad < 0) { dragPad = pressedPad; ed.proc.engine().audition (pressedPad, 0); }
    dropPad = padAt (e.getPosition());
    repaint();
}

void PadGrid::mouseUp (const juce::MouseEvent& e)
{
    if (dragPad >= 0)
    {
        const int src = dragPad, dst = padAt (e.getPosition());
        dragPad = -1; dropPad = -1; pressedPad = -1;
        if (dst >= 0 && dst != src) ed.dropPadOnPad (src, dst, e.mods.isShiftDown());
        repaint();
        return;
    }
    if (pressedPad >= 0) ed.proc.engine().audition (pressedPad, 0);
    pressedPad = -1;
}

void PadGrid::filesDropped (const juce::StringArray& files, int x, int y)
{
    dropPad = -1;
    const int p = padAt ({ x, y });
    if (p < 0 && ! files[0].endsWithIgnoreCase (".dudukit")) { repaint(); return; }
    const bool asLayers = juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown();
    const auto summary = ed.proc.assignFiles (files, juce::jmax (0, p), asLayers);
    ed.selectPad (juce::jmax (0, p));
    if (summary.isNotEmpty()) ed.setMessage (summary);
    repaint();
}

// ============================================================================================== waveform
void Waveform::setData (std::shared_ptr<const SampleData> d)
{
    if (d == data) return;
    data = std::move (d);
    viewA = 0; viewB = data != nullptr ? data->frames : 0;
    computePeaks();
    repaint();
}

void Waveform::setView (juce::int64 a, juce::int64 b)
{
    if (data == nullptr) return;
    const juce::int64 minSpan = juce::jmin<juce::int64> (data->frames, 64);
    a = juce::jlimit<juce::int64> (0, data->frames, a); b = juce::jlimit<juce::int64> (0, data->frames, b);
    if (b - a < minSpan) { const auto c = (a + b) / 2; a = juce::jmax<juce::int64> (0, c - minSpan / 2); b = juce::jmin (data->frames, a + minSpan); a = b - minSpan; }
    viewA = a; viewB = b;
    computePeaks(); repaint();
}

void Waveform::zoomAt (float x, double factor)
{
    if (data == nullptr) return;
    const auto at = frameAt (x);
    const double span = (double) (viewB - viewA) * factor;
    const double rel = (double) (at - viewA) / (double) juce::jmax<juce::int64> (1, viewB - viewA);
    const auto a = (juce::int64) ((double) at - rel * span);
    setView (a, a + (juce::int64) span);
}

void Waveform::zoomToSelection()
{
    const auto& pd = ed.kit.pads[(size_t) ed.selectedPad];
    if (data == nullptr || ed.selectedLayer >= (int) pd.layers.size()) return;
    const auto& l = pd.layers[(size_t) ed.selectedLayer];
    const auto e = l.end < 0 ? data->frames : l.end, pad = (e - l.start) / 20;
    setView (l.start - pad, e + pad);
}

double Waveform::normaliseGainDb (const SampleData& d, juce::int64 start, juce::int64 end, double targetDb)
{
    // non-destructive: returns the layer gain that brings the peak of [start, end) to targetDb; the file is never changed
    end = end < 0 ? d.frames : juce::jmin (end, d.frames);
    float peak = 0;
    for (int ch = 0; ch < d.channels; ++ch) for (juce::int64 i = juce::jmax<juce::int64> (0, start); i < end; ++i) peak = juce::jmax (peak, std::abs (d.data (ch)[i]));
    if (peak <= 0) return 0.0;
    return juce::jlimit (-96.0, 24.0, targetDb - juce::Decibels::gainToDecibels ((double) peak));
}

void Waveform::computePeaks()
{
    peaksMin.clear(); peaksMax.clear();
    if (data == nullptr || viewB <= viewA) return;
    // bounded cost whatever the zoom: 600 columns x at most 256 reads per channel
    const int cols = 600;
    peaksMin.assign (cols, 0); peaksMax.assign (cols, 0);
    const juce::int64 span = viewB - viewA;
    for (int c = 0; c < cols; ++c)
    {
        const juce::int64 a = viewA + span * c / cols, b = juce::jmax (a + 1, viewA + span * (c + 1) / cols);
        float mn = 0, mx = 0;
        const juce::int64 step = juce::jmax<juce::int64> (1, (b - a) / 256);
        for (int ch = 0; ch < data->channels; ++ch)
            for (juce::int64 i = a; i < b && i < data->frames; i += step) { const float v = data->data (ch)[i]; mn = juce::jmin (mn, v); mx = juce::jmax (mx, v); }
        peaksMin[(size_t) c] = mn; peaksMax[(size_t) c] = mx;
    }
}

float Waveform::xOf (juce::int64 f) const { return data == nullptr || viewB <= viewA ? 0.0f : (float) getWidth() * (float) ((double) (f - viewA) / (double) (viewB - viewA)); }
juce::int64 Waveform::frameAt (float x) const { return data == nullptr ? 0 : juce::jlimit<juce::int64> (0, data->frames, viewA + (juce::int64) ((double) x / juce::jmax (1, getWidth()) * (double) (viewB - viewA))); }

void Waveform::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (Theme::panel2()); g.fillRoundedRectangle (b, 6.0f);
    const auto& pd = ed.kit.pads[(size_t) ed.selectedPad];
    if (data == nullptr || ed.selectedLayer >= (int) pd.layers.size())
    {
        g.setColour (Theme::dim()); g.setFont (juce::Font (juce::FontOptions (12.0f)));
        juce::String why = "Drop an audio file on a pad (Shift+drop adds layers)";
        if (ed.selectedLayer < (int) pd.layers.size())
        {
            why = juce::File (pd.layers[(size_t) ed.selectedLayer].sample.absPath).getFileName() + " – not loaded";
            if ((size_t) ed.selectedPad < ed.states.size() && (size_t) ed.selectedLayer < ed.states[(size_t) ed.selectedPad].size())
            {
                const auto& st = ed.states[(size_t) ed.selectedPad][(size_t) ed.selectedLayer];
                why = juce::File (pd.layers[(size_t) ed.selectedLayer].sample.absPath).getFileName() + ": " + statusText (st.status) + (st.message.isNotEmpty() ? "\n" + st.message : juce::String());
            }
            g.setColour (Theme::warn());
        }
        g.drawFittedText (why, getLocalBounds().reduced (12), juce::Justification::centred, 3);
        return;
    }
    const auto& l = pd.layers[(size_t) ed.selectedLayer];
    const juce::int64 s = dragging ? dragStart : l.start, e = dragging ? dragEnd : (l.end < 0 ? data->frames : l.end);
    const float xs = xOf (s), xe = xOf (e), mid = b.getCentreY(), half = b.getHeight() * 0.45f;
    g.setColour (Theme::bg().withAlpha (0.35f));
    g.fillRect (b.withRight (xs)); g.fillRect (b.withLeft (xe));
    const auto col = juce::Colour (pd.colour).brighter (0.4f);
    for (size_t c = 0; c < peaksMin.size(); ++c)
    {
        const float x = (float) c * b.getWidth() / (float) peaksMin.size();
        const bool inside = x >= xs && x <= xe;
        g.setColour (inside ? col : Theme::dim().withAlpha (0.5f));
        g.drawVerticalLine ((int) x, mid - peaksMax[c] * half, mid - peaksMin[c] * half + 1);
    }
    // fades (in source frames)
    auto fadeW = [this] (double ms) { return data == nullptr ? 0.0f : xOf (viewA + (juce::int64) (ms * data->rate / 1000.0)) + xOf (0) - xOf (viewA); };
    g.setColour (Theme::accent2().withAlpha (0.25f));
    if (l.fadeInMs > 0) { juce::Path p; const float a = l.reverse ? xe : xs, w = (fadeW (l.fadeInMs) - xOf (0)) * (l.reverse ? -1 : 1); p.addTriangle (a, b.getY(), a + w, b.getY(), a, b.getBottom()); g.fillPath (p); }
    if (l.fadeOutMs > 0) { juce::Path p; const float a = l.reverse ? xs : xe, w = (fadeW (l.fadeOutMs) - xOf (0)) * (l.reverse ? 1 : -1); p.addTriangle (a, b.getY(), a + w, b.getY(), a, b.getBottom()); g.fillPath (p); }
    // fade handles (drag the dots)
    {
        const float fi = dragging == 3 ? (float) dragFadeMs : (float) l.fadeInMs, fo = dragging == 4 ? (float) dragFadeMs : (float) l.fadeOutMs;
        const float hx1 = l.reverse ? xe - (fadeW (fi) - xOf (0)) : xs + (fadeW (fi) - xOf (0)), hx2 = l.reverse ? xs + (fadeW (fo) - xOf (0)) : xe - (fadeW (fo) - xOf (0));
        g.setColour (Theme::accent2()); g.fillEllipse (hx1 - 4, b.getY() + 2, 8, 8); g.fillEllipse (hx2 - 4, b.getY() + 2, 8, 8);
    }
    if (viewA > 0 || viewB < data->frames)
    {
        g.setColour (Theme::accent().withAlpha (0.6f));
        const float w = b.getWidth() * (float) ((double) (viewB - viewA) / (double) data->frames), x0 = b.getWidth() * (float) ((double) viewA / (double) data->frames);
        g.fillRect (x0, b.getBottom() - 3.0f, juce::jmax (4.0f, w), 3.0f);   // where the zoomed view sits in the sample
    }
    g.setColour (Theme::accent());
    g.fillRect (xs - 1, b.getY(), 2.0f, b.getHeight()); g.fillRect (xe - 1, b.getY(), 2.0f, b.getHeight());
    g.fillRect (xs, b.getY(), 8.0f, 8.0f); g.fillRect (xe - 8, b.getBottom() - 8, 8.0f, 8.0f);
    g.setColour (Theme::dim()); g.setFont (juce::Font (juce::FontOptions (10.5f)));
    const auto lenMs = (double) (e - s) / data->rate * 1000.0;
    g.drawText (juce::String (data->rate / 1000.0, 1) + " kHz  " + (data->channels == 2 ? "stereo" : "mono") + "  " + juce::String (lenMs, 0) + " ms" + (l.reverse ? "  REVERSE" : ""),
                getLocalBounds().reduced (8, 4), juce::Justification::topRight);
}

void Waveform::mouseDown (const juce::MouseEvent& e)
{
    if (data == nullptr) return;
    const auto& pd = ed.kit.pads[(size_t) ed.selectedPad];
    if (ed.selectedLayer >= (int) pd.layers.size()) return;
    if (e.mods.isPopupMenu()) { menu(); return; }
    const auto& l = pd.layers[(size_t) ed.selectedLayer];
    dragStart = l.start; dragEnd = l.end < 0 ? data->frames : l.end;
    // fade handles first (top strip near the dots), then the nearer of start/end
    const float msToPx = (float) getWidth() * (float) (data->rate / 1000.0 / (double) juce::jmax<juce::int64> (1, viewB - viewA));
    const float xs = xOf (dragStart), xe = xOf (dragEnd);
    const float hx1 = l.reverse ? xe - (float) l.fadeInMs * msToPx : xs + (float) l.fadeInMs * msToPx;
    const float hx2 = l.reverse ? xs + (float) l.fadeOutMs * msToPx : xe - (float) l.fadeOutMs * msToPx;
    if (e.y < 16 && std::abs ((float) e.x - hx1) < 8) { dragging = 3; dragFadeMs = l.fadeInMs; return; }
    if (e.y < 16 && std::abs ((float) e.x - hx2) < 8) { dragging = 4; dragFadeMs = l.fadeOutMs; return; }
    dragging = std::abs ((float) e.x - xs) < std::abs ((float) e.x - xe) ? 1 : 2;
    mouseDrag (e);
}

void Waveform::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == 0 || data == nullptr) return;
    const auto f = frameAt ((float) e.x);
    const auto& pd = ed.kit.pads[(size_t) ed.selectedPad];
    const bool rev = ed.selectedLayer < (int) pd.layers.size() && pd.layers[(size_t) ed.selectedLayer].reverse;
    const double regionMs = (double) (dragEnd - dragStart) / data->rate * 1000.0;
    if (dragging == 1) dragStart = juce::jlimit<juce::int64> (0, dragEnd - 1, f);
    else if (dragging == 2) dragEnd = juce::jlimit<juce::int64> (dragStart + 1, data->frames, f);
    else if (dragging == 3) dragFadeMs = juce::jlimit (0.0, regionMs, (double) ((rev ? dragEnd - f : f - dragStart)) / data->rate * 1000.0);
    else if (dragging == 4) dragFadeMs = juce::jlimit (0.0, regionMs, (double) ((rev ? f - dragStart : dragEnd - f)) / data->rate * 1000.0);
    repaint();
}

void Waveform::mouseUp (const juce::MouseEvent&)
{
    if (dragging == 0 || data == nullptr) return;
    const auto s = dragStart, en = dragEnd, frames = data->frames;
    const int d = dragging; const double fade = dragFadeMs;
    dragging = 0;
    // non-destructive: only the layer's settings change, the file is never touched
    if (d == 3) ed.editLayer ([fade] (Layer& l) { l.fadeInMs = fade; });
    else if (d == 4) ed.editLayer ([fade] (Layer& l) { l.fadeOutMs = fade; });
    else ed.editLayer ([&] (Layer& l) { l.start = s; l.end = en >= frames ? -1 : en; });
}

void Waveform::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (data == nullptr) return;
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {   // scroll
        const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        const auto shift = (juce::int64) ((double) (viewB - viewA) * -d * 0.5);
        const auto span = viewB - viewA; auto a = juce::jlimit<juce::int64> (0, data->frames - span, viewA + shift);
        setView (a, a + span);
    }
    else zoomAt ((float) e.x, w.deltaY > 0 ? 0.8 : 1.25);
}

void Waveform::mouseDoubleClick (const juce::MouseEvent&) { if (data != nullptr) setView (0, data->frames); }

void Waveform::menu()
{
    const auto& pd = ed.kit.pads[(size_t) ed.selectedPad];
    if (data == nullptr || ed.selectedLayer >= (int) pd.layers.size()) return;
    const auto& l = pd.layers[(size_t) ed.selectedLayer];
    juce::PopupMenu m;
    m.addItem (1, "Normalise layer to -0.3 dBFS (gain only)");
    m.addItem (2, "Zoom to start/end"); m.addItem (3, "Show whole sample");
    m.addSeparator();
    m.addItem (4, "Reset start/end"); m.addItem (5, "Reset fades");
    m.addItem (6, "Reverse", true, l.reverse);
    m.addSeparator();
    m.addItem (7, "Render pad to a new WAV file...");
    juce::Component::SafePointer<Waveform> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe] (int r)
    {
        if (safe == nullptr || r == 0 || safe->data == nullptr) return;
        auto& w = *safe; auto& e = w.ed;
        const auto& pdd = e.kit.pads[(size_t) e.selectedPad];
        if (e.selectedLayer >= (int) pdd.layers.size()) return;
        const auto& ll = pdd.layers[(size_t) e.selectedLayer];
        if (r == 1) { const double g = normaliseGainDb (*w.data, ll.start, ll.end); e.editLayer ([g] (Layer& x) { x.gainDb = g; }); }
        else if (r == 2) w.zoomToSelection();
        else if (r == 3) w.setView (0, w.data->frames);
        else if (r == 4) e.editLayer ([] (Layer& x) { x.start = 0; x.end = -1; });
        else if (r == 5) e.editLayer ([] (Layer& x) { x.fadeInMs = 0; x.fadeOutMs = 0; });
        else if (r == 6) e.editLayer ([] (Layer& x) { x.reverse = ! x.reverse; });
        else if (r == 7) e.renderSelectedPadToFile();
    });
}

void Editor::renderSelectedPadToFile()
{
    const int pad = selectedPad;
    const auto& pd = kit.pads[(size_t) pad];
    const auto kf = proc.getKitFile();
    auto dir = kf.existsAsFile() ? kf.getParentDirectory() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    auto name = juce::File::createLegalFileName ((pd.name.isNotEmpty() ? pd.name : "Pad " + juce::String (pad + 1)) + " render.wav");
    chooser = std::make_unique<juce::FileChooser> ("Render pad to a NEW file (existing files are never overwritten)", dir.getChildFile (name).getNonexistentSibling(), "*.wav");
    juce::Component::SafePointer<Editor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [safe, pad] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        auto f = fc.getResult(); if (f == juce::File()) return;
        if (! f.hasFileExtension ("wav")) f = f.withFileExtension ("wav");
        // synchronous on the message thread: bounded (30 s of audio, offline engine) and nothing outlives the processor
        juce::MouseCursor::showWaitCursor();
        const auto r = safe->proc.renderPadToNewFile (pad, f, 100);
        juce::MouseCursor::hideWaitCursor();
        const double sr = safe->proc.getSampleRate() >= 8000 ? safe->proc.getSampleRate() : 48000.0;
        const auto msg = r.ok ? f.getFullPathName() + "\n" + juce::String ((double) r.frames / sr, 2) + " s, peak "
                                  + juce::String (juce::Decibels::gainToDecibels (r.peak), 1) + " dBFS" + (r.hitLengthLimit ? " (stopped at the 30 s limit)" : "")
                              : r.error;
        juce::AlertWindow::showMessageBoxAsync (r.ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                                r.ok ? "Pad rendered (velocity 100, pad chain, no bus/master processing)" : "Render not written", msg, {}, safe.getComponent());
    });
}

// ============================================================================================== layer list
struct Editor::LayerModel : juce::ListBoxModel
{
    Editor& ed;
    explicit LayerModel (Editor& e) : ed (e) {}
    int getNumRows() override { return (int) ed.kit.pads[(size_t) ed.selectedPad].layers.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        const auto& pd = ed.kit.pads[(size_t) ed.selectedPad];
        if (row >= (int) pd.layers.size()) return;
        const auto& l = pd.layers[(size_t) row];
        if (sel) { g.setColour (Theme::accent().withAlpha (0.18f)); g.fillRect (0, 0, w, h); }
        LayerState st;
        if ((size_t) ed.selectedPad < ed.states.size() && (size_t) row < ed.states[(size_t) ed.selectedPad].size()) st = ed.states[(size_t) ed.selectedPad][(size_t) row];
        const bool ok = st.status == SampleStatus::Ok;
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.setColour (Theme::dim()); g.drawText (juce::String (row + 1), 6, 0, 18, h, juce::Justification::centredLeft);
        g.setColour (Theme::text()); g.drawText (juce::File (l.sample.absPath).getFileName(), 24, 0, w - 200, h, juce::Justification::centredLeft, true);
        g.setColour (Theme::dim()); g.drawText ("vel " + juce::String (l.velLo) + "-" + juce::String (l.velHi), w - 170, 0, 70, h, juce::Justification::centredLeft);
        g.setColour (ok ? (st.unverified ? Theme::warn() : Theme::accent2()) : (st.status == SampleStatus::Changed ? Theme::warn() : Theme::bad()));
        g.drawText (ok ? (st.unverified ? "ok (unverified)" : "ok") : statusText (st.status), w - 100, 0, 96, h, juce::Justification::centredRight, true);
    }
    void selectedRowsChanged (int row) override { if (row >= 0) ed.selectLayer (row); }
};

// ============================================================================================== editor
Editor::Editor (Processor& owner) : juce::AudioProcessorEditor (owner), proc (owner)
{
    setLookAndFeel (&lnf);
    auto* rootPtr = new Root();
    root.reset (rootPtr);
    rootPtr->painter = [this] (juce::Graphics& g) { paintRoot (g); };
    addAndMakeVisible (*rootPtr);
    root->setBounds (0, 0, kW, kH);
    auto add = [rootPtr] (juce::Component& c) { rootPtr->addAndMakeVisible (c); };

    for (auto* b : { &bNew, &bLoad, &bSave, &bSaveAs, &bFind, &bStop }) add (*b);
    add (bProblems); bProblems.setVisible (false);
    bStop.setTooltip ("Stop all sounds now (5 ms fade). REAPER does not pass MIDI panic (CC 120/123) to VST3 instruments.");
    bStop.setColour (juce::TextButton::buttonColourId, Theme::bad().withAlpha (0.55f));
    bStop.onClick = [this] { proc.stopAllSounds(); };
    bProblems.setColour (juce::TextButton::buttonColourId, Theme::bad().withAlpha (0.75f));
    bProblems.setColour (juce::TextButton::textColourOffId, Theme::warn());
    bProblems.onClick = [this] { showView (1); routing->showChecksMenu(); };
    bNew.onClick = [this] { proc.newKit(); selectPad (0); };
    bLoad.onClick = [this] { showLoadDialog(); };
    bSave.onClick = [this] { showSaveDialog (false); };
    bSaveAs.onClick = [this] { showSaveDialog (true); };
    bFind.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add a folder to search for missing samples", juce::File::getSpecialLocation (juce::File::userHomeDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult() == juce::File()) return;
            auto f = proc.getSearchFolders(); f.addIfNotAlreadyThere (fc.getResult().getFullPathName()); proc.setSearchFolders (f);
        });
    };
    add (kitName); kitName.setEditable (true); kitName.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    kitName.onTextChange = [this] { const auto t = kitName.getText(); proc.editKit ([t] (Kit& k) { k.name = t; }); };
    add (layoutBox); layoutBox.addItem ("16 pads", 16); layoutBox.addItem ("32 pads", 32); layoutBox.addItem ("64 pads", 64);
    layoutBox.onChange = [this] { if (refreshing) return; const int v = layoutBox.getSelectedId(); proc.editKit ([v] (Kit& k) { k.layout = v; }); kit.layout = v; if (selectedPad >= v) selectPad (0); pruneSelection(); grid.repaint(); };
    add (qualityBox); qualityBox.addItem ("High quality", 1); qualityBox.addItem ("Draft (low CPU)", 2); qualityBox.addItem ("Draft live, High render", 3);
    qualityBox.onChange = [this]
    {
        if (refreshing) return;
        const int id = qualityBox.getSelectedId();
        proc.editKit ([id] (Kit& k) { k.quality = id == 1 ? Quality::High : Quality::Draft; k.highQualityRender = id == 3; });
    };
    add (master); masterAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params(), kMasterId, master);
    // beta: view tabs + edit actions
    for (auto* b : { &tabKit, &tabRouting, &tabMixer, &tabPresets, &bUndo, &bRedo, &bCopy, &bPaste }) add (*b);
    int vi = 0;
    for (auto* b : { &tabKit, &tabRouting, &tabMixer, &tabPresets })
    {
        b->setClickingTogglesState (false); b->setColour (juce::TextButton::buttonOnColourId, Theme::accent().withAlpha (0.45f));
        const int v = vi++; b->onClick = [this, v] { showView (v); };
    }
    bUndo.onClick = [this] { proc.undo(); };
    bRedo.onClick = [this] { proc.redo(); };
    bCopy.onClick = [this] { copySelectedPad(); };
    bPaste.onClick = [this] { pasteToSelectedPad (false); };
    routing = std::make_unique<RoutingView> (*this); mixer = std::make_unique<MixerView> (*this); presets = std::make_unique<PresetView> (*this);
    for (juce::Component* c : { (juce::Component*) routing.get(), (juce::Component*) mixer.get(), (juce::Component*) presets.get() }) { rootPtr->addChildComponent (*c); }
    add (stats); setupLabel (stats, "", 11.0f); stats.setJustificationType (juce::Justification::centredLeft);
    add (grid);

    add (padTitle); setupLabel (padTitle, "", 11.0f, Theme::accent());
    add (padName); padName.setEditable (true); padName.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    padName.onTextChange = [this] { const auto t = padName.getText(); edit ([t] (Pad& p) { p.name = t; }); };
    bColour.setName ("colour"); bColour.setTooltip ("Pad colour (click to change)");
    add (bColour); bColour.onClick = [this] { edit ([] (Pad& p) { int i = 0; for (; i < 8; ++i) if (kPadColours[i] == p.colour) break; p.colour = kPadColours[(i + 1) % 8]; }); };
    add (bPlay); bPlay.onStateChange = [this] { if (bPlay.isDown()) proc.engine().audition (selectedPad, 110); };
    bPlay.onClick = [this] { proc.engine().audition (selectedPad, 0); };
    tMute.setName ("mute"); tSolo.setName ("solo");
    add (tMute); add (tSolo);
    for (auto* k : { &kLevel, &kPan, &kTune, &kVel })
    {
        add (*k); k->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 14);
        k->setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    }
    kVel.setRange (0, 1, 0.01); kVel.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + " %"; };
    kVel.onValueChange = [this] { if (refreshing) return; const double v = kVel.getValue(); edit ([v] (Pad& p) { p.velSens = v; }); };
    for (auto* l : { &lLevel, &lPan, &lTune, &lVel }) { add (*l); }
    setupLabel (lLevel, "LEVEL"); setupLabel (lPan, "PAN"); setupLabel (lTune, "TUNE"); setupLabel (lVel, "VEL SENS");
    for (auto* l : { &lLevel, &lPan, &lTune, &lVel }) l->setJustificationType (juce::Justification::centred);
    add (wave);
    layerModel = std::make_unique<LayerModel> (*this);
    add (layerList); layerList.setModel (layerModel.get()); layerList.setRowHeight (20); layerList.setOutlineThickness (0);
    for (auto* b : { &bAddLayer, &bRemoveLayer, &bLocate, &bAccept }) add (*b);
    bAddLayer.onClick = [this] { addLayerFromChooser(); };
    bRemoveLayer.onClick = [this] { const int l = selectedLayer; edit ([l] (Pad& p) { if (l < (int) p.layers.size()) p.layers.erase (p.layers.begin() + l); }); selectLayer (juce::jmax (0, l - 1)); };
    bLocate.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Locate sample", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        { if (fc.getResult().existsAsFile()) proc.relinkLayer (selectedPad, selectedLayer, fc.getResult()); });
    };
    bAccept.onClick = [this] { proc.acceptChangedAudio (selectedPad, selectedLayer); };

    auto slider = [&] (juce::Slider& s, juce::Label& l, const char* name, double lo, double hi, double step, const char* suffix, std::function<void (Layer&, double)> set)
    {
        add (s); add (l); setupLabel (l, name);
        s.setSliderStyle (juce::Slider::LinearHorizontal); s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 16);
        s.setRange (lo, hi, step); s.setTextValueSuffix (suffix);
        s.onValueChange = [this, &s, set] { if (refreshing) return; const double v = s.getValue(); editLayer ([set, v] (Layer& L) { set (L, v); }); };
    };
    slider (sFadeIn, lFadeIn, "FADE IN", 0, 500, 0.1, " ms", [] (Layer& L, double v) { L.fadeInMs = v; });
    slider (sFadeOut, lFadeOut, "FADE OUT", 0, 2000, 0.1, " ms", [] (Layer& L, double v) { L.fadeOutMs = v; });
    slider (sGain, lGain, "GAIN", -48, 24, 0.1, " dB", [] (Layer& L, double v) { L.gainDb = v; });
    slider (sLTune, lLTune, "TUNE", -24, 24, 0.01, " st", [] (Layer& L, double v) { L.tuneSemis = v; });
    slider (sVelLo, lVelLo, "VEL LOW", 1, 127, 1, "", [] (Layer& L, double v) { L.velLo = (int) v; L.velHi = juce::jmax (L.velHi, L.velLo); });
    slider (sVelHi, lVelHi, "VEL HIGH", 1, 127, 1, "", [] (Layer& L, double v) { L.velHi = (int) v; L.velLo = juce::jmin (L.velLo, L.velHi); });
    add (tReverse); tReverse.onClick = [this] { if (refreshing) return; const bool r = tReverse.getToggleState(); editLayer ([r] (Layer& L) { L.reverse = r; }); };

    auto envKnob = [&] (juce::Slider& s, juce::Label& l, const char* name, double hi, const char* suffix, std::function<void (Envelope&, double)> set)
    {
        add (s); add (l); setupLabel (l, name); l.setJustificationType (juce::Justification::centred);
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        s.setRange (0, hi, 0.1); if (hi > 2) s.setSkewFactorFromMidPoint (hi / 20); s.setTextValueSuffix (suffix);
        s.onValueChange = [this, &s, set] { if (refreshing) return; const double v = s.getValue(); edit ([set, v] (Pad& p) { set (p.env, v); }); };
    };
    envKnob (sA, lA, "ATTACK", 2000, " ms", [] (Envelope& e, double v) { e.attackMs = v; });
    envKnob (sH, lH, "HOLD", 2000, " ms", [] (Envelope& e, double v) { e.holdMs = v; });
    envKnob (sD, lD, "DECAY", 10000, " ms", [] (Envelope& e, double v) { e.decayMs = v; });
    envKnob (sS, lS, "SUSTAIN", 1, "", [] (Envelope& e, double v) { e.sustain = v; });
    sS.setRange (0, 1, 0.01); sS.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + " %"; };
    envKnob (sR, lR, "RELEASE", 10000, " ms", [] (Envelope& e, double v) { e.releaseMs = v; });
    add (lEnv); setupLabel (lEnv, "ENVELOPE", 11.0f, Theme::accent());

    auto combo = [&] (juce::ComboBox& c, juce::Label& l, const char* name) { add (c); add (l); setupLabel (l, name); };
    combo (playMode, lPlay, "PLAY"); playMode.addItem ("One-shot", 1); playMode.addItem ("Gate", 2);
    playMode.onChange = [this] { if (refreshing) return; const auto m = playMode.getSelectedId() == 2 ? PlayMode::Gate : PlayMode::OneShot; edit ([m] (Pad& p) { p.playMode = m; }); };
    combo (layerMode, lLayerMode, "LAYERS"); layerMode.addItem ("Velocity", 1); layerMode.addItem ("Round robin", 2); layerMode.addItem ("Random", 3);
    layerMode.addItem ("Stack (all layers)", 4); layerMode.addItem ("Probability", 5);
    layerMode.onChange = [this] { if (refreshing) return; const auto m = (LayerMode) (layerMode.getSelectedId() - 1); edit ([m] (Pad& p) { p.layerMode = m; }); };
    combo (randomMode, lRandom, "RANDOM"); randomMode.addItem ("Reproducible", 1); randomMode.addItem ("Reproducible, no repeat", 2); randomMode.addItem ("Free", 3);
    randomMode.onChange = [this] { if (refreshing) return; const auto m = (RandomMode) (randomMode.getSelectedId() - 1); edit ([m] (Pad& p) { p.randomMode = m; }); };
    combo (chokeBox, lChoke, "CHOKE"); chokeBox.addItem ("Off", 1); for (int i = 1; i <= 16; ++i) chokeBox.addItem ("Group " + juce::String (i), i + 1);
    chokeBox.onChange = [this] { if (refreshing) return; const int g = chokeBox.getSelectedId() - 1; edit ([g] (Pad& p) { p.chokeGroup = g; }); };
    combo (polyBox, lPoly, "VOICES"); for (int i = 1; i <= 16; ++i) polyBox.addItem (juce::String (i), i);
    polyBox.onChange = [this] { if (refreshing) return; const int v = polyBox.getSelectedId(); edit ([v] (Pad& p) { p.polyLimit = v; }); };
    combo (outputBox, lOutput, "ROUTE TO"); outputBox.addItem ("Main 1-2", 1); for (int i = 1; i <= kNumAux; ++i) outputBox.addItem ("Out " + juce::String (i + 1) + "  (" + juce::String (2 * i + 1) + "-" + juce::String (2 * i + 2) + ")", i + 1);
    // beta: destinations are the outputs and the kit's buses (ids 101..108)
    outputBox.onChange = [this]
    {
        if (refreshing) return;
        const int id = outputBox.getSelectedId();
        if (id > 100) { const int b = id - 101; edit ([b] (Pad& p) { p.bus = b; }); }
        else { const int o = id - 1; edit ([o] (Pad& p) { p.bus = -1; p.output = o; }); }
    };
    combo (noteBox, lNote, "NOTE"); for (int n = 0; n < 128; ++n) noteBox.addItem (noteName (n) + "  (" + juce::String (n) + ")", n + 1);
    noteBox.onChange = [this] { if (refreshing) return; const int n = noteBox.getSelectedId() - 1; edit ([n] (Pad& p) { if (p.notes.empty()) p.notes.push_back ({ n, 0 }); else p.notes[0].note = n; }); };
    combo (chanBox, lChan, "CHANNEL"); chanBox.addItem ("Any", 1); for (int c = 1; c <= 16; ++c) chanBox.addItem (juce::String (c), c + 1);
    chanBox.onChange = [this] { if (refreshing) return; const int c = chanBox.getSelectedId() - 1; edit ([c] (Pad& p) { if (p.notes.empty()) p.notes.push_back ({ 36, c }); else p.notes[0].channel = c; }); };
    add (bLearn); bLearn.setClickingTogglesState (true);
    bLearn.onClick = [this] { startLearn (bLearn.getToggleState()); };

    for (auto* b : { &bPrev, &bNext, &bRand }) add (*b);
    bPrev.setTooltip ("Previous sample in this folder"); bNext.setTooltip ("Next sample in this folder"); bRand.setTooltip ("Random sample from this folder");
    bPrev.onClick = [this] { proc.browseSample (selectedPad, selectedLayer, -1); };
    bNext.onClick = [this] { proc.browseSample (selectedPad, selectedLayer, +1); };
    bRand.onClick = [this] { proc.browseSample (selectedPad, selectedLayer, 0); };
    for (auto* b : { &bAssign, &bMove, &bShare }) { add (*b); b->setVisible (false); }
    bAssign.onClick = [this] { assignLastNoteToSelected(); };
    bMove.onClick = [this] { resolveLearnConflict (true); };
    bShare.onClick = [this] { resolveLearnConflict (false); };
    rootPtr->addMouseListener (this, true);   // any click or drag pins the selection (T-M02)
    add (tListen); tListen.setToggleState (Processor::listenFollowsPreference(), juce::dontSendNotification);   // v0.2.4 (T-06): default off, remembered
    tListen.onClick = [this] { Processor::setListenFollowsPreference (tListen.getToggleState()); };
    add (midiLog); setupLabel (midiLog, "MIDI: waiting for notes", 11.5f);
    add (message); setupLabel (message, "", 11.5f, Theme::warn()); message.setJustificationType (juce::Justification::centredRight);

    proc.setListening (true);   // Listen FIFO is written only while an editor is open (spec 13 §4.2)
    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (840, 540, 1680, 1080);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) kW / kH);
    refreshFromProcessor();
    setSize (kW, kH);
    startTimerHz (30);
}

Editor::~Editor()
{
    stopTimer();
    if (root != nullptr) root->removeMouseListener (this);
    proc.removeChangeListener (this);
    proc.setListening (false);
    setLookAndFeel (nullptr);
}

juce::String Editor::noteName (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 3); }

void Editor::paintRoot (juce::Graphics& g)
{
    g.fillAll (Theme::bg());
    g.setColour (Theme::panel()); g.fillRect (topArea);
    g.setColour (Theme::line()); g.drawHorizontalLine (topArea.getBottom(), 0, (float) kW);
    g.setColour (Theme::panel()); g.fillRoundedRectangle (panelArea.toFloat(), 8.0f);
    g.fillRect (stripArea);
    g.setColour (Theme::accent()); g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
    g.drawText ("SAMPLER", 16, 0, 90, topArea.getHeight(), juce::Justification::centredLeft);
    g.setColour (Theme::text()); g.drawText ("DUDU", 95, 0, 60, topArea.getHeight(), juce::Justification::centredLeft);
    g.setColour (Theme::dim()); g.setFont (juce::Font (juce::FontOptions (10.0f)));
    g.drawText ("v" SD_VERSION_STRING, 148, 4, 50, topArea.getHeight(), juce::Justification::centredLeft);
    g.setColour (Theme::dim()); g.setFont (juce::Font (juce::FontOptions (10.0f)));
    g.drawText ("MASTER", master.getX() - 50, topArea.getY(), 48, topArea.getHeight(), juce::Justification::centredRight);
    g.setColour (Theme::line()); g.drawHorizontalLine (wave.getY() - 8, (float) panelArea.getX() + 12, (float) panelArea.getRight() - 12);
    g.drawHorizontalLine (lEnv.getY() - 6, (float) panelArea.getX() + 12, (float) panelArea.getRight() - 12);
    g.drawHorizontalLine (lPlay.getY() - 6, (float) panelArea.getX() + 12, (float) panelArea.getRight() - 12);
}

void Editor::resized()
{
    const float s = (float) getWidth() / (float) kW;
    if (root != nullptr) root->setTransform (juce::AffineTransform::scale (s));
    topArea = { 0, 0, kW, 48 };
    stripArea = { 0, kH - 36, kW, 36 };
    tabArea = { 0, 48, kW, 30 };
    bodyArea = { 0, 78, kW, kH - 78 - 36 };
    {
        auto tr = tabArea.reduced (12, 3);
        for (auto* b : { &tabKit, &tabRouting, &tabMixer, &tabPresets }) { b->setBounds (tr.removeFromLeft (76)); tr.removeFromLeft (4); }
        for (auto* b : { &bPaste, &bCopy, &bRedo, &bUndo }) { b->setBounds (tr.removeFromRight (b == &bUndo || b == &bRedo ? 54 : 76)); tr.removeFromRight (4); }
        tr.removeFromLeft (8); bProblems.setBounds (tr.removeFromLeft (170));
    }
    for (juce::Component* c : { (juce::Component*) routing.get(), (juce::Component*) mixer.get(), (juce::Component*) presets.get() }) if (c != nullptr) c->setBounds (bodyArea);
    auto body = bodyArea.reduced (12, 8);
    panelArea = body.removeFromRight (470);
    body.removeFromRight (12);
    gridArea = body;
    grid.setBounds (gridArea);
    // top bar: logo | file buttons | kit name (flex) | find missing | layout | quality | master
    auto t = topArea.reduced (10, 9);
    t.removeFromLeft (180);
    for (auto* b : { &bNew, &bLoad, &bSave, &bSaveAs }) { b->setBounds (t.removeFromLeft (b == &bSaveAs ? 66 : 52)); t.removeFromLeft (5); }
    t.removeFromLeft (8);
    master.setBounds (t.removeFromRight (110)); t.removeFromRight (52);
    qualityBox.setBounds (t.removeFromRight (124)); t.removeFromRight (6);
    layoutBox.setBounds (t.removeFromRight (86)); t.removeFromRight (6);
    bFind.setBounds (t.removeFromRight (96)); t.removeFromRight (6);
    bStop.setBounds (t.removeFromRight (70)); t.removeFromRight (10);
    kitName.setBounds (t);
    layoutPadPanel (panelArea.reduced (12, 10));
    // strip
    auto st = stripArea.reduced (12, 7);
    tListen.setBounds (st.removeFromLeft (64)); st.removeFromLeft (10);
    midiLog.setBounds (st.removeFromLeft (330)); st.removeFromLeft (6);
    auto act = st.removeFromLeft (190);
    bAssign.setBounds (act.removeFromLeft (110)); 
    bMove.setBounds (bAssign.getBounds().withWidth (60)); bShare.setBounds (bMove.getBounds().translated (64, 0));
    stats.setBounds (st.removeFromLeft (190));
    message.setBounds (st);
}

void Editor::layoutPadPanel (juce::Rectangle<int> r)
{
    auto row = r.removeFromTop (30);
    padTitle.setBounds (row.removeFromLeft (58));
    tSolo.setBounds (row.removeFromRight (46)); row.removeFromRight (4);
    tMute.setBounds (row.removeFromRight (46)); row.removeFromRight (4);
    bPlay.setBounds (row.removeFromRight (46)); row.removeFromRight (4);
    bColour.setBounds (row.removeFromRight (28)); row.removeFromRight (4);
    padName.setBounds (row);
    r.removeFromTop (2);
    auto knobs = r.removeFromTop (70);
    const int kw = knobs.getWidth() / 4;
    juce::Slider* ks[] = { &kLevel, &kPan, &kTune, &kVel }; juce::Label* ls[] = { &lLevel, &lPan, &lTune, &lVel };
    for (int i = 0; i < 4; ++i) { auto c = knobs.removeFromLeft (kw); ls[i]->setBounds (c.removeFromTop (13)); ks[i]->setBounds (c); }
    r.removeFromTop (12);
    wave.setBounds (r.removeFromTop (88));
    r.removeFromTop (6);
    auto lr = r.removeFromTop (72);
    auto lb = lr.removeFromRight (92);
    auto br = lr.removeFromLeft (24);
    for (auto* b : { &bPrev, &bNext, &bRand }) { b->setBounds (br.removeFromTop (23)); br.removeFromTop (1); }
    lr.removeFromLeft (4);
    layerList.setBounds (lr.withTrimmedRight (6));
    for (auto* b : { &bAddLayer, &bRemoveLayer, &bLocate, &bAccept }) { b->setBounds (lb.removeFromTop (17)); lb.removeFromTop (1); }
    r.removeFromTop (6);
    auto two = [&] (juce::Slider& a, juce::Label& la, juce::Slider& b, juce::Label& lb2)
    {
        auto rr = r.removeFromTop (22);
        auto left = rr.removeFromLeft (rr.getWidth() / 2);
        la.setBounds (left.removeFromLeft (62)); a.setBounds (left.withTrimmedRight (8));
        lb2.setBounds (rr.removeFromLeft (62)); b.setBounds (rr);
        r.removeFromTop (1);
    };
    two (sFadeIn, lFadeIn, sFadeOut, lFadeOut);
    two (sGain, lGain, sLTune, lLTune);
    two (sVelLo, lVelLo, sVelHi, lVelHi);
    r.removeFromTop (9);
    auto envHead = r.removeFromTop (18);
    tReverse.setBounds (envHead.removeFromRight (104));
    lEnv.setBounds (envHead);
    auto env = r.removeFromTop (58);
    const int ew = env.getWidth() / 5;
    juce::Slider* es[] = { &sA, &sH, &sD, &sS, &sR }; juce::Label* el[] = { &lA, &lH, &lD, &lS, &lR };
    for (int i = 0; i < 5; ++i) { auto c = env.removeFromLeft (ew); el[i]->setBounds (c.removeFromTop (12)); es[i]->setBounds (c); }
    r.removeFromTop (10);
    auto grid3 = [&] (juce::ComboBox& a, juce::Label& la, juce::ComboBox& b, juce::Label& lb2, juce::Component& c, juce::Label* lc)
    {
        auto labels = r.removeFromTop (13); auto boxes = r.removeFromTop (23); r.removeFromTop (4);
        const int w = boxes.getWidth() / 3;
        la.setBounds (labels.removeFromLeft (w)); a.setBounds (boxes.removeFromLeft (w).withTrimmedRight (6));
        lb2.setBounds (labels.removeFromLeft (w)); b.setBounds (boxes.removeFromLeft (w).withTrimmedRight (6));
        if (lc != nullptr) lc->setBounds (labels);
        c.setBounds (boxes);
    };
    grid3 (playMode, lPlay, layerMode, lLayerMode, randomMode, &lRandom);
    grid3 (chokeBox, lChoke, polyBox, lPoly, outputBox, &lOutput);
    grid3 (noteBox, lNote, chanBox, lChan, bLearn, nullptr);
}

// ---------------------------------------------------------------------------------------------- state
void Editor::changeListenerCallback (juce::ChangeBroadcaster*) { refreshFromProcessor(); }

void Editor::refreshFromProcessor()
{
    kit = proc.getKit();
    states = proc.getLayerStates();
    refreshing = true;
    kitName.setText (kit.name, juce::dontSendNotification);
    layoutBox.setSelectedId (kit.layout, juce::dontSendNotification);
    pruneSelection();
    qualityBox.setSelectedId (kit.quality == Quality::High ? 1 : (kit.highQualityRender ? 3 : 2), juce::dontSendNotification);
    refreshing = false;
    if (selectedPad >= kit.layout) selectedPad = 0;
    refreshPadControls();
    int missing = 0, changed = 0;
    for (int p = 0; p < kMaxPads; ++p) { const int s = padStatus (p); missing += s == 2 ? 1 : 0; changed += s == 1 ? 1 : 0; }
    const auto rep = proc.getLastReport();
    juce::String m;
    if (! rep.ok) m << "Could not load state: " << rep.fatal << "   ";
    if (proc.isReadOnlyKit()) m << "Kit from a newer version: read-only (use Save As)   ";
    if (missing > 0) m << missing << (missing == 1 ? " pad missing samples" : " pads missing samples") << " (Locate / Find missing)   ";
    if (changed > 0) m << changed << (changed == 1 ? " pad changed on disk" : " pads changed on disk") << " (Accept / Locate)   ";
    if (m.isEmpty() && rep.padErrors.size() > 0) m << rep.padErrors[0];
    message.setText (m.trim(), juce::dontSendNotification);
    bUndo.setEnabled (proc.canUndo()); bRedo.setEnabled (proc.canRedo());
    routing->refresh();   // always: its checks feed the problem badge shown in every view
    if (view == 2) mixer->refresh(); else if (view == 3) presets->refresh();
    // v0.2.1: serious routing / sample problems are visible in every view, not only in Routing › Checks
    const auto cks = routing->checks(); juce::StringArray serious;
    for (auto& c : cks) if (RoutingView::isSerious (c)) serious.add (c);
    problemCount = serious.size();
    bProblems.setButtonText (juce::String::fromUTF8 ("\xe2\x9a\xa0 ") + juce::String (problemCount) + (problemCount == 1 ? " problem" : " problems") + " - show");
    bProblems.setTooltip (serious.joinIntoString ("\n"));
    problemFirst = serious.isEmpty() ? juce::String() : serious[0];
    bProblems.setVisible (problemCount > 0);
    grid.repaint(); repaint();
}

void Editor::showView (int v)
{
    view = juce::jlimit (0, 3, v);
    routing->setVisible (view == 1); mixer->setVisible (view == 2); presets->setVisible (view == 3);
    int i = 0; for (auto* b : { &tabKit, &tabRouting, &tabMixer, &tabPresets }) b->setToggleState (i++ == view, juce::dontSendNotification);
    if (view == 1) { routing->toFront (false); routing->refresh(); }
    else if (view == 2) { mixer->toFront (false); mixer->fx.setTarget (FxPanel::Target::Pad, selectedPad); mixer->refresh(); }
    else if (view == 3) { presets->toFront (false); presets->refresh(); }
}

void Editor::copySelectedPad()
{
    proc.copyPadToClipboard (selectedPad);
    message.setText (kit.pads[(size_t) selectedPad].used ? "Pad " + juce::String (selectedPad + 1) + " copied (paste into any Sampler Dudu instance)" : "Pad is empty", juce::dontSendNotification);
}

bool Editor::pasteToSelectedPad (bool withRouting)
{
    juce::String err;
    const bool ok = proc.pastePadFromClipboard (selectedPad, withRouting, err);
    message.setText (ok ? "Pasted into pad " + juce::String (selectedPad + 1) + " (note, mute/solo and routing kept)" : err, juce::dontSendNotification);
    return ok;
}

// ---------------------------------------------------------------------------------------------- v0.2.4 pad gestures
void Editor::pruneSelection()
{
    for (auto it = multi.begin(); it != multi.end();) it = *it >= kit.layout ? multi.erase (it) : std::next (it);
    if (selectedPad < kit.layout) multi.insert (selectedPad);
    if (multi.empty()) multi.insert (0);
    if (anchorPad >= kit.layout || anchorPad < 0) anchorPad = *multi.begin();
}

void Editor::clickPad (int p, bool ctrl, bool shift)
{
    if (p < 0 || p >= kMaxPads) return;
    noteUserInteraction();
    pruneSelection();
    if (! ctrl && ! shift) { selectPad (p); return; }
    auto keep = multi; const int anchor = anchorPad;
    if (shift)
    {
        keep.clear();
        for (int i = juce::jmin (anchor, p); i <= juce::jmax (anchor, p); ++i) keep.insert (i);
    }
    else if (keep.count (p) && keep.size() > 1)
    {
        keep.erase (p);   // Ctrl+click on a selected pad removes it; the panel moves to another selected pad
        selectPad (*keep.begin()); multi = keep; anchorPad = anchor; grid.repaint(); return;
    }
    else keep.insert (p);
    selectPad (p);
    multi = keep;
    anchorPad = shift ? anchor : p;
    grid.repaint();
}

bool Editor::padMuted (int p) const
{
    // pads with host parameters: the parameter is what plays (and what the grid's mute dot shows)
    if (p < kV1Pads) if (auto* v = proc.params().getRawParameterValue (padParamId (p, "mute"))) return v->load() > 0.5f;
    return kit.pads[(size_t) p].mute;
}

bool Editor::padSoloed (int p) const
{
    if (p < kV1Pads) if (auto* v = proc.params().getRawParameterValue (padParamId (p, "solo"))) return v->load() > 0.5f;
    return kit.pads[(size_t) p].solo;
}

std::vector<int> Editor::selectedPads() const
{
    // only pads visible in the current 16/32/64 view (a range selected in a larger view never reaches hidden pads)
    std::vector<int> v;
    for (int p : multi) if (p < kit.layout || p == selectedPad) v.push_back (p);
    if (! multi.count (selectedPad)) v.push_back (selectedPad);
    std::sort (v.begin(), v.end());
    return v;
}

std::vector<int> Editor::menuTargets (int clickedPad)
{
    pruneSelection();
    if (! isPadInSelection (clickedPad)) selectPad (clickedPad);
    return selectedPads();
}

void Editor::dropPadOnPad (int src, int dst, bool merge)
{
    int added = 0, available = 0;
    proc.copyPadTo (src, dst, merge, &added, &available);
    selectPad (dst);
    const auto a = "pad " + juce::String (src + 1), b = "pad " + juce::String (dst + 1);
    if (available == 0) setMessage ("Pad " + juce::String (src + 1) + " is empty – nothing to copy");
    else if (! merge) setMessage ("Pad " + juce::String (src + 1) + " copied to " + b + " (its note and mute/solo kept)");
    else if (added == 0) setMessage ("Pad " + juce::String (dst + 1) + " already has 16 layers – nothing added");
    else if (added < available) setMessage (juce::String (added) + " of " + juce::String (available) + " layers of " + a + " added to " + b + " (16 layers max)");
    else setMessage (juce::String (added) + (added == 1 ? " layer of " : " layers of ") + a + " added to " + b);
}

void Editor::runPadMenuAction (int a, const std::vector<int>& targets)
{
    if (a <= 0 || targets.empty()) return;
    const auto label = targets.size() == 1 ? "pad " + juce::String (targets[0] + 1) : juce::String ((int) targets.size()) + " pads";
    auto isMuted = [this] (int p) { return padMuted (p); };
    auto isSoloed = [this] (int p) { return padSoloed (p); };
    if (a == MCopy) { copySelectedPad(); return; }
    if (a == MPaste)
    {
        juce::String err;
        const bool ok = proc.pastePadTextToPads (targets, juce::SystemClipboard::getTextFromClipboard(), err);
        setMessage (ok ? "Pasted into " + label + " (note, mute/solo and routing kept)" : err);
        return;
    }
    if (a == MRename) { selectPad (targets[0]); padName.showEditor(); return; }
    if (a == MMute || a == MSolo)
    {
        bool allOn = true;
        for (int p : targets) allOn = allOn && (a == MMute ? isMuted (p) : isSoloed (p));
        proc.editPads (targets, [a, allOn] (Pad& pd, int) { if (a == MMute) pd.mute = ! allOn; else pd.solo = ! allOn; });
        setMessage ((a == MMute ? (allOn ? "Unmuted " : "Muted ") : (allOn ? "Unsoloed " : "Soloed ")) + label);
        return;
    }
    if (a == MSplitVel)
    {
        int n = 0, skipped = 0;
        proc.editPads (targets, [&] (Pad& pd, int)
        {
            if (pd.layers.size() < 2) return;
            if (pd.layerMode != LayerMode::Velocity) { ++skipped; return; }   // round robin / random / probability pads keep their setup
            splitVelocityEvenly (pd.layers); ++n;
        });
        juce::String m = n > 0 ? "Velocity split evenly on " + juce::String (n) + (n == 1 ? " pad" : " pads") : juce::String ("Nothing split");
        if (skipped > 0) m << "; skipped " << skipped << " not in Velocity layer mode (set LAYERS to Velocity first)";
        else if (n == 0) m << " – needs a pad with 2 or more layers";
        setMessage (m);
        return;
    }
    if (a == MClear)
    {
        // R24-1: the pad stays (used, no layers – the state Learn creates), so its note is saved, matched and kept by later drops
        proc.editPads (targets, [] (Pad& pd, int p)
        {
            // GPT-V024-01: a used pad keeps its mapping exactly (including an empty one); only an unused pad gets the default
            const auto notes = pd.notes; const bool wasUsed = pd.used;
            pd = Pad(); pd.used = true; pd.name = "Pad " + juce::String (p + 1);
            pd.notes = (! wasUsed && notes.empty()) ? std::vector<NoteMap> { { juce::jmin (127, 36 + p), 0 } } : notes;
        });
        setMessage ("Cleared " + label + " (notes kept; Undo restores)");
        return;
    }
    if (a >= MColour0 && a < MColour0 + 8)
    {
        const auto c = kPadColours[a - MColour0];
        proc.editPads (targets, [c] (Pad& pd, int) { pd.colour = c; });
        return;
    }
    if (a >= MOutput0 && a <= MOutput0 + kNumAux)
    {
        const int out = a - MOutput0;
        proc.editPads (targets, [out] (Pad& pd, int) { pd.output = out; pd.bus = -1; });
        setMessage (label + " → " + (out == 0 ? juce::String ("Main 1-2") : "Out " + juce::String (out + 1)) + (out > 0 && ! proc.isOutputEnabled (out) ? "  (this output is off in the host: silent)" : ""));
        return;
    }
    if (a >= MBus0 && a < MBus0 + kMaxBuses)
    {
        const int b = a - MBus0;
        proc.editPads (targets, [b] (Pad& pd, int) { pd.bus = b; });
        return;
    }
    if (a >= MChoke0 && a <= MChoke0 + 16)
    {
        const int ch = a - MChoke0;
        proc.editPads (targets, [ch] (Pad& pd, int) { pd.chokeGroup = ch; });
        return;
    }
}

void Editor::showPadMenu (int clickedPad)
{
    const auto targets = menuTargets (clickedPad);
    const bool single = targets.size() == 1;
    bool anyUsed = false, anyMulti = false, allMuted = true, allSoloed = true;
    for (int p : targets)
    {
        const auto& pd = kit.pads[(size_t) p];
        anyUsed = anyUsed || pd.used; anyMulti = anyMulti || pd.layers.size() > 1;
        allMuted = allMuted && padMuted (p); allSoloed = allSoloed && padSoloed (p);
    }
    juce::PopupMenu m, colours, outs, chokes;
    const char* colourNames[] = { "Grey", "Red", "Amber", "Green", "Blue", "Purple", "Teal", "Pink" };
    for (int i = 0; i < 8; ++i)
    {
        juce::PopupMenu::Item it (colourNames[i]); it.itemID = MColour0 + i; it.colour = juce::Colour (kPadColours[i]);
        colours.addItem (it);
    }
    outs.addItem (MOutput0, "Main 1-2");
    for (int i = 1; i <= kNumAux; ++i) outs.addItem (MOutput0 + i, "Out " + juce::String (i + 1) + (proc.isOutputEnabled (i) ? "" : "  - off"));
    bool anyBus = false;
    for (int b = 0; b < kMaxBuses; ++b)
        if (kit.buses[(size_t) b].used)
        {
            if (! anyBus) { outs.addSeparator(); anyBus = true; }
            outs.addItem (MBus0 + b, "Bus: " + (kit.buses[(size_t) b].name.isNotEmpty() ? kit.buses[(size_t) b].name : "Bus " + juce::String (b + 1)));
        }
    chokes.addItem (MChoke0, "None");
    for (int i = 1; i <= 16; ++i) chokes.addItem (MChoke0 + i, "Group " + juce::String (i));
    const auto title = single ? "Pad " + juce::String (targets[0] + 1) : juce::String ((int) targets.size()) + " pads selected";
    m.addSectionHeader (title);
    m.addItem (MCopy, "Copy pad", single && kit.pads[(size_t) targets[0]].used);
    m.addItem (MPaste, single ? "Paste pad" : "Paste pad into all");
    m.addItem (MRename, "Rename...", single && kit.pads[(size_t) targets[0]].used);
    m.addSeparator();
    m.addSubMenu ("Colour", colours);
    m.addItem (MMute, "Mute", true, allMuted);
    m.addItem (MSolo, "Solo", true, allSoloed);
    m.addSubMenu ("Output", outs);
    m.addSubMenu ("Choke group", chokes);
    m.addItem (MSplitVel, "Split velocity evenly", anyMulti);
    m.addSeparator();
    m.addItem (MClear, single ? "Clear pad" : "Clear pads", anyUsed);
    juce::Component::SafePointer<Editor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&grid).withMousePosition(),
                     [safe, targets] (int r) { if (safe != nullptr) safe->runPadMenuAction (r, targets); });
}

void Editor::attachPadParams()
{
    levelAtt.reset(); panAtt.reset(); tuneAtt.reset(); muteAtt.reset(); soloAtt.reset();
    if (selectedPad >= kV1Pads) return;
    levelAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params(), padParamId (selectedPad, "level"), kLevel);
    panAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params(), padParamId (selectedPad, "pan"), kPan);
    tuneAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params(), padParamId (selectedPad, "tune"), kTune);
    muteAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.params(), padParamId (selectedPad, "mute"), tMute);
    soloAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.params(), padParamId (selectedPad, "solo"), tSolo);
}

void Editor::refreshPadControls()
{
    refreshing = true;
    const auto& p = kit.pads[(size_t) selectedPad];
    padTitle.setText ("PAD " + juce::String (selectedPad + 1), juce::dontSendNotification);
    padName.setText (p.used ? p.name : "(empty)", juce::dontSendNotification);
    bColour.setColour (juce::TextButton::buttonColourId, juce::Colour (p.colour));
    kVel.setValue (p.velSens, juce::dontSendNotification);
    if (selectedLayer >= (int) p.layers.size()) selectedLayer = juce::jmax (0, (int) p.layers.size() - 1);
    layerList.updateContent();
    layerList.selectRow (selectedLayer, true, true);
    layerList.repaint();
    const bool hasLayer = selectedLayer < (int) p.layers.size();
    if (hasLayer)
    {
        const auto& l = p.layers[(size_t) selectedLayer];
        sFadeIn.setValue (l.fadeInMs, juce::dontSendNotification); sFadeOut.setValue (l.fadeOutMs, juce::dontSendNotification);
        sGain.setValue (l.gainDb, juce::dontSendNotification); sLTune.setValue (l.tuneSemis, juce::dontSendNotification);
        sVelLo.setValue (l.velLo, juce::dontSendNotification); sVelHi.setValue (l.velHi, juce::dontSendNotification);
        tReverse.setToggleState (l.reverse, juce::dontSendNotification);
    }
    for (juce::Component* c : { (juce::Component*) &sFadeIn, (juce::Component*) &sFadeOut, (juce::Component*) &sGain, (juce::Component*) &sLTune,
                                (juce::Component*) &sVelLo, (juce::Component*) &sVelHi, (juce::Component*) &tReverse, (juce::Component*) &bRemoveLayer })
        c->setEnabled (hasLayer);
    LayerState st;
    if ((size_t) selectedPad < states.size() && (size_t) selectedLayer < states[(size_t) selectedPad].size()) st = states[(size_t) selectedPad][(size_t) selectedLayer];
    for (auto* b : { &bPrev, &bNext, &bRand }) b->setEnabled (hasLayer);
    bLocate.setEnabled (hasLayer); bAccept.setEnabled (hasLayer && st.status == SampleStatus::Changed);
    sA.setValue (p.env.attackMs, juce::dontSendNotification); sH.setValue (p.env.holdMs, juce::dontSendNotification);
    sD.setValue (p.env.decayMs, juce::dontSendNotification); sS.setValue (p.env.sustain, juce::dontSendNotification); sR.setValue (p.env.releaseMs, juce::dontSendNotification);
    playMode.setSelectedId (p.playMode == PlayMode::Gate ? 2 : 1, juce::dontSendNotification);
    layerMode.setSelectedId ((int) p.layerMode + 1, juce::dontSendNotification);
    randomMode.setSelectedId ((int) p.randomMode + 1, juce::dontSendNotification);
    randomMode.setEnabled (p.layerMode == LayerMode::Random);
    chokeBox.setSelectedId (p.chokeGroup + 1, juce::dontSendNotification);
    polyBox.setSelectedId (p.polyLimit, juce::dontSendNotification);
    outputBox.clear (juce::dontSendNotification);
    outputBox.addItem ("Main 1-2", 1);
    for (int i = 1; i <= kNumAux; ++i) outputBox.addItem ("Out " + juce::String (i + 1) + "  (" + juce::String (2 * i + 1) + "-" + juce::String (2 * i + 2) + ")" + (proc.isOutputEnabled (i) ? "" : "  - off"), i + 1);
    bool anyBus = false;
    for (int b = 0; b < kMaxBuses; ++b)
        if (kit.buses[(size_t) b].used)
        {
            if (! anyBus) { outputBox.addSeparator(); anyBus = true; }
            outputBox.addItem ("Bus: " + (kit.buses[(size_t) b].name.isNotEmpty() ? kit.buses[(size_t) b].name : "Bus " + juce::String (b + 1)), 101 + b);
        }
    outputBox.setSelectedId (p.bus >= 0 && kit.buses[(size_t) p.bus].used ? 101 + p.bus : p.output + 1, juce::dontSendNotification);
    noteBox.setSelectedId (p.notes.empty() ? 0 : p.notes[0].note + 1, juce::dontSendNotification);
    chanBox.setSelectedId (p.notes.empty() ? 1 : p.notes[0].channel + 1, juce::dontSendNotification);
    wave.setData (hasLayer ? proc.getLayerData (selectedPad, selectedLayer) : nullptr);
    wave.repaint();
    refreshing = false;
    repaint();
}

void Editor::selectPad (int p)
{
    if (p < 0 || p >= kMaxPads) return;
    const bool changed = p != selectedPad;
    selectedPad = p;
    multi = { p }; anchorPad = p;
    if (changed) { selectedLayer = 0; attachPadParams(); }
    else if (levelAtt == nullptr) attachPadParams();
    refreshPadControls();
    grid.repaint();
}

void Editor::selectLayer (int l) { if (l == selectedLayer) return; selectedLayer = l; refreshPadControls(); }

void Editor::edit (const std::function<void (Pad&)>& f)
{
    noteUserInteraction();
    const int p = selectedPad;
    auto apply = [p, f] (Kit& k) { auto& pd = k.pads[(size_t) p]; if (! pd.used) { pd.used = true; if (pd.notes.empty()) pd.notes.push_back ({ juce::jmin (127, 36 + p), 0 }); } f (pd); };
    apply (kit);
    proc.editKit (apply);
    grid.repaint();
}

void Editor::editLayer (const std::function<void (Layer&)>& f)
{
    const int l = selectedLayer;
    edit ([l, f] (Pad& p) { if (l < (int) p.layers.size()) f (p.layers[(size_t) l]); });
    wave.repaint();
}

int Editor::padStatus (int pad) const
{
    if ((size_t) pad >= states.size() || ! kit.pads[(size_t) pad].used) return 0;
    int s = 0;
    for (auto& st : states[(size_t) pad])
    {
        if (st.status == SampleStatus::Ok) { if (st.unverified || st.identityPending) s = juce::jmax (s, 1); continue; }
        s = juce::jmax (s, st.status == SampleStatus::Changed ? 1 : 2);
    }
    return s;
}

void Editor::addLayerFromChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Add layer", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc)
    {
        juce::StringArray f; for (auto& r : fc.getResults()) f.add (r.getFullPathName());
        addLayerFiles (f);
    });
}

void Editor::addLayerFiles (const juce::StringArray& f)
{
    if (f.isEmpty()) return;
    const auto summary = proc.assignFiles (f, selectedPad, true);   // v0.2.5: report split / capacity exactly like a Shift+drop
    if (summary.isNotEmpty()) setMessage (summary);
}

void Editor::showLoadDialog()
{
    chooser = std::make_unique<juce::FileChooser> ("Load kit", proc.getKitFile().existsAsFile() ? proc.getKitFile().getParentDirectory() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.dudukit");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        if (! fc.getResult().existsAsFile()) return;
        juce::String err;
        if (! proc.loadKit (fc.getResult(), err)) message.setText ("Load failed: " + err, juce::dontSendNotification);
        selectPad (0);
    });
}

void Editor::showSaveDialog (bool saveAs)
{
    const auto current = proc.getKitFile();
    if (! saveAs && current != juce::File() && ! proc.isReadOnlyKit())
    {
        juce::String err;
        message.setText (proc.saveKit (current, err) ? "Saved " + current.getFileName() : "Save failed: " + err, juce::dontSendNotification);
        return;
    }
    chooser = std::make_unique<juce::FileChooser> ("Save kit", current != juce::File() ? current : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (kit.name + ".dudukit"), "*.dudukit");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& fc)
    {
        if (fc.getResult() == juce::File()) return;
        juce::String err; const auto f = fc.getResult().withFileExtension ("dudukit");
        message.setText (proc.saveKit (f, err) ? "Saved " + f.getFileName() : "Save failed: " + err, juce::dontSendNotification);
    });
}

void Editor::onMidiEvent (const ListenEvent& e)
{
    if (! e.isOn) return;
    // pads mapped to this note/channel
    juce::Array<int> pads;
    for (int p = 0; p < kMaxPads; ++p)
        if (kit.pads[(size_t) p].used)
            for (auto& nm : kit.pads[(size_t) p].notes)
                if (nm.note == e.note && (nm.channel == 0 || nm.channel == e.channel)) { pads.add (p); break; }
    juce::String entry = juce::String (e.note) + " " + noteName (e.note) + " ch" + juce::String (e.channel) + " v" + juce::String (e.velocity);
    if (pads.size() > 1) entry << " x" << pads.size();
    if (pads.isEmpty()) entry << " (unmapped)";
    recentNotes.insert (0, entry);
    if (recentNotes.size() > 5) recentNotes.removeRange (5, 100);
    midiLog.setText ("MIDI  " + recentNotes.joinIntoString ("   "), juce::dontSendNotification);
    if (learnPad >= 0)
    {
        const int other = pads.isEmpty() ? -1 : (pads[0] == learnPad && pads.size() > 1 ? pads[1] : pads[0]);
        if (other >= 0 && other != learnPad)
        {   // T-M06: the note is already used by another pad – ask Move or Share
            conflictNote = e.note; conflictCh = e.channel;
            message.setText (noteName (e.note) + " is used by pad " + juce::String (other + 1) + ": Move it to pad " + juce::String (learnPad + 1) + " or Share?", juce::dontSendNotification);
            bMove.setVisible (true); bShare.setVisible (true); bAssign.setVisible (false);
            return;
        }
        conflictNote = e.note; conflictCh = e.channel;
        resolveLearnConflict (false);
        return;
    }
    lastUnmapped = pads.isEmpty() ? e.note : -1; lastUnmappedCh = e.channel;
    bAssign.setVisible (pads.isEmpty()); bMove.setVisible (false); bShare.setVisible (false);
    if (pads.isEmpty()) bAssign.setButtonText ("Assign to pad " + juce::String (selectedPad + 1));
    // T-M01/M02/M04: Listen follows the lowest mapped pad unless the user is working on the panel (pinning, 1 s)
    const bool pinned = juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()
                        || juce::Time::getMillisecondCounterHiRes() - lastInteractionMs < 1000.0
                        || padName.isBeingEdited() || kitName.isBeingEdited();
    if (tListen.getToggleState() && ! pads.isEmpty() && ! pinned && pads[0] != selectedPad) selectPad (pads[0]);
}

void Editor::startLearn (bool on)
{
    learnPad = on ? selectedPad : -1;
    learnArmedMs = juce::Time::getMillisecondCounterHiRes();
    conflictNote = -1; bMove.setVisible (false); bShare.setVisible (false);
    bLearn.setToggleState (on, juce::dontSendNotification);
    message.setText (on ? "Learn: play a note for pad " + juce::String (learnPad + 1) + " (then the next pad; click Learn to stop)" : "", juce::dontSendNotification);
}

void Editor::resolveLearnConflict (bool move)
{
    if (learnPad < 0 || conflictNote < 0) return;
    const int note = conflictNote, ch = conflictCh, lp = learnPad;
    auto apply = [note, ch, lp, move] (Kit& k)
    {
        if (move)
            for (int p = 0; p < kMaxPads; ++p)
                if (p != lp) { auto& ns = k.pads[(size_t) p].notes; ns.erase (std::remove_if (ns.begin(), ns.end(), [&] (const NoteMap& m) { return m.note == note; }), ns.end()); }
        auto& pd = k.pads[(size_t) lp];
        if (! pd.used) pd.used = true;
        pd.notes = { { note, ch } };
    };
    apply (kit);
    proc.editKit (apply);
    conflictNote = -1; bMove.setVisible (false); bShare.setVisible (false);
    // the Learn sequence advances to the next pad and stays armed (T-M06)
    const int next = (lp + 1) % kit.layout;
    selectPad (next);
    learnPad = next; learnArmedMs = juce::Time::getMillisecondCounterHiRes();
    message.setText ("Pad " + juce::String (lp + 1) + " plays " + noteName (note) + " ch" + juce::String (ch) + ".  Learn: next pad " + juce::String (next + 1), juce::dontSendNotification);
    grid.repaint();
}

void Editor::assignLastNoteToSelected()
{
    if (lastUnmapped < 0) return;
    const int note = lastUnmapped, ch = lastUnmappedCh, p = selectedPad;
    auto apply = [note, ch, p] (Kit& k) { auto& pd = k.pads[(size_t) p]; if (! pd.used) pd.used = true; pd.notes = { { note, ch } }; };
    apply (kit); proc.editKit (apply);
    lastUnmapped = -1; bAssign.setVisible (false);
    message.setText ("Pad " + juce::String (p + 1) + " plays " + noteName (note), juce::dontSendNotification);
    refreshPadControls(); grid.repaint();
}

bool Editor::padExceedsValidatedRatio (int pad) const
{
    if (pad < 0 || pad >= kMaxPads) return false;
    const auto& p = kit.pads[(size_t) pad];
    const double host = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    double tune = 0;
    if (pad < kV1Pads) if (auto* t = proc.params().getRawParameterValue (padParamId (pad, "tune"))) tune = t->load();
    for (size_t li = 0; li < p.layers.size(); ++li)
        if (auto d = proc.getLayerData (pad, (int) li))
            if (d->rate / host * std::pow (2.0, (p.layers[li].tuneSemis + p.tuneCents / 100.0 + tune) / 12.0) > sd::kValidatedMaxRatio) return true;
    return false;
}

void Editor::timerCallback()
{
    const double tStart = juce::Time::getMillisecondCounterHiRes();
    struct Done { Processor& p; double t0; ~Done() { p.editorTimerCost.add ((juce::Time::getMillisecondCounterHiRes() - t0) * 1000.0); } } done { proc, tStart };   // GPT-M1-11
    bool any = false;
    for (int i = 0; i < kit.layout; ++i)
    {
        const auto a = proc.engine().padActivity (i);
        if (a != lastActivity[(size_t) i]) { lastActivity[(size_t) i] = a; grid.flash[(size_t) i] = 1.0f; any = true; }
        else if (grid.flash[(size_t) i] > 0) { grid.flash[(size_t) i] = juce::jmax (0.0f, grid.flash[(size_t) i] - 0.08f); any = true; }
    }
    if (any && view == 0) grid.repaint();
    if (view == 1) routing->tick(); else if (view == 2) mixer->tick();
    ListenEvent ev[64];
    const int n = proc.engine().readListen (ev, 64);
    for (int i = 0; i < n; ++i) onMidiEvent (ev[i]);
    if (learnPad >= 0 && juce::Time::getMillisecondCounterHiRes() - learnArmedMs > 10000.0) startLearn (false);   // T-M06 timeout
    if (++tick % 10 == 0)
    {
        const auto& cs = proc.callbackStats();
        stats.setText (juce::String (proc.engine().activeVoices()) + " voices   " + (proc.isLoading() ? "loading...  " : juce::String())
                       + "p99 " + juce::String (cs.percentile (99), 0) + " %  miss " + juce::String ((juce::int64) cs.deadlineMisses.load()), juce::dontSendNotification);
    }
}
} // namespace sdp
