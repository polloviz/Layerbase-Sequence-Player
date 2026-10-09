#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

// Output-to-source mapping in normalized coordinates. Filtering and masks run before framing.
struct ReframeSettings {
    bool enabled=false;
    float centerX=.5f,centerY=.5f,width=1,height=1,scale=1,rotation=0,aspect=0;
    int outputWidth=0,outputHeight=0,border=0; // 0 transparent, 1 black, 2 extend edge
    bool operator==(const ReframeSettings&) const=default;
    std::pair<int,int> size(int w,int h) const {
        if(!enabled)return {w,h};
        return {outputWidth?outputWidth:std::clamp(int(std::lround(w*width)),1,16384),
                outputHeight?outputHeight:std::clamp(int(std::lround(h*height)),1,16384)};
    }
    std::array<float,6> matrix(int w,int h) const {
        const float a=rotation*3.14159265358979323846f/180,c=std::cos(a),s=std::sin(a);
        const float xx=width/scale*c,xy=-height/scale*s*h/std::max(1,w);
        const float yx=width/scale*s*w/std::max(1,h),yy=height/scale*c;
        return {xx,xy,centerX-.5f*(xx+xy),yx,yy,centerY-.5f*(yx+yy)};
    }
};
template<class T,class F>void VisitReframeFields(T& r,F f) {
    f("reframe.enabled",r.enabled,0,1);f("reframe.centerX",r.centerX,-4,5);f("reframe.centerY",r.centerY,-4,5);
    f("reframe.width",r.width,.001,4);f("reframe.height",r.height,.001,4);f("reframe.scale",r.scale,.1,16);
    f("reframe.rotation",r.rotation,-180,180);f("reframe.aspect",r.aspect,0,10);
    f("reframe.outputWidth",r.outputWidth,0,16384);f("reframe.outputHeight",r.outputHeight,0,16384);f("reframe.border",r.border,0,2);
}
