#include "Views.h"
#include "Editor.h"
#include "sd/Dsp.h"

namespace sdp
{
using namespace sd;

namespace
{
const juce::uint32 kBusPalette[] = { 0xff5d8fd6, 0xffe4572e, 0xff3fd0c9, 0xfff2b134, 0xff9b6bd6, 0xff6cc04a, 0xffe05fa0, 0xff8a91a3 };

void small (juce::Graphics& g, float size = 11.0f, bool bold = false) { g.setFont (juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain))); }

void meterBar (juce::Graphics& g, juce::Rectangle<float> r, float peak)
{
    g.setColour (Theme::bg()); g.fillRoundedRectangle (r, 2.0f);
    const float db = juce::Decibels::gainToDecibels (peak, -60.0f);
    const float f = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
    auto fill = r.withTrimmedTop (r.getHeight() * (1.0f - f));
    g.setColour (db > -0.1f ? Theme::bad() : db > -6.0f ? Theme::warn() : Theme::accent2());
    g.fillRoundedRectangle (fill, 2.0f);
}

float decay (float shown, float peak) { return std::max (peak, shown * 0.82f); }
} // namespace

// ================================================================================================= routing
RoutingView::RoutingView (Editor& e) : ed (e)
{
    setOpaque (true);
    for (auto* b : { &bCables, &bMatrix, &bAddBus, &bSelAll, &bSelNone, &bChecks }) addAndMakeVisible (*b);
    bCables.setClickingTogglesState (false); bMatrix.setClickingTogglesState (false);
    bCables.onClick = [this] { matrix = false; repaint(); resized(); };
    bMatrix.onClick = [this] { matrix = true; repaint(); resized(); };
    bAddBus.onClick = [this] { addBus(); };
    bSelAll.onClick = [this] { selection.clear(); for (int p : pads) selection.insert (p); repaint(); };
    bSelNone.onClick = [this] { selection.clear(); repaint(); };
    bChecks.onClick = [this] { showChecksMenu(); };
    addAndMakeVisible (status);
    status.setColour (juce::Label::textColourId, Theme::dim());
    status.setFont (juce::Font (juce::FontOptions (11.0f)));
}

bool RoutingView::isSerious (const juce::String& c) { return ! (c.contains ("is shared by") || c.contains ("has no pads")); }

void RoutingView::showChecksMenu()
{
    {
        const auto c = checks();
        juce::PopupMenu m;
        m.addSectionHeader (c.isEmpty() ? "No problems found" : juce::String (c.size()) + " check" + (c.size() == 1 ? "" : "s") + " (nothing is changed from here)");
        for (auto& line : c) m.addItem (line, false, false, nullptr);
        m.addSeparator();
        m.addItem ("DAW routing: unknown - verify in REAPER with the companion script", false, false, nullptr);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bChecks));
    }
}

juce::String RoutingView::outputName (int o) { return o == 0 ? juce::String ("Main 1-2") : "Out " + juce::String (o + 1) + " (" + juce::String (2 * o + 1) + "-" + juce::String (2 * o + 2) + ")"; }

std::vector<int> RoutingView::busesShown() const { std::vector<int> v; for (int b = 0; b < kMaxBuses; ++b) if (ed.kit.buses[(size_t) b].used) v.push_back (b); return v; }

void RoutingView::refresh()
{
    pads.clear();
    // pads with sound, or with routing someone set: empty default pads would only add noise
    for (int p = 0; p < kV1Pads; ++p)
    {
        const auto& pd = ed.kit.pads[(size_t) p];
        if (pd.used && (! pd.layers.empty() || pd.bus >= 0 || pd.output != 0)) pads.push_back (p);
    }
    for (auto it = selection.begin(); it != selection.end();) it = ed.kit.pads[(size_t) *it].used ? std::next (it) : selection.erase (it);
    const auto w = warnings();
    status.setText ("Output in use = the plugin feeds it.   DAW routing: unknown - verify in REAPER with the companion script."
                    + (w.isEmpty() ? juce::String() : "   " + juce::String (w.size()) + " warning" + (w.size() == 1 ? "" : "s") + ": " + w[0]),
                    juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, w.isEmpty() ? Theme::dim() : Theme::warn());
    const int nc = checks().size();
    bChecks.setButtonText (nc == 0 ? juce::String ("Checks") : "Checks (" + juce::String (nc) + ")");
    bChecks.setColour (juce::TextButton::textColourOffId, nc == 0 ? Theme::text() : Theme::warn());
    repaint();
}

juce::StringArray RoutingView::warnings() const
{
    juce::StringArray w;
    auto padsTo = [this] (int o) { int n = 0; for (int p : pads) { const auto& pd = ed.kit.pads[(size_t) p]; if (pd.bus < 0 && pd.output == o) ++n; } return n; };
    for (int o = 0; o < kNumOutputs; ++o)
    {
        int n = padsTo (o);
        for (int b : busesShown()) if (ed.kit.buses[(size_t) b].output == o) ++n;
        if (n > 0 && ! ed.proc.isOutputEnabled (o)) w.add (outputName (o) + " is OFF in the host: " + juce::String (n) + " source(s) silent");
    }
    for (int p : pads) { const auto& pd = ed.kit.pads[(size_t) p]; if (pd.bus >= 0 && ! ed.kit.buses[(size_t) pd.bus].used) w.add ("pad " + juce::String (p + 1) + " routed to an unused bus"); }
    return w;
}

juce::StringArray RoutingView::checks() const
{
    auto c = warnings();
    const auto& k = ed.kit;
    for (int b = 0; b < kMaxBuses; ++b)
    {
        const auto& bu = k.buses[(size_t) b];
        if (! bu.used) continue;
        int n = 0; for (int p = 0; p < kV1Pads; ++p) if (k.pads[(size_t) p].used && k.pads[(size_t) p].bus == b) ++n;
        const auto name = bu.name.isNotEmpty() ? bu.name : "Bus " + juce::String (b + 1);
        if (n == 0) c.add ("bus " + name + " has no pads");
        else if (bu.mute) c.add ("bus " + name + " is muted: " + juce::String (n) + " pad(s) silent");
    }
    for (int o = 1; o < kNumOutputs; ++o)   // T-R04: shared auxes (information - sharing is allowed)
    {
        juce::StringArray src;
        for (int p = 0; p < kV1Pads; ++p) { const auto& pd = k.pads[(size_t) p]; if (pd.used && ! pd.layers.empty() && (pd.bus < 0 || ! k.buses[(size_t) pd.bus].used) && pd.output == o) src.add ("pad " + juce::String (p + 1)); }
        for (int b = 0; b < kMaxBuses; ++b) if (k.buses[(size_t) b].used && k.buses[(size_t) b].output == o) src.add (k.buses[(size_t) b].name.isNotEmpty() ? k.buses[(size_t) b].name : "Bus " + juce::String (b + 1));
        if (src.size() > 1) c.add (outputName (o) + " is shared by " + juce::String (src.size()) + " sources (" + src.joinIntoString (", ") + ") - one track in the DAW");
    }
    const auto states = ed.proc.getLayerStates();
    int missing = 0, changed = 0, damagedPlaying = 0, damagedSilent = 0;
    for (int p = 0; p < kV1Pads; ++p)
    {
        const auto& pd = k.pads[(size_t) p];
        if (! pd.used || pd.layers.empty()) continue;
        if (pd.notes.empty()) c.add ("pad " + juce::String (p + 1) + " " + pd.name + " has samples but no MIDI note");
        if (ed.padExceedsValidatedRatio (p)) c.add ("pad " + juce::String (p + 1) + " " + pd.name + ": pitch above the validated SRC range (SRC>4) - may alias");
        if ((size_t) p < states.size())
            for (auto& st : states[(size_t) p])
            {
                if (st.archiveDamaged) { ++(st.status == SampleStatus::Ok ? damagedPlaying : damagedSilent); continue; }
                if (st.status == SampleStatus::Missing) ++missing;
                else if (st.status != SampleStatus::Ok) ++changed;
            }
    }
    if (missing > 0) c.add (juce::String (missing) + " layer(s) with missing samples (Find missing)");
    if (changed > 0) c.add (juce::String (changed) + " layer(s) changed on disk or unreadable (Accept audio / Locate)");
    // GPT-V022-05: unresolved archive damage is a serious problem (in the badge), worded by what is actually heard
    if (damagedPlaying > 0) c.add (juce::String (damagedPlaying) + " layer(s) damaged inside the portable kit - playing an earlier verified copy (re-save the kit to repair it)");
    if (damagedSilent > 0) c.add (juce::String (damagedSilent) + " layer(s) damaged inside the portable kit - silent (no verified copy left)");
    return c;
}

void RoutingView::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    auto top = r.removeFromTop (26);
    bCables.setBounds (top.removeFromLeft (70)); top.removeFromLeft (4);
    bMatrix.setBounds (top.removeFromLeft (70)); top.removeFromLeft (12);
    bAddBus.setBounds (top.removeFromLeft (60)); top.removeFromLeft (12);
    bSelAll.setBounds (top.removeFromLeft (80)); top.removeFromLeft (4);
    bSelNone.setBounds (top.removeFromLeft (110)); top.removeFromLeft (4);
    bChecks.setBounds (top.removeFromLeft (70)); top.removeFromLeft (12);
    status.setBounds (top);
    r.removeFromTop (24);   // room for the column captions
    matrixArea = r;
    padCol = r.removeFromLeft (300);
    outCol = r.removeFromRight (220);
    busCol = r.withSizeKeepingCentre (220, r.getHeight());
}

juce::Rectangle<int> RoutingView::padRow (int i) const
{
    const int n = (int) pads.size(), cols = n > 32 ? 2 : 1, perCol = (n + cols - 1) / std::max (1, cols);
    const int h = juce::jlimit (12, 26, padCol.getHeight() / std::max (1, perCol));
    const int cw = padCol.getWidth() / cols;
    return { padCol.getX() + (i / std::max (1, perCol)) * cw, padCol.getY() + (i % std::max (1, perCol)) * h, cw - 6, h - 2 };
}
juce::Rectangle<int> RoutingView::busRow (int b) const
{
    const auto shown = busesShown();
    const auto it = std::find (shown.begin(), shown.end(), b);
    if (it == shown.end()) return {};
    const int i = (int) (it - shown.begin()), h = juce::jmin (64, busCol.getHeight() / juce::jmax (1, (int) shown.size()));
    return { busCol.getX(), busCol.getY() + i * h, busCol.getWidth(), h - 8 };
}
juce::Rectangle<int> RoutingView::outRow (int o) const
{
    const int h = outCol.getHeight() / kNumOutputs;
    return { outCol.getX(), outCol.getY() + o * h, outCol.getWidth(), h - 3 };
}
int RoutingView::padHit (juce::Point<int> p) const { for (int i = 0; i < (int) pads.size(); ++i) if (padRow (i).contains (p)) return pads[(size_t) i]; return -1; }
int RoutingView::busHit (juce::Point<int> p) const { for (int b : busesShown()) if (busRow (b).contains (p)) return b; return -1; }
int RoutingView::outHit (juce::Point<int> p) const { for (int o = 0; o < kNumOutputs; ++o) if (outRow (o).contains (p)) return o; return -1; }

std::vector<std::pair<int, int>> RoutingView::matrixColumns() const
{
    std::vector<std::pair<int, int>> c;
    for (int b : busesShown()) c.push_back ({ b, -1 });
    for (int o = 0; o < kNumOutputs; ++o) c.push_back ({ -1, o });
    return c;
}

void RoutingView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg());
    if (matrix) paintMatrix (g); else paintCables (g);
}

void RoutingView::paintCables (juce::Graphics& g)
{
    auto pIndex = [this] (int pad) { for (int i = 0; i < (int) pads.size(); ++i) if (pads[(size_t) i] == pad) return i; return -1; };
    // cables first (under the boxes)
    for (int p : pads)
    {
        const auto& pd = ed.kit.pads[(size_t) p];
        const auto src = padRow (pIndex (p)).toFloat();
        juce::Rectangle<float> dst; bool silent = false;
        if (pd.bus >= 0 && ed.kit.buses[(size_t) pd.bus].used) dst = busRow (pd.bus).toFloat();
        else { dst = outRow (pd.output).toFloat(); silent = ! ed.proc.isOutputEnabled (pd.output); }
        if (dst.isEmpty()) continue;
        const juce::Point<float> a (src.getRight(), src.getCentreY()), b (dst.getX(), dst.getCentreY());
        juce::Path path; path.startNewSubPath (a); path.cubicTo (a.x + 80, a.y, b.x - 80, b.y, b.x, b.y);
        const bool sel = selection.count (p) > 0;
        g.setColour ((silent ? Theme::bad() : juce::Colour (pd.colour)).withAlpha (sel ? 0.95f : 0.55f));
        if (silent) { juce::Path d; const float dash[] = { 5.0f, 4.0f }; juce::PathStrokeType (sel ? 2.4f : 1.4f).createDashedStroke (d, path, dash, 2); g.fillPath (d); }
        else g.strokePath (path, juce::PathStrokeType (sel ? 2.4f : 1.4f));
    }
    for (int b : busesShown())
    {
        const auto& bu = ed.kit.buses[(size_t) b];
        const auto src = busRow (b).toFloat(), dst = outRow (bu.output).toFloat();
        const juce::Point<float> a (src.getRight(), src.getCentreY()), c (dst.getX(), dst.getCentreY());
        juce::Path path; path.startNewSubPath (a); path.cubicTo (a.x + 60, a.y, c.x - 60, c.y, c.x, c.y);
        g.setColour ((ed.proc.isOutputEnabled (bu.output) ? juce::Colour (bu.colour) : Theme::bad()).withAlpha (0.85f));
        g.strokePath (path, juce::PathStrokeType (3.0f));
    }
    if (dragFromPad >= 0 || dragFromBus >= 0)
    {
        const auto src = dragFromPad >= 0 ? padRow (pIndex (dragFromPad)).toFloat() : busRow (dragFromBus).toFloat();
        g.setColour (Theme::accent()); g.drawLine ({ { src.getRight(), src.getCentreY() }, dragPos.toFloat() }, 2.0f);
    }
    // pads
    small (g, 10.0f, true); g.setColour (Theme::dim());
    g.drawText ("PADS  (click, shift/ctrl-click to select; drag to a bus or output)", padCol.getX(), padCol.getY() - 14, padCol.getWidth() + 200, 12, juce::Justification::left);
    for (int i = 0; i < (int) pads.size(); ++i)
    {
        const int p = pads[(size_t) i]; const auto& pd = ed.kit.pads[(size_t) p];
        const auto r = padRow (i).toFloat();
        const bool sel = selection.count (p) > 0;
        g.setColour (sel ? Theme::panel2().brighter (0.15f) : Theme::panel()); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (juce::Colour (pd.colour)); g.fillRoundedRectangle (r.withWidth (5.0f), 2.0f);
        if (sel) { g.setColour (Theme::accent()); g.drawRoundedRectangle (r, 4.0f, 1.2f); }
        g.setColour (Theme::text()); small (g, juce::jlimit (9.0f, 12.0f, r.getHeight() * 0.55f));
        g.drawText (juce::String (p + 1) + "  " + pd.name, r.withTrimmedLeft (10).withTrimmedRight (70), juce::Justification::centredLeft, true);
        g.setColour (Theme::dim());
        const juce::String dest = pd.bus >= 0 ? (ed.kit.buses[(size_t) pd.bus].name.isNotEmpty() ? ed.kit.buses[(size_t) pd.bus].name : "Bus " + juce::String (pd.bus + 1)) : (pd.output == 0 ? juce::String ("Main") : "Out " + juce::String (pd.output + 1));
        g.drawText (dest, r.withTrimmedRight (8), juce::Justification::centredRight, true);
    }
    // buses
    g.setColour (Theme::dim()); small (g, 10.0f, true);
    g.drawText ("BUSES  (double-click to rename, right-click for colour/output/remove)", busCol.getX() - 40, busCol.getY() - 14, busCol.getWidth() + 120, 12, juce::Justification::left);
    if (busesShown().empty()) { g.setColour (Theme::dim()); small (g, 12.0f); g.drawText ("No buses: pads go straight to outputs. \"+ Bus\" adds one.", busCol.expanded (40, 0), juce::Justification::centred); }
    for (int b : busesShown())
    {
        const auto& bu = ed.kit.buses[(size_t) b];
        const auto r = busRow (b).toFloat();
        g.setColour (Theme::panel()); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colour (bu.colour)); g.drawRoundedRectangle (r, 6.0f, 2.0f);
        int n = 0; for (int p : pads) n += ed.kit.pads[(size_t) p].bus == b ? 1 : 0;
        g.setColour (Theme::text()); small (g, 13.0f, true);
        g.drawText (bu.name.isNotEmpty() ? bu.name : "Bus " + juce::String (b + 1), r.reduced (12, 4).removeFromTop (r.getHeight() * 0.55f), juce::Justification::centredLeft);
        g.setColour (Theme::dim()); small (g, 10.0f);
        g.drawText (juce::String (n) + " pad" + (n == 1 ? "" : "s") + "  ·  " + juce::String (bu.fx.size()) + " fx  ·  " + juce::String (bu.levelDb, 1) + " dB" + (bu.mute ? "  ·  MUTE" : "") + (bu.solo ? "  ·  SOLO" : ""),
                    r.reduced (12, 4).removeFromBottom (r.getHeight() * 0.4f), juce::Justification::centredLeft);
        meterBar (g, { r.getRight() - 10.0f, r.getY() + 6.0f, 4.0f, r.getHeight() - 12.0f }, busMeter[(size_t) b]);
    }
    // outputs
    g.setColour (Theme::dim()); small (g, 10.0f, true);
    g.drawText ("OUTPUTS", outCol.getX(), outCol.getY() - 14, outCol.getWidth(), 12, juce::Justification::left);
    for (int o = 0; o < kNumOutputs; ++o)
    {
        const auto r = outRow (o).toFloat();
        int n = 0; for (int p : pads) { const auto& pd = ed.kit.pads[(size_t) p]; if ((pd.bus < 0 || ! ed.kit.buses[(size_t) pd.bus].used) && pd.output == o) ++n; }
        for (int b : busesShown()) if (ed.kit.buses[(size_t) b].output == o) ++n;
        const bool on = ed.proc.isOutputEnabled (o);
        g.setColour (n > 0 ? Theme::panel2() : Theme::panel()); g.fillRoundedRectangle (r, 3.0f);
        if (n > 0 && ! on) { g.setColour (Theme::bad()); g.drawRoundedRectangle (r, 3.0f, 1.5f); }
        g.setColour (n > 0 ? Theme::text() : Theme::dim()); small (g, juce::jlimit (9.0f, 12.0f, r.getHeight() * 0.5f));
        g.drawText (outputName (o), r.withTrimmedLeft (8), juce::Justification::centredLeft);
        g.setColour (! on ? (n > 0 ? Theme::bad() : Theme::dim()) : Theme::accent2());
        g.drawText (! on ? (n > 0 ? "OFF (silent)" : "off in host") : (n > 0 ? "in use" : ""), r.withTrimmedRight (16), juce::Justification::centredRight);
        meterBar (g, { r.getRight() - 9.0f, r.getY() + 2.0f, 4.0f, r.getHeight() - 4.0f }, outMeter[(size_t) o]);
    }
}

void RoutingView::paintMatrix (juce::Graphics& g)
{
    const auto cols = matrixColumns();
    const int nameW = 180, rowH = juce::jlimit (10, 22, (matrixArea.getHeight() - 40) / juce::jmax (1, (int) pads.size()));
    const int colW = juce::jmax (18, (matrixArea.getWidth() - nameW) / juce::jmax (1, (int) cols.size()));
    small (g, 10.0f, true);
    for (size_t c = 0; c < cols.size(); ++c)
    {
        const int x = matrixArea.getX() + nameW + (int) c * colW;
        const bool isBus = cols[c].first >= 0;
        const int o = cols[c].second;
        g.setColour (isBus ? juce::Colour (ed.kit.buses[(size_t) cols[c].first].colour) : (ed.proc.isOutputEnabled (o) ? Theme::dim() : Theme::bad()));
        g.drawText (isBus ? "B" + juce::String (cols[c].first + 1) : (o == 0 ? juce::String ("M") : juce::String (o + 1)), x, matrixArea.getY(), colW, 16, juce::Justification::centred);
    }
    for (int i = 0; i < (int) pads.size(); ++i)
    {
        const int p = pads[(size_t) i]; const auto& pd = ed.kit.pads[(size_t) p];
        const int y = matrixArea.getY() + 20 + i * rowH;
        if (selection.count (p)) { g.setColour (Theme::panel2()); g.fillRect (matrixArea.getX(), y, matrixArea.getWidth(), rowH); }
        g.setColour (juce::Colour (pd.colour)); g.fillRect (matrixArea.getX(), y + 2, 4, rowH - 4);
        g.setColour (Theme::text()); small (g, juce::jlimit (9.0f, 12.0f, rowH * 0.6f));
        g.drawText (juce::String (p + 1) + "  " + pd.name, matrixArea.getX() + 8, y, nameW - 10, rowH, juce::Justification::centredLeft, true);
        for (size_t c = 0; c < cols.size(); ++c)
        {
            const auto cell = juce::Rectangle<float> ((float) (matrixArea.getX() + nameW + (int) c * colW), (float) y, (float) colW, (float) rowH).reduced (3.0f, 2.0f);
            const bool on = cols[c].first >= 0 ? pd.bus == cols[c].first : (pd.bus < 0 && pd.output == cols[c].second);
            g.setColour (Theme::line()); g.drawRoundedRectangle (cell, 2.0f, 0.8f);
            if (on) { g.setColour (cols[c].first < 0 && ! ed.proc.isOutputEnabled (cols[c].second) ? Theme::bad() : juce::Colour (pd.colour)); g.fillEllipse (cell.withSizeKeepingCentre (cell.getHeight() * 0.7f, cell.getHeight() * 0.7f)); }
        }
    }
    g.setColour (Theme::dim()); small (g, 10.0f);
    g.drawText ("Click a cell to route that pad (or every selected pad). Bus columns: B1-B8; outputs: M = Main, 2-17 = aux.", matrixArea.getX(), matrixArea.getBottom() - 14, matrixArea.getWidth(), 14, juce::Justification::left);
}

void RoutingView::mouseDown (const juce::MouseEvent& e)
{
    ed.noteUserInteraction();
    const auto pos = e.getPosition();
    if (matrix)
    {
        const auto cols = matrixColumns();
        const int nameW = 180, rowH = juce::jlimit (10, 22, (matrixArea.getHeight() - 40) / juce::jmax (1, (int) pads.size()));
        const int colW = juce::jmax (18, (matrixArea.getWidth() - nameW) / juce::jmax (1, (int) cols.size()));
        const int row = (pos.y - matrixArea.getY() - 20) / rowH, col = (pos.x - matrixArea.getX() - nameW) / colW;
        if (row < 0 || row >= (int) pads.size()) return;
        const int p = pads[(size_t) row];
        if (pos.x < matrixArea.getX() + nameW || col < 0 || col >= (int) cols.size())
        {
            if (e.mods.isShiftDown() || e.mods.isCommandDown()) { if (! selection.erase (p)) selection.insert (p); } else { selection = { p }; ed.selectPad (p); }
            repaint(); return;
        }
        const std::set<int> targets = selection.count (p) ? selection : std::set<int> { p };
        routePadsTo (targets, cols[(size_t) col].first, cols[(size_t) col].second);
        return;
    }
    if (const int p = padHit (pos); p >= 0)
    {
        if (e.mods.isPopupMenu()) return;
        if (e.mods.isShiftDown() && lastClickPad >= 0)
        {
            auto a = std::find (pads.begin(), pads.end(), lastClickPad), b = std::find (pads.begin(), pads.end(), p);
            if (a > b) std::swap (a, b);
            for (auto it = a; it != pads.end() && it <= b; ++it) selection.insert (*it);
        }
        else if (e.mods.isCommandDown()) { if (! selection.erase (p)) selection.insert (p); }
        else if (! selection.count (p)) selection = { p };
        lastClickPad = p; dragFromPad = p; dragPos = pos; ed.selectPad (p);
        repaint(); return;
    }
    if (const int b = busHit (pos); b >= 0)
    {
        if (e.mods.isPopupMenu()) { busMenu (b); return; }
        dragFromBus = b; dragPos = pos; repaint(); return;
    }
}

void RoutingView::mouseDrag (const juce::MouseEvent& e) { if (dragFromPad >= 0 || dragFromBus >= 0) { dragPos = e.getPosition(); repaint(); } }

void RoutingView::mouseUp (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();
    if (dragFromPad >= 0 && e.getDistanceFromDragStart() > 6)
    {
        const std::set<int> targets = selection.count (dragFromPad) ? selection : std::set<int> { dragFromPad };
        if (const int b = busHit (pos); b >= 0) routePadsTo (targets, b, -1);
        else if (const int o = outHit (pos); o >= 0) routePadsTo (targets, -1, o);
    }
    else if (dragFromBus >= 0 && e.getDistanceFromDragStart() > 6)
    {
        if (const int o = outHit (pos); o >= 0) routeBusTo (dragFromBus, o);
    }
    dragFromPad = dragFromBus = -1;
    repaint();
}

void RoutingView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int b = matrix ? -1 : busHit (e.getPosition());
    if (b < 0) return;
    auto* w = new juce::AlertWindow ("Rename bus", "", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", ed.kit.buses[(size_t) b].name.isNotEmpty() ? ed.kit.buses[(size_t) b].name : "Bus " + juce::String (b + 1));
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<RoutingView> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, b] (int r)
    {
        if (r == 1 && safe != nullptr) { const auto n = w->getTextEditorContents ("name").trim().substring (0, 40); safe->ed.proc.editKit ([b, n] (Kit& k) { k.buses[(size_t) b].name = n; }); }
    }), true);
}

void RoutingView::busMenu (int b)
{
    juce::PopupMenu m, colours, outs;
    for (int i = 0; i < 8; ++i) colours.addColouredItem (100 + i, "Colour " + juce::String (i + 1), juce::Colour (kBusPalette[i]), true, ed.kit.buses[(size_t) b].colour == kBusPalette[i]);
    for (int o = 0; o < kNumOutputs; ++o) outs.addItem (200 + o, outputName (o) + (ed.proc.isOutputEnabled (o) ? "" : "  (off in host)"), true, ed.kit.buses[(size_t) b].output == o);
    m.addSubMenu ("Colour", colours); m.addSubMenu ("Output", outs);
    m.addItem (2, "Mute", true, ed.kit.buses[(size_t) b].mute); m.addItem (3, "Solo", true, ed.kit.buses[(size_t) b].solo);
    m.addSeparator(); m.addItem (1, "Remove bus (its pads go to " + outputName (ed.kit.buses[(size_t) b].output) + ")");
    juce::Component::SafePointer<RoutingView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe, b] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& pr = safe->ed.proc;
        if (r == 1) safe->removeBus (b);
        else if (r == 2) pr.editKit ([b] (Kit& k) { k.buses[(size_t) b].mute = ! k.buses[(size_t) b].mute; });
        else if (r == 3) pr.editKit ([b] (Kit& k) { k.buses[(size_t) b].solo = ! k.buses[(size_t) b].solo; });
        else if (r >= 100 && r < 108) { const auto c = kBusPalette[r - 100]; pr.editKit ([b, c] (Kit& k) { k.buses[(size_t) b].colour = c; }); }
        else if (r >= 200) safe->routeBusTo (b, r - 200);
    });
}

void RoutingView::routePadsTo (const std::set<int>& ps, int bus, int output)
{
    ed.proc.editKit ([&] (Kit& k)
    {
        for (int p : ps)
        {
            auto& pd = k.pads[(size_t) p];
            if (bus >= 0) { k.buses[(size_t) bus].used = true; pd.bus = bus; }
            else { pd.bus = -1; pd.output = juce::jlimit (0, kNumAux, output); }
        }
    });
}

void RoutingView::routeBusTo (int bus, int output) { ed.proc.editKit ([=] (Kit& k) { k.buses[(size_t) bus].output = juce::jlimit (0, kNumAux, output); }); }

int RoutingView::addBus()
{
    // chosen inside the edit, on the current kit: the editor's copy refreshes asynchronously, so quick repeated clicks
    // must not all pick the same free bus (BETA-G-02)
    int b = -1;
    ed.proc.editKit ([&b] (Kit& k)
    {
        for (int i = 0; i < kMaxBuses && b < 0; ++i) if (! k.buses[(size_t) i].used) b = i;
        if (b < 0) return;
        auto& bu = k.buses[(size_t) b];
        bu.used = true; if (bu.name.isEmpty()) bu.name = "Bus " + juce::String (b + 1);
        bu.colour = kBusPalette[b % 8];
    });
    return b;
}

void RoutingView::removeBus (int bus)
{
    ed.proc.editKit ([bus] (Kit& k)
    {
        const int out = k.buses[(size_t) bus].output;
        for (auto& p : k.pads) if (p.bus == bus) { p.bus = -1; p.output = out; }   // nothing goes silent
        k.buses[(size_t) bus].used = false;
    });
}

void RoutingView::tick()
{
    bool any = false;
    for (int o = 0; o < kNumOutputs; ++o) { const float v = decay (outMeter[(size_t) o], ed.proc.engine().takeOutputPeak (o)); any |= std::abs (v - outMeter[(size_t) o]) > 1e-4f; outMeter[(size_t) o] = v; }
    for (int b = 0; b < kMaxBuses; ++b) { const float v = decay (busMeter[(size_t) b], ed.proc.engine().takeBusPeak (b)); any |= std::abs (v - busMeter[(size_t) b]) > 1e-4f; busMeter[(size_t) b] = v; }
    if (any && ! matrix) repaint (outCol.expanded (0, 2)), repaint (busCol);
}

// ================================================================================================= processing chain
namespace
{
const char* kTypes[] = { "eq3", "comp", "transient", "sat", "clip", "limiter" };
const char* kTypeNames[] = { "3-band EQ", "Compressor", "Transient", "Saturation", "Clipper", "Limiter" };
juce::String typeLabel (const juce::String& t) { for (int i = 0; i < 6; ++i) if (t == kTypes[i]) return kTypeNames[i]; return t; }
}

FxPanel::FxPanel (Editor& e) : ed (e)
{
    addAndMakeVisible (title); title.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    for (auto* b : { &bAdd, &bRemove, &bUp, &bDown, &bOn, &bLoad, &bSave }) addAndMakeVisible (*b);
    bAdd.onClick = [this]
    {
        juce::PopupMenu m;
        for (int i = 0; i < 6; ++i)   // the limiter is a bus/master block (13 §4.7)
            m.addItem (i + 1, juce::String (kTypeNames[i]) + (i == 5 && target == Target::Pad ? "  (buses and master only)" : ""), ! (i == 5 && target == Target::Pad));
        juce::Component::SafePointer<FxPanel> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bAdd), [safe] (int r) { if (safe != nullptr && r > 0) safe->addSlot (kTypes[r - 1]); });
    };
    bRemove.onClick = [this] { removeSlot (selectedSlot); };
    bUp.onClick = [this] { moveSlot (selectedSlot, -1); };
    bDown.onClick = [this] { moveSlot (selectedSlot, 1); };
    bOn.onClick = [this] { if (auto* c = chain(); c != nullptr && selectedSlot < (int) c->size()) setSlotEnabled (selectedSlot, ! (*c)[(size_t) selectedSlot].enabled); };
    bSave.onClick = [this]
    {
        if (target != Target::Pad) return;
        chooser = std::make_unique<juce::FileChooser> ("Save processing preset", ed.proc.userDataDir().getChildFile ("Presets"), "*.dudufx");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& fc)
        { if (fc.getResult() != juce::File()) { juce::String err; ed.proc.saveFxPreset (index, fc.getResult().withFileExtension ("dudufx"), err); } });
    };
    // VOICE section
    addAndMakeVisible (filterType); filterType.addItem ("Filter off", 1); filterType.addItem ("Low-pass 12 dB", 2); filterType.addItem ("High-pass 12 dB", 3);
    filterType.onChange = [this] { if (refreshing) return; const auto t = (FilterType) (filterType.getSelectedId() - 1); editPad ([t] (Pad& p) { p.filter.type = t; }); };
    auto knob = [this] (juce::Slider& s, const char* label, double lo, double hi, double mid, const char* suffix, std::function<void (double)> set)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
        if (set) { s.setRange (lo, hi, 0.0); if (mid > lo && mid < hi) s.setSkewFactorFromMidPoint (mid); s.setTextValueSuffix (suffix); s.setNumDecimalPlacesToDisplay (1);
                   s.onDragEnd = [this, &s, set] { set (s.getValue()); }; s.onValueChange = [this, &s, set] { if (! refreshing && ! s.isMouseButtonDown()) set (s.getValue()); }; }
        addAndMakeVisible (s);
        auto* l = voiceLabels.add (new juce::Label ({}, label)); l->setFont (juce::Font (juce::FontOptions (10.0f))); l->setJustificationType (juce::Justification::centred);
        l->setColour (juce::Label::textColourId, Theme::dim()); addAndMakeVisible (*l);
    };
    knob (cutoff, "Cutoff", 0, 0, 0, "", {});   // range, skew and value come from the automatable parameter (attachment)
    knob (res, "Resonance", 0.0, 1.0, 0.0, "", [this] (double v) { editPad ([v] (Pad& p) { p.filter.resonance = v; }); });
    knob (penvAmt, "Pitch env (st)", -24.0, 24.0, 0.0, " st", [this] (double v) { editPad ([v] (Pad& p) { p.pitchEnv.amountSemis = v; }); });
    knob (penvA, "Env attack", 0.0, 500.0, 20.0, " ms", [this] (double v) { editPad ([v] (Pad& p) { p.pitchEnv.attackMs = v; }); });
    knob (penvD, "Env decay", 0.0, 2000.0, 100.0, " ms", [this] (double v) { editPad ([v] (Pad& p) { p.pitchEnv.decayMs = v; }); });
    knob (xfLo, "Layer xfade low", 0.0, 60.0, 0.0, "", [this] (double v) { editLayer ([v] (Layer& l) { l.velFadeLo = (int) v; }); });
    knob (xfHi, "Layer xfade high", 0.0, 60.0, 0.0, "", [this] (double v) { editLayer ([v] (Layer& l) { l.velFadeHi = (int) v; }); });
    knob (prob, "Layer chance %", 0.0, 100.0, 0.0, " %", [this] (double v) { editLayer ([v] (Layer& l) { l.probability = v / 100.0; }); });
    for (auto* s : { &xfLo, &xfHi }) { s->setNumDecimalPlacesToDisplay (0); s->setRange (0.0, 60.0, 1.0); }
    bLoad.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load processing preset", ed.proc.userDataDir().getChildFile ("Presets"), "*.dudufx");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult() == juce::File()) return;
            juce::String err;
            ed.proc.loadFxPreset (target == Target::Pad ? Processor::FxTarget::Pad : target == Target::Bus ? Processor::FxTarget::Bus : Processor::FxTarget::Master, index, fc.getResult(), err);
        });
    };
}

void FxPanel::setTarget (Target t, int i)
{
    target = t; index = i; selectedSlot = 0;
    cutoffAtt.reset();
    if (t == Target::Pad && i >= 0 && i < kV1Pads) cutoffAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ed.proc.params(), padParamId (i, "cutoff"), cutoff);
    refresh();
}

void FxPanel::editPad (const std::function<void (Pad&)>& f) { if (target != Target::Pad) return; const int i = index; ed.proc.editKit ([&] (Kit& k) { f (k.pads[(size_t) i]); }); }
void FxPanel::editLayer (const std::function<void (Layer&)>& f)
{
    if (target != Target::Pad) return;
    const int i = index, l = ed.selectedLayer;
    ed.proc.editKit ([&] (Kit& k) { if (l >= 0 && l < (int) k.pads[(size_t) i].layers.size()) f (k.pads[(size_t) i].layers[(size_t) l]); });
}

const std::vector<Slot>* FxPanel::chain() const
{
    if (target == Target::Pad) return index >= 0 && index < kMaxPads ? &ed.kit.pads[(size_t) index].fx : nullptr;
    if (target == Target::Bus) return index >= 0 && index < kMaxBuses ? &ed.kit.buses[(size_t) index].fx : nullptr;
    return &ed.kit.masterFx;
}

void FxPanel::editChain (const std::function<void (std::vector<Slot>&)>& f)
{
    const auto t = target; const int i = index;
    ed.proc.editKit ([&] (Kit& k) { f (t == Target::Pad ? k.pads[(size_t) i].fx : t == Target::Bus ? k.buses[(size_t) i].fx : k.masterFx); });
}

void FxPanel::addSlot (const juce::String& type)
{
    if (type == "limiter" && target == Target::Pad) return;   // bus/master block
    editChain ([&] (std::vector<Slot>& c)
    {
        if (c.size() >= 8) return;   // chain capacity per target
        Slot s; s.type = type; s.enabled = true;
        const auto bt = dsp::blockTypeFromName (type.toRawUTF8());
        for (int p = 0; p < dsp::paramCount (bt); ++p) s.params.set (dsp::paramInfo (bt)[p].name, (double) dsp::paramInfo (bt)[p].def);
        c.push_back (s);
        selectedSlot = (int) c.size() - 1;   // the new slot, chosen on the current chain
    });
}
void FxPanel::removeSlot (int k) { editChain ([k] (std::vector<Slot>& c) { if (k >= 0 && k < (int) c.size()) c.erase (c.begin() + k); }); selectedSlot = juce::jmax (0, selectedSlot - 1); }
void FxPanel::moveSlot (int k, int d) { editChain ([k, d] (std::vector<Slot>& c) { const int j = k + d; if (k >= 0 && j >= 0 && k < (int) c.size() && j < (int) c.size()) std::swap (c[(size_t) k], c[(size_t) j]); }); selectedSlot = juce::jmax (0, selectedSlot + d); }
void FxPanel::setSlotEnabled (int k, bool on) { editChain ([k, on] (std::vector<Slot>& c) { if (k >= 0 && k < (int) c.size()) c[(size_t) k].enabled = on; }); }
void FxPanel::setParam (int k, const juce::String& name, double v) { editChain ([k, name, v] (std::vector<Slot>& c) { if (k >= 0 && k < (int) c.size()) c[(size_t) k].params.set (name, v); }); }

void FxPanel::refresh()
{
    refreshing = true;
    const auto* c = chain();
    title.setText (target == Target::Pad ? "PAD " + juce::String (index + 1) + " PROCESSING" : target == Target::Bus ? "BUS " + juce::String (index + 1) + " PROCESSING" : juce::String ("MASTER PROCESSING"), juce::dontSendNotification);
    slotButtons.clear(); knobs.clear(); knobLabels.clear();
    if (c != nullptr)
    {
        selectedSlot = juce::jlimit (0, juce::jmax (0, (int) c->size() - 1), selectedSlot);
        for (int k = 0; k < (int) c->size(); ++k)
        {
            const bool inactive = target == Target::Pad && (*c)[(size_t) k].type == "limiter";
            const bool unknown = dsp::blockTypeFromName ((*c)[(size_t) k].type.toRawUTF8()) == dsp::BlockType::None;
            auto* b = slotButtons.add (new juce::TextButton (juce::String (k + 1) + ". " + typeLabel ((*c)[(size_t) k].type)
                                                             + (unknown ? " (unknown - kept, inactive)" : inactive ? " (inactive on pads)" : (*c)[(size_t) k].enabled ? "" : " (off)")));
            b->setToggleState (k == selectedSlot, juce::dontSendNotification);
            b->setColour (juce::TextButton::buttonOnColourId, Theme::accent().withAlpha (0.35f));
            b->onClick = [this, k] { selectedSlot = k; refresh(); };
            addAndMakeVisible (*b);
        }
        if (selectedSlot < (int) c->size())
        {
            const auto& s = (*c)[(size_t) selectedSlot];
            const auto bt = dsp::blockTypeFromName (s.type.toRawUTF8());
            for (int p = 0; p < dsp::paramCount (bt); ++p)
            {
                const auto& pi = dsp::paramInfo (bt)[p];
                auto* kn = knobs.add (new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
                kn->setRange (pi.min, pi.max, 0.0);
                const juce::String n (pi.name);
                // log-like feel for frequencies and times: geometric centre of the range (always inside it)
                if ((n.endsWith ("Freq") || n.endsWith ("Ms")) && pi.min > 0 && pi.max > pi.min) kn->setSkewFactorFromMidPoint (std::sqrt ((double) pi.min * (double) pi.max));
                kn->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
                kn->setNumDecimalPlacesToDisplay (2);
                kn->setValue ((double) s.params.getWithDefault (pi.name, (double) pi.def), juce::dontSendNotification);
                const int k = selectedSlot;
                kn->onDragEnd = [this, kn, k, n] { setParam (k, n, kn->getValue()); };
                kn->onValueChange = [this, kn, k, n] { if (! refreshing && ! kn->isMouseButtonDown()) setParam (k, n, kn->getValue()); };
                addAndMakeVisible (*kn);
                juce::String pretty; for (auto ch : n) { if (juce::CharacterFunctions::isUpperCase (ch)) pretty << ' ' << juce::CharacterFunctions::toLowerCase (ch); else pretty << juce::String::charToString (ch); }
                pretty = pretty.substring (0, 1).toUpperCase() + pretty.substring (1);
                pretty = pretty.replace (" db", " (dB)").replace (" ms", " (ms)").replace ("Db", "(dB)");
                auto* l = knobLabels.add (new juce::Label ({}, pretty));
                l->setFont (juce::Font (juce::FontOptions (10.0f))); l->setJustificationType (juce::Justification::centred);
                l->setColour (juce::Label::textColourId, Theme::dim());
                addAndMakeVisible (*l);
            }
        }
        bOn.setButtonText (selectedSlot < (int) c->size() && ! (*c)[(size_t) selectedSlot].enabled ? "Off" : "On");
    }
    bSave.setEnabled (target == Target::Pad);
    const bool padT = target == Target::Pad && index >= 0 && index < kMaxPads;
    for (auto* c : std::initializer_list<juce::Component*> { &filterType, &cutoff, &res, &penvAmt, &penvA, &penvD, &xfLo, &xfHi, &prob }) c->setVisible (padT);
    for (auto* l : voiceLabels) l->setVisible (padT);
    if (padT)
    {
        const auto& p = ed.kit.pads[(size_t) index];
        filterType.setSelectedId ((int) p.filter.type + 1, juce::dontSendNotification);
        res.setValue (p.filter.resonance, juce::dontSendNotification);
        penvAmt.setValue (p.pitchEnv.amountSemis, juce::dontSendNotification); penvA.setValue (p.pitchEnv.attackMs, juce::dontSendNotification); penvD.setValue (p.pitchEnv.decayMs, juce::dontSendNotification);
        const bool hasLayer = ed.selectedLayer >= 0 && ed.selectedLayer < (int) p.layers.size();
        for (auto* s : { &xfLo, &xfHi, &prob }) s->setEnabled (hasLayer);
        if (hasLayer)
        {
            const auto& l = p.layers[(size_t) ed.selectedLayer];
            xfLo.setValue (l.velFadeLo, juce::dontSendNotification); xfHi.setValue (l.velFadeHi, juce::dontSendNotification); prob.setValue (l.probability * 100.0, juce::dontSendNotification);
        }
        voiceLabels[5]->setText ("L" + juce::String (ed.selectedLayer + 1) + " xfade low", juce::dontSendNotification);
        voiceLabels[6]->setText ("L" + juce::String (ed.selectedLayer + 1) + " xfade high", juce::dontSendNotification);
        voiceLabels[7]->setText ("L" + juce::String (ed.selectedLayer + 1) + " chance %", juce::dontSendNotification);
    }
    for (auto* b : { &bRemove, &bUp, &bDown, &bOn }) b->setEnabled (c != nullptr && ! c->empty());
    resized();
    refreshing = false;
    repaint();
}

void FxPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::panel()); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    if (! voiceArea.isEmpty())
    {
        g.setColour (Theme::line()); g.drawVerticalLine (voiceArea.getX() - 2, (float) voiceArea.getY(), (float) voiceArea.getBottom());
        g.setColour (Theme::dim()); small (g, 10.0f, true); g.drawText ("VOICE (per voice, before the chain)", voiceArea.getX() + 8, voiceArea.getY(), 300, 14, juce::Justification::left);
    }
    if (auto* c = chain(); c != nullptr && c->empty())
    { g.setColour (Theme::dim()); small (g, 12.0f); g.drawText ("No processing. \"+ Add\" inserts a block (an empty chain costs nothing).", getLocalBounds().withTrimmedTop (70), juce::Justification::centredTop); }
}

void FxPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto top = r.removeFromTop (24);
    title.setBounds (top.removeFromLeft (200));
    bSave.setBounds (top.removeFromRight (96)); top.removeFromRight (4);
    bLoad.setBounds (top.removeFromRight (96)); top.removeFromRight (10);
    for (auto* b : { &bOn, &bDown, &bUp, &bRemove, &bAdd }) { b->setBounds (top.removeFromRight (b == &bRemove ? 64 : 48)); top.removeFromRight (4); }
    r.removeFromTop (6);
    voiceArea = target == Target::Pad ? r.removeFromRight (330) : juce::Rectangle<int>();
    if (! voiceArea.isEmpty())
    {
        auto v = voiceArea.reduced (8, 0);
        v.removeFromTop (16);
        filterType.setBounds (v.removeFromTop (24).removeFromLeft (150)); v.removeFromTop (4);
        juce::Slider* ks[] = { &cutoff, &res, &penvAmt, &penvA, &penvD, &xfLo, &xfHi, &prob };
        const int kw = v.getWidth() / 4, kh = 78;
        for (int i = 0; i < 8; ++i)
        {
            const auto c = juce::Rectangle<int> (v.getX() + (i % 4) * kw, v.getY() + (i / 4) * kh, kw, kh);
            voiceLabels[i]->setBounds (c.withHeight (14)); ks[i]->setBounds (c.withTrimmedTop (14).reduced (2, 0));
        }
    }
    auto slots = r.removeFromLeft (170);
    for (auto* b : slotButtons) { b->setBounds (slots.removeFromTop (24)); slots.removeFromTop (3); }
    r.removeFromLeft (10);
    const int kw = 74, kh = 86;
    int x = r.getX(), y = r.getY();
    for (int i = 0; i < knobs.size(); ++i)
    {
        if (x + kw > r.getRight()) { x = r.getX(); y += kh; }
        knobLabels[i]->setBounds (x, y, kw, 14);
        knobs[i]->setBounds (x, y + 14, kw, kh - 16);
        x += kw + 4;
    }
}

// ================================================================================================= mixer
struct MixerView::Strip : public juce::Component
{
    enum class Kind { Pad, Bus, Master } kind;
    int index;
    MixerView& mv;
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow }, pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::TextButton mute { "M" }, solo { "S" }, fx { "FX" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> fa, pa;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ma, sa;
    float meter = 0;
    Strip (MixerView& m, Kind k, int i) : kind (k), index (i), mv (m)
    {
        auto& ed = *mv.edPtr();
        for (auto* c : std::initializer_list<juce::Component*> { &fader, &pan, &mute, &solo, &fx }) addAndMakeVisible (*c);
        fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 16);
        mute.setClickingTogglesState (true); solo.setClickingTogglesState (true);
        mute.setColour (juce::TextButton::buttonOnColourId, Theme::warn()); solo.setColour (juce::TextButton::buttonOnColourId, Theme::accent());
        if (kind == Kind::Pad && index < kV1Pads)
        {
            fa = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ed.proc.params(), padParamId (index, "level"), fader);
            pa = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ed.proc.params(), padParamId (index, "pan"), pan);
            ma = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (ed.proc.params(), padParamId (index, "mute"), mute);
            sa = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (ed.proc.params(), padParamId (index, "solo"), solo);
        }
        else if (kind == Kind::Master)
        {
            fa = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ed.proc.params(), kMasterId, fader);
            pan.setVisible (false); mute.setVisible (false); solo.setVisible (false);
        }
        else   // bus: kit fields (state, not automation – 13 §6)
        {
            fader.setRange (-96.0, 12.0, 0.1); fader.setSkewFactorFromMidPoint (-12.0); fader.setTextValueSuffix (" dB"); fader.setNumDecimalPlacesToDisplay (1);
            pan.setRange (-1.0, 1.0, 0.001);
            const int b = index;
            fader.onDragEnd = [this, b] { const double v = fader.getValue(); mv.edPtr()->proc.editKit ([b, v] (Kit& k) { k.buses[(size_t) b].levelDb = v; }); };
            fader.onValueChange = [this, b] { if (! fader.isMouseButtonDown() && ! mv.refreshing) { const double v = fader.getValue(); mv.edPtr()->proc.editKit ([b, v] (Kit& k) { k.buses[(size_t) b].levelDb = v; }); } };
            pan.onDragEnd = [this, b] { const double v = pan.getValue(); mv.edPtr()->proc.editKit ([b, v] (Kit& k) { k.buses[(size_t) b].pan = v; }); };
            mute.onClick = [this, b] { const bool v = mute.getToggleState(); mv.edPtr()->proc.editKit ([b, v] (Kit& k) { k.buses[(size_t) b].mute = v; }); };
            solo.onClick = [this, b] { const bool v = solo.getToggleState(); mv.edPtr()->proc.editKit ([b, v] (Kit& k) { k.buses[(size_t) b].solo = v; }); };
        }
        fx.onClick = [this] { mv.fx.setTarget (kind == Kind::Pad ? FxPanel::Target::Pad : kind == Kind::Bus ? FxPanel::Target::Bus : FxPanel::Target::Master, index); mv.repaint(); };
    }
    void sync()
    {
        if (kind != Kind::Bus) return;
        const auto& bu = mv.edPtr()->kit.buses[(size_t) index];
        if (! fader.isMouseButtonDown()) fader.setValue (bu.levelDb, juce::dontSendNotification);
        if (! pan.isMouseButtonDown()) pan.setValue (bu.pan, juce::dontSendNotification);
        mute.setToggleState (bu.mute, juce::dontSendNotification); solo.setToggleState (bu.solo, juce::dontSendNotification);
    }
    juce::String name() const
    {
        auto& kit = mv.edPtr()->kit;
        if (kind == Kind::Pad) return juce::String (index + 1) + " " + kit.pads[(size_t) index].name;
        if (kind == Kind::Bus) return kit.buses[(size_t) index].name.isNotEmpty() ? kit.buses[(size_t) index].name : "Bus " + juce::String (index + 1);
        return "MASTER";
    }
    juce::Colour colour() const
    {
        auto& kit = mv.edPtr()->kit;
        return kind == Kind::Pad ? juce::Colour (kit.pads[(size_t) index].colour) : kind == Kind::Bus ? juce::Colour (kit.buses[(size_t) index].colour) : Theme::accent();
    }
    void paint (juce::Graphics& g) override
    {
        const bool sel = (mv.fx.target == FxPanel::Target::Pad && kind == Kind::Pad && mv.fx.index == index) || (mv.fx.target == FxPanel::Target::Bus && kind == Kind::Bus && mv.fx.index == index)
                         || (mv.fx.target == FxPanel::Target::Master && kind == Kind::Master);
        g.setColour (sel ? Theme::panel2() : Theme::panel()); g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
        g.setColour (colour()); g.fillRect (0, 0, getWidth(), 3);
        g.setColour (Theme::text()); small (g, 10.0f, true);
        g.drawFittedText (name(), 3, 5, getWidth() - 6, 24, juce::Justification::centredTop, 2);
        if (kind != Kind::Pad) meterBar (g, { (float) getWidth() - 8.0f, 58.0f, 4.0f, (float) getHeight() - 130.0f }, meter);
        if (auto n = kind == Kind::Pad ? mv.edPtr()->kit.pads[(size_t) index].fx.size() : kind == Kind::Bus ? mv.edPtr()->kit.buses[(size_t) index].fx.size() : mv.edPtr()->kit.masterFx.size(); n > 0)
        { g.setColour (Theme::accent2()); small (g, 9.0f); g.drawText (juce::String ((int) n) + " fx", 0, getHeight() - 14, getWidth(), 12, juce::Justification::centred); }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (4, 4); r.removeFromTop (26);
        pan.setBounds (r.removeFromTop (26).withSizeKeepingCentre (26, 26));
        auto bottom = r.removeFromBottom (36);
        fx.setBounds (bottom.removeFromBottom (16).reduced (2, 0));
        auto ms = bottom.removeFromTop (18); mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (1, 0)); solo.setBounds (ms.reduced (1, 0));
        fader.setBounds (r.withTrimmedRight (kind == Kind::Pad ? 0 : 8));
    }
};

MixerView::~MixerView() = default;

MixerView::MixerView (Editor& e) : fx (e), ed (e)
{
    setOpaque (true);
    addAndMakeVisible (fx);
    for (auto* b : { &bPrevPage, &bNextPage }) addAndMakeVisible (*b);
    addAndMakeVisible (pageLabel); pageLabel.setColour (juce::Label::textColourId, Theme::dim());
    bPrevPage.onClick = [this] { page = juce::jmax (0, page - 1); rebuild(); };
    bNextPage.onClick = [this] { page = juce::jmin (kV1Pads / 16 - 1, page + 1); rebuild(); };
}

void MixerView::rebuild()
{
    padStrips.clear(); busStrips.clear(); masterStrip.reset();
    for (int i = page * 16; i < page * 16 + 16 && i < kV1Pads; ++i)
        if (ed.kit.pads[(size_t) i].used) addAndMakeVisible (padStrips.add (new Strip (*this, Strip::Kind::Pad, i)));
    for (int b = 0; b < kMaxBuses; ++b) if (ed.kit.buses[(size_t) b].used) addAndMakeVisible (busStrips.add (new Strip (*this, Strip::Kind::Bus, b)));
    masterStrip = std::make_unique<Strip> (*this, Strip::Kind::Master, 0); addAndMakeVisible (*masterStrip);
    refreshing = true; for (auto* s : busStrips) s->sync(); refreshing = false;
    pageLabel.setText ("Pads " + juce::String (page * 16 + 1) + "-" + juce::String (page * 16 + 16), juce::dontSendNotification);
    resized(); repaint();
}

void MixerView::refresh()
{
    // rebuild only when the set of strips changed; otherwise just sync values (no flicker while dragging)
    int pc = 0, bc = 0;
    for (int i = page * 16; i < page * 16 + 16 && i < kV1Pads; ++i) pc += ed.kit.pads[(size_t) i].used ? 1 : 0;
    for (int b = 0; b < kMaxBuses; ++b) bc += ed.kit.buses[(size_t) b].used ? 1 : 0;
    bool same = pc == padStrips.size() && bc == busStrips.size() && masterStrip != nullptr;
    if (same) { int k = 0; for (int b = 0; b < kMaxBuses; ++b) if (ed.kit.buses[(size_t) b].used) same &= busStrips[k++]->index == b; }
    if (! same) rebuild();
    else { refreshing = true; for (auto* s : busStrips) s->sync(); refreshing = false; for (auto* s : padStrips) s->repaint(); for (auto* s : busStrips) s->repaint(); masterStrip->repaint(); }
    fx.refresh();
}

void MixerView::tick()
{
    for (auto* s : busStrips) { const float v = decay (s->meter, ed.proc.engine().takeBusPeak (s->index)); if (std::abs (v - s->meter) > 1e-4f) { s->meter = v; s->repaint(); } }
    if (masterStrip) { const float v = decay (masterStrip->meter, ed.proc.engine().takeOutputPeak (0)); if (std::abs (v - masterStrip->meter) > 1e-4f) { masterStrip->meter = v; masterStrip->repaint(); } }
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg());
    g.setColour (Theme::dim()); small (g, 10.0f, true);
    g.drawText ("PADS", 12, 6, 40, 14, juce::Justification::left);
    if (! busStrips.isEmpty()) g.drawText ("BUSES", busCaptionX, 6, 100, 14, juce::Justification::left);
}

void MixerView::resized()
{
    auto r = getLocalBounds().reduced (12, 6);
    auto top = r.removeFromTop (20);
    top.removeFromLeft (44);
    bPrevPage.setBounds (top.removeFromLeft (24)); pageLabel.setBounds (top.removeFromLeft (90)); bNextPage.setBounds (top.removeFromLeft (24));
    auto stripsArea = r.removeFromTop (juce::jmax (230, r.getHeight() - 250));
    r.removeFromTop (8);
    fx.setBounds (r);
    // every strip fits: pad strips, a gap, bus strips (+8), master (+8)
    const int nP = padStrips.size(), nB = busStrips.size();
    const int w = juce::jlimit (40, 64, (stripsArea.getWidth() - 20 - (nB + 1) * 12 - nP * 4) / juce::jmax (1, nP + nB + 1));
    auto x = stripsArea.getX();
    for (auto* s : padStrips) { s->setBounds (x, stripsArea.getY(), w, stripsArea.getHeight()); x += w + 4; }
    x += 20;
    busCaptionX = x;
    for (auto* s : busStrips) { s->setBounds (x, stripsArea.getY(), w + 8, stripsArea.getHeight()); x += w + 12; }
    if (masterStrip) masterStrip->setBounds (x, stripsArea.getY(), w + 8, stripsArea.getHeight());
}

// ================================================================================================= presets
PresetView::PresetView (Editor& e) : ed (e)
{
    setOpaque (true);
    index = std::make_unique<PresetIndex> (ed.proc.userDataDir().getChildFile ("preset-index.json"));
    index->load();
    addAndMakeVisible (search); search.setTextToShowWhenEmpty ("Search names and tags   (#tag, fav:)", Theme::dim());
    search.onTextChange = [this] { showRecent = false; runSearch(); };
    addAndMakeVisible (kind);
    kind.addItem ("All presets", 1); kind.addItem ("Kits", 2); kind.addItem ("Pads", 3); kind.addItem ("Processing", 4); kind.addItem ("MIDI maps", 5);
    kind.setSelectedId (1, juce::dontSendNotification); kind.onChange = [this] { runSearch(); };
    for (auto* b : { &bRecent, &bFav, &bTags, &bLoad, &bFolder, &bSavePad, &bSavePadR, &bSaveMap, &bApplyMap, &bCollect, &bMono }) addAndMakeVisible (*b);
    bRecent.onClick = [this] { showRecent = ! showRecent; runSearch(); };
    bFav.onClick = [this] { const int r = list.getSelectedRow(); if (r < 0 || r >= (int) hits.size()) return; index->setFavourite (hits[(size_t) r].file, ! hits[(size_t) r].favourite); const auto e = saveIndex(); runSearch(); if (e.isNotEmpty()) info.setText (e, juce::dontSendNotification); };
    bTags.onClick = [this]
    {
        const int r = list.getSelectedRow(); if (r < 0 || r >= (int) hits.size()) return;
        const auto f = hits[(size_t) r].file;
        auto* w = new juce::AlertWindow ("Tags", f.getFileName() + "\nComma-separated", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("tags", index->tags (f).joinIntoString (", "));
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PresetView> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, f] (int res)
        { if (res == 1 && safe != nullptr) { juce::StringArray t; t.addTokens (w->getTextEditorContents ("tags"), ",", ""); safe->index->setTags (f, t); const auto e = safe->saveIndex(); safe->runSearch(); if (e.isNotEmpty()) safe->info.setText (e, juce::dontSendNotification); } }), true);
    };
    bLoad.onClick = [this] { juce::String err; loadHit (list.getSelectedRow(), err); info.setText (err, juce::dontSendNotification); };
    bFolder.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add a preset folder", juce::File::getSpecialLocation (juce::File::userHomeDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        { if (fc.getResult() != juce::File()) { extraFolders.addIfNotAlreadyThere (fc.getResult().getFullPathName()); runSearch(); } });
    };
    bSavePad.onClick = [this] { saveTo ("Save pad preset", "dudupad", [this] (const juce::File& f, juce::String& e) { return ed.proc.savePadPreset (ed.selectedPad, f, false, e); }); };
    bSavePadR.onClick = [this] { saveTo ("Save pad preset with routing", "dudupad", [this] (const juce::File& f, juce::String& e) { return ed.proc.savePadPreset (ed.selectedPad, f, true, e); }); };
    bSaveMap.onClick = [this] { saveTo ("Save MIDI map", "dudumap", [this] (const juce::File& f, juce::String& e) { return ed.proc.saveMidiMap (f, e); }); };
    bMono.onClick = [this] { saveTo ("Save portable single-file kit", "dudukitz", [this] (const juce::File& f, juce::String& e) { return ed.proc.saveKit (f, e); }); };
    bCollect.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Collect kit and samples into a folder", presetRoot());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult() == juce::File()) return;
            CollectReport rep; juce::String err;
            ed.proc.collectKit (fc.getResult(), rep, err);
            info.setText ("Collected " + juce::String (rep.copied) + " file(s)" + (rep.missing.isEmpty() && rep.changed.isEmpty() ? juce::String() : ", not collected: " + juce::String (rep.missing.size()) + " missing, " + juce::String (rep.changed.size()) + " changed") + (err.isNotEmpty() ? "  " + err : juce::String()), juce::dontSendNotification);
            runSearch();
        });
    };
    addAndMakeVisible (mapBox); addAndMakeVisible (mapHow);
    int id = 1; for (auto& m : builtinMidiMapIds()) mapBox.addItem (builtinMidiMapName (m), id++);
    mapBox.setSelectedId (1, juce::dontSendNotification);
    mapHow.addItem ("by pad order", 1); mapHow.addItem ("by pad name", 2); mapHow.setSelectedId (1, juce::dontSendNotification);
    bApplyMap.onClick = [this]
    {
        const auto ids = builtinMidiMapIds(); const int i = mapBox.getSelectedId() - 1; if (i < 0 || i >= ids.size()) return;
        juce::StringArray un;
        ed.proc.applyBuiltinMidiMap (ids[i], mapHow.getSelectedId() == 2 ? MapAssign::ByPadName : MapAssign::ByPadOrder, un);
        info.setText (un.isEmpty() ? "Map applied (sounds unchanged)." : "Map applied. Not assigned: " + un.joinIntoString ("; "), juce::dontSendNotification);
    };
    addAndMakeVisible (list); list.setModel (this); list.setRowHeight (24);
    list.setColour (juce::ListBox::backgroundColourId, Theme::panel());
    addAndMakeVisible (info); info.setColour (juce::Label::textColourId, Theme::dim()); info.setFont (juce::Font (juce::FontOptions (11.0f)));
}

juce::File PresetView::presetRoot() const { return ed.proc.userDataDir().getChildFile ("Presets"); }

void PresetView::refresh() { runSearch(); }

void PresetView::runSearch()
{
    juce::Array<juce::File> roots { presetRoot() };
    if (ed.proc.getKitFile() != juce::File()) roots.addIfNotAlreadyThere (ed.proc.getKitFile().getParentDirectory());
    for (auto& f : extraFolders) roots.addIfNotAlreadyThere (juce::File (f));
    if (showRecent)
    {
        hits.clear();
        for (auto& f : index->recent()) if (f.existsAsFile()) hits.push_back ({ f, f.getFileExtension().substring (1), index->isFavourite (f), index->tags (f) });
    }
    else hits = index->search (roots, search.getText());
    const int k = kind.getSelectedId();
    if (k > 1)
    {
        const juce::String want = k == 2 ? "dudukit" : k == 3 ? "dudupad" : k == 4 ? "dudufx" : "dudumap";
        hits.erase (std::remove_if (hits.begin(), hits.end(), [&] (const PresetIndex::Hit& h) { return ! (h.kind == want || (k == 2 && h.kind == "dudukitz")); }), hits.end());
    }
    bRecent.setToggleState (showRecent, juce::dontSendNotification);
    list.updateContent(); list.repaint();
    if (info.getText().isEmpty()) info.setText ("Preset folders: " + presetRoot().getFullPathName() + (roots.size() > 1 ? " (+" + juce::String (roots.size() - 1) + ")" : juce::String()), juce::dontSendNotification);
}

juce::String PresetView::saveIndex()
{
    if (index->save()) return {};
    return index->lastError().isNotEmpty() ? index->lastError() : juce::String ("favourites/recent could not be saved");
}

bool PresetView::loadHit (int row, juce::String& error)
{
    if (row < 0 || row >= (int) hits.size()) { error = "Select a preset first."; return false; }
    const auto f = hits[(size_t) row].file;
    bool ok = false;
    if (f.hasFileExtension ("dudukit;dudukitz")) ok = ed.proc.loadKit (f, error);
    else if (f.hasFileExtension ("dudupad")) ok = ed.proc.loadPadPreset (ed.selectedPad, f, false, error);
    else if (f.hasFileExtension ("dudufx")) ok = ed.proc.loadFxPreset (Processor::FxTarget::Pad, ed.selectedPad, f, error);
    else if (f.hasFileExtension ("dudumap")) ok = ed.proc.loadMidiMap (f, error);
    if (ok)
    {
        index->noteUsed (f); const auto e = saveIndex();
        if (error.isEmpty()) error = "Loaded " + f.getFileName() + (f.hasFileExtension ("dudupad;dudufx") ? " into pad " + juce::String (ed.selectedPad + 1) : juce::String());
        if (e.isNotEmpty()) error << "  (" << e << ")";
    }
    return ok;
}

void PresetView::saveTo (const juce::String& title, const juce::String& ext, std::function<bool (const juce::File&, juce::String&)> fn)
{
    presetRoot().createDirectory();
    chooser = std::make_unique<juce::FileChooser> (title, presetRoot(), "*." + ext);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this, ext, fn] (const juce::FileChooser& fc)
    {
        if (fc.getResult() == juce::File()) return;
        juce::String err;
        const auto f = fc.getResult().withFileExtension (ext);
        const bool ok = fn (f, err);
        info.setText (ok ? "Saved " + f.getFileName() + (err.isNotEmpty() ? "  (" + err + ")" : juce::String()) : "Not saved: " + err, juce::dontSendNotification);
        if (ok) { index->noteUsed (f); if (const auto e = saveIndex(); e.isNotEmpty()) info.setText (info.getText() + "  (" + e + ")", juce::dontSendNotification); }
        runSearch();
    });
}

void PresetView::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) hits.size()) return;
    const auto& hit = hits[(size_t) row];
    if (selected) { g.setColour (Theme::panel2()); g.fillRect (0, 0, w, h); }
    g.setColour (hit.favourite ? Theme::accent() : Theme::line()); small (g, 14.0f);
    g.drawText (hit.favourite ? juce::String::fromUTF8 ("\xe2\x98\x85") : juce::String::fromUTF8 ("\xe2\x98\x86"), 6, 0, 20, h, juce::Justification::centred);
    const juce::String k = hit.kind == "dudukit" || hit.kind == "dudukitz" ? "KIT" : hit.kind == "dudupad" ? "PAD" : hit.kind == "dudufx" ? "FX" : "MAP";
    g.setColour (Theme::accent2()); small (g, 10.0f, true); g.drawText (k, 30, 0, 36, h, juce::Justification::centredLeft);
    g.setColour (Theme::text()); small (g, 12.0f); g.drawText (hit.file.getFileNameWithoutExtension(), 70, 0, w / 2, h, juce::Justification::centredLeft, true);
    g.setColour (Theme::dim()); small (g, 10.0f);
    g.drawText ((hit.tags.isEmpty() ? juce::String() : "#" + hit.tags.joinIntoString ("  #") + "    ") + hit.file.getParentDirectory().getFileName(), w / 2 + 70, 0, w / 2 - 80, h, juce::Justification::centredRight, true);
}

void PresetView::listBoxItemDoubleClicked (int row, const juce::MouseEvent&) { juce::String err; loadHit (row, err); info.setText (err, juce::dontSendNotification); }

void PresetView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg());
    g.setColour (Theme::dim()); small (g, 10.0f, true);
    g.drawText ("SAVE / EXPORT", getWidth() - 300, 44, 280, 14, juce::Justification::left);
    g.drawText ("BUILT-IN MIDI MAPS (notes only, never sounds)", getWidth() - 300, 250, 290, 14, juce::Justification::left);
}

void PresetView::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    auto top = r.removeFromTop (26);
    kind.setBounds (top.removeFromRight (130)); top.removeFromRight (6);
    bRecent.setBounds (top.removeFromRight (70)); top.removeFromRight (6);
    search.setBounds (top.removeFromLeft (top.getWidth() - 300));
    auto side = r.removeFromRight (290); r.removeFromRight (10);
    info.setBounds (r.removeFromBottom (22));
    auto actions = r.removeFromBottom (30).reduced (0, 3);
    for (auto* b : { &bLoad, &bFav, &bTags, &bFolder }) { b->setBounds (actions.removeFromLeft (b == &bFolder ? 100 : 80)); actions.removeFromLeft (6); }
    list.setBounds (r.withTrimmedBottom (4));
    side.removeFromTop (34);
    for (auto* b : { &bSavePad, &bSavePadR, &bSaveMap, &bCollect, &bMono }) { b->setBounds (side.removeFromTop (28)); side.removeFromTop (6); }
    side.removeFromTop (26);
    mapBox.setBounds (side.removeFromTop (26)); side.removeFromTop (6);
    auto row = side.removeFromTop (26); mapHow.setBounds (row.removeFromLeft (150)); row.removeFromLeft (6); bApplyMap.setBounds (row);
}
} // namespace sdp
