#pragma once
// RGB in the config's scene_linear role, before exposure/LUT/view. Alpha untouched.
struct GradeSettings {
    bool enabled=false,bypass=false;
    float contrast=1,pivot=.18f;
    float shadows=0,highlights=0,blacks=0,whites=0; // weighted exposure adjustments (stops)
    float saturation=1,vibrance=0;
    bool operator==(const GradeSettings&) const=default;
    bool active() const {return enabled&&!bypass;}
};
