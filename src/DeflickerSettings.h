#pragma once

// Deflicker (see Deflicker.h): the parameters. They only decide how the stored measurements are turned
// into one gain per frame, so changing them never reads a file. Saved in projects and in undo; the
// measurements themselves are not part of these settings.
struct DeflickerSettings {
    bool operator==(const DeflickerSettings&) const = default;
    bool enabled = false;
    bool bypass = false;        // before / after: the original frames while true (the measurements are kept)
    int range = 0;              // what an analysis covers: 0 the whole sequence, 1 In to Out
    int window = 15;            // frames the reference is smoothed over (3 .. 101)
    int strength = 100;         // percent of the correction that is applied (0 .. 100)
    float maxStops = 1.0f;      // largest correction, in stops, either way
    bool perChannel = false;    // false: one gain from the luminance; true: a gain for each of R, G and B
    bool active() const { return enabled && !bypass && strength > 0; }
};
