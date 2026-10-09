#pragma once
#include <array>
#include <string>
struct GradeCurvePoint {
    float x=0,y=0;
    bool operator==(const GradeCurvePoint&) const=default;
};
struct GradeCurve {
    int count=2;
    std::array<GradeCurvePoint,9> points{{{0,0},{1,1}}};
    bool operator==(const GradeCurve&) const=default;
};
struct GradeMixerBand {
    float hue=0,saturation=0,luminance=0; // degrees, percent, stops
    float width=45,softness=.5f; // hue half-width in degrees; feather fraction
    bool operator==(const GradeMixerBand&) const=default;
};
struct GradeWheel {
    float hue=0,amount=0,luminance=0; // hue degrees, chromatic strength, luminance stops
    bool operator==(const GradeWheel&) const=default;
};
// RGB in the config's scene_linear role, before exposure/LUT/view. Alpha untouched.
struct GradeSettings {
    bool enabled=false,bypass=false;
    float contrast=1,pivot=.18f;
    float shadows=0,highlights=0,blacks=0,whites=0; // weighted exposure adjustments (stops)
    float saturation=1,vibrance=0;
    bool whiteBalanceEnabled=false;
    float temperature=0,tint=0; // relative working-RGB adjustments, not Kelvin
    std::array<float,3> neutralGain{{1,1,1}};
    int pickRadius=2; // source pixels
    bool selectiveEnabled=false,selectivePreview=false;
    float selectHue=0,selectSat=1,selectLight=0;
    float selectHueWidth=30,selectSatWidth=.5f,selectLightWidth=4,selectSoft=.5f;
    float selectiveHue=0,selectiveSat=0,selectiveEV=0;
    bool textureEnabled=false,clarityEnabled=false;
    float textureAmount=.5f,textureRadius=2,textureProtect=.8f;
    float clarityAmount=.3f,clarityRadius=32,clarityProtect=.8f;
    bool curvesEnabled=false;
    std::array<GradeCurve,4> curves; // master, R, G, B; log2(1 + value/.18) / 8
    std::array<float,4> curveTone{}; // parametric zones, stops
    std::array<float,3> curveSplit{{-4,0,4}}; // boundaries relative to middle gray
    bool mixerEnabled=false;
    std::array<GradeMixerBand,8> mixer; // red, orange, yellow, green, aqua, blue, purple, magenta
    bool wheelsEnabled=false;
    std::array<GradeWheel,4> wheels; // global, shadows, midtones, highlights
    float wheelBalance=0,wheelBlend=1; // stops relative to 18% gray
    bool operator==(const GradeSettings&) const=default;
    bool active() const {return enabled&&!bypass;}
};

// Used by preferences and projects; additions default safely in older projects.
template<class T,class F> void VisitGradeFields(T& g,F f) {
    f("grade.enabled",g.enabled,0,1);f("grade.bypass",g.bypass,0,1);
    f("grade.whiteBalanceEnabled",g.whiteBalanceEnabled,0,1);
    f("grade.temperature",g.temperature,-2,2);f("grade.tint",g.tint,-2,2);
    f("grade.pickRadius",g.pickRadius,0,16);
    for(int i=0;i<3;++i)f(("grade.neutralGain"+std::to_string(i)).c_str(),g.neutralGain[i],.01,100);
    f("grade.selectiveEnabled",g.selectiveEnabled,0,1);f("grade.selectivePreview",g.selectivePreview,0,1);
    f("grade.selectHue",g.selectHue,0,360);f("grade.selectSat",g.selectSat,0,1);f("grade.selectLight",g.selectLight,-32,32);
    f("grade.selectHueWidth",g.selectHueWidth,1,180);f("grade.selectSatWidth",g.selectSatWidth,.01,1);f("grade.selectLightWidth",g.selectLightWidth,.1,64);
    f("grade.selectSoft",g.selectSoft,.05,1);
    f("grade.selectiveHue",g.selectiveHue,-180,180);f("grade.selectiveSat",g.selectiveSat,-100,100);f("grade.selectiveEV",g.selectiveEV,-4,4);
    f("grade.textureEnabled",g.textureEnabled,0,1);f("grade.clarityEnabled",g.clarityEnabled,0,1);
    f("grade.textureAmount",g.textureAmount,-1,2);f("grade.textureRadius",g.textureRadius,1,8);f("grade.textureProtect",g.textureProtect,0,1);
    f("grade.clarityAmount",g.clarityAmount,-1,2);f("grade.clarityRadius",g.clarityRadius,8,128);f("grade.clarityProtect",g.clarityProtect,0,1);
    f("grade.contrast",g.contrast,.25,4);f("grade.pivot",g.pivot,.01,1);
    f("grade.shadows",g.shadows,-2,2);f("grade.highlights",g.highlights,-2,2);
    f("grade.blacks",g.blacks,-2,2);f("grade.whites",g.whites,-2,2);
    f("grade.saturation",g.saturation,0,2);f("grade.vibrance",g.vibrance,-1,1);
    f("grade.curvesEnabled",g.curvesEnabled,0,1);
    for(int c=0;c<4;++c) {
        const auto key="grade.curve"+std::to_string(c);
        f((key+".count").c_str(),g.curves[c].count,2,9);
        for(int p=0;p<9;++p) {
            const auto point=key+".point"+std::to_string(p);
            f((point+".x").c_str(),g.curves[c].points[p].x,0,1);
            f((point+".y").c_str(),g.curves[c].points[p].y,0,1);
        }
        f(("grade.curveTone"+std::to_string(c)).c_str(),g.curveTone[c],-2,2);
    }
    for(int i=0;i<3;++i)f(("grade.curveSplit"+std::to_string(i)).c_str(),g.curveSplit[i],-10,10);
    f("grade.mixerEnabled",g.mixerEnabled,0,1);
    for(int i=0;i<8;++i) {
        const auto key="grade.mixer"+std::to_string(i);
        f((key+".hue").c_str(),g.mixer[i].hue,-60,60);
        f((key+".saturation").c_str(),g.mixer[i].saturation,-100,100);
        f((key+".luminance").c_str(),g.mixer[i].luminance,-2,2);
        f((key+".width").c_str(),g.mixer[i].width,5,120);
        f((key+".softness").c_str(),g.mixer[i].softness,.05,1);
    }
    f("grade.wheelsEnabled",g.wheelsEnabled,0,1);
    f("grade.wheelBalance",g.wheelBalance,-4,4);f("grade.wheelBlend",g.wheelBlend,.25,4);
    for(int i=0;i<4;++i) {
        const auto key="grade.wheel"+std::to_string(i);
        f((key+".hue").c_str(),g.wheels[i].hue,0,360);
        f((key+".amount").c_str(),g.wheels[i].amount,0,1);
        f((key+".luminance").c_str(),g.wheels[i].luminance,-2,2);
    }
}
