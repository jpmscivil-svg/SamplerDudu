// v0.2.4 (owner trial T-03/T-05): how dropped sample files become pads and layers. Pure functions, no I/O.
#pragma once
#include "Kit.h"
#include <vector>

namespace sd
{
// A velocity-series name ends in a separator, a velocity token and a number: "ClosedHH Garage 1 V12", "Kick_v03",
// "Snare-Vel5", "Tom velocity 2". Separators: space, '_', '-', '.'; tokens (any case): v, vel, velo, velocity; number
// 1..999. A token glued to the word before it ("KickV1") or a bare trailing number ("Kick 2") is not a series.
// On success `key` is the name without the suffix (trailing separators removed) and `number` the velocity index.
bool velocitySeriesKey (const juce::String& fileNameWithoutExtension, juce::String& key, int& number);

struct DropGroup
{
    juce::StringArray files;   // in play order: a series by velocity number, otherwise one file
    juce::String name;         // series key, or the file name without extension
    bool series = false;
};

// Plain drop: files keep the order they were dropped in. Files of one series – same folder, same key (case-insensitive),
// 2..kV1Layers (16) members, all numbers distinct – become one group (members by velocity number, V2 before V10), placed
// where the first of them was in the drop; everything else is a group of one. Nothing that is not an unambiguous series
// is reordered or merged.
std::vector<DropGroup> groupDroppedFiles (const juce::StringArray& paths);

// Natural order of the file names; for a complete series, by velocity number (used for Shift+drop).
juce::StringArray orderForLayers (const juce::StringArray& paths);

// n layers share 1..127 without gaps or overlaps: layer i gets [1 + floor(i*127/n), floor((i+1)*127/n)]
// (the first starts at 1, the last ends at 127; with n <= 127 every range is non-empty). Crossfade widths reset to 0.
void splitVelocityEvenly (std::vector<Layer>& layers);
} // namespace sd
