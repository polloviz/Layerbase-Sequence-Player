#pragma once
#include "Image.h"
#include <array>
#include <string>

enum class MaskTarget { Grade,Texture,Clarity,Sharpen,Deband,Vignette,Grain,Defirefly,Denoise,Bloom,Dither,Deflicker,MotionBlur,Count };
constexpr int FilterMaskCount=int(MaskTarget::Count);
struct FilterMask {
    int source=0; // 0 global, 1 source alpha, 2 source/layer luma, 3 external alpha, 4 external luma, 5 Cryptomatte
    std::string path,layer,cryptoIds; // UTF-8 first file, EXR layer/crypto group, comma-separated hexadecimal IDs
    float black=0,white=1,gamma=1,strength=1,feather=0,expand=0;
    bool invert=false;
    bool operator==(const FilterMask&) const=default;
};
template<class T,class F> void VisitMaskFields(T& m,F f) {
    f("source",m.source,0,5);f("path",m.path,0,0);f("layer",m.layer,0,0);f("cryptoIds",m.cryptoIds,0,0);
    f("black",m.black,-100000,100000);f("white",m.white,-100000,100000);f("gamma",m.gamma,.1,8);f("strength",m.strength,0,1);
    f("feather",m.feather,0,32);f("expand",m.expand,-32,32);f("invert",m.invert,0,1);
}
// Coverage data, independent of the beauty alpha. Invalid/missing data => zero even when inverted.
// Output F32 RGBA, coverage in RGB and A=1; raw data luma Rec.709, no look/OCIO.
ImagePtr BuildFilterMask(const ImagePtr& source,const FilterMask& settings,int fallbackWidth=1,int fallbackHeight=1);
// Interpolate stored RGB with bilinear normalized-coordinate coverage, preserving input alpha/type.
// A missing mask is coverage zero. Identical input/output is an allocation-free bypass.
// channels=4 blends the alpha too (filters that move it, like the motion blur).
ImagePtr BlendFilterMask(const ImagePtr& input,const ImagePtr& filtered,const ImagePtr& coverage,int channels=3);
