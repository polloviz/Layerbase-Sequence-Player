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
    void fitAspect(float ratio,int w,int h) {
        aspect=ratio;
        if(ratio>0&&w>0&&h>0){width=std::min(1.f,ratio*h/w);height=std::min(1.f,w/(ratio*h));}
        outputWidth=outputHeight=0;
    }
    std::array<float,6> matrix(int w,int h,bool editor=false) const {
        const float a=rotation*3.14159265358979323846f/180,c=std::cos(a),s=std::sin(a);
        const float cw=editor?1.f:width,ch=editor?1.f:height;
        const float xx=cw/scale*c,xy=-ch/scale*s*h/std::max(1,w);
        const float yx=cw/scale*s*w/std::max(1,h),yy=ch/scale*c;
        return {xx,xy,centerX-.5f*(xx+xy),yx,yy,centerY-.5f*(yx+yy)};
    }
};
template<class T,class F>void VisitReframeFields(T& r,F f) {
    f("reframe.enabled",r.enabled,0,1);f("reframe.centerX",r.centerX,-4,5);f("reframe.centerY",r.centerY,-4,5);
    f("reframe.width",r.width,.001,4);f("reframe.height",r.height,.001,4);f("reframe.scale",r.scale,.1,16);
    f("reframe.rotation",r.rotation,-180,180);f("reframe.aspect",r.aspect,0,10);
    f("reframe.outputWidth",r.outputWidth,0,16384);f("reframe.outputHeight",r.outputHeight,0,16384);f("reframe.border",r.border,0,2);
}
