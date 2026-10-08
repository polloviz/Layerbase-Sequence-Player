#pragma once
#include "Grade.h"
#include <algorithm>
#include <cmath>

inline bool ValidGradeCurves(const GradeSettings& g) {
    for(const auto& curve:g.curves) {
        if(curve.count<2||curve.count>9)return false;
        for(int i=0;i<curve.count;++i) {
            auto p=curve.points[i];
            if(!std::isfinite(p.x)||!std::isfinite(p.y)||p.x<0||p.x>1||p.y<0||p.y>1)return false;
            if(i&&p.x-curve.points[i-1].x<.0001f)return false;
        }
        if(curve.points[0].x!=0||curve.points[curve.count-1].x!=1)return false;
    }
    return g.curveSplit[1]-g.curveSplit[0]>=.25f && g.curveSplit[2]-g.curveSplit[1]>=.25f;
}
struct GradeCurveCoefficients {
    std::array<std::array<float,4>,32> coefficients{};
    std::array<std::array<float,2>,32> ranges{};
    std::array<int,4> counts{};
};
// Monotone piecewise cubic Hermite; local extrema get zero slope, no overshoot.
inline GradeCurveCoefficients BuildGradeCurves(const GradeSettings& settings) {
    GradeCurveCoefficients out;
    for(int channel=0;channel<4;++channel) {
        const auto& c=settings.curves[channel];const int n=c.count;
        bool identity=true;for(int i=0;i<n;++i)identity&=c.points[i].x==c.points[i].y;
        if(identity)continue;
        out.counts[channel]=n-1;
        float h[8]{},s[8]{},m[9]{};
        for(int i=0;i<n-1;++i){h[i]=c.points[i+1].x-c.points[i].x;s[i]=(c.points[i+1].y-c.points[i].y)/h[i];}
        m[0]=s[0];m[n-1]=s[n-2];
        for(int i=1;i<n-1;++i)if(s[i-1]*s[i]>0) {
            float a=2*h[i]+h[i-1],b=h[i]+2*h[i-1];m[i]=(a+b)/(a/s[i-1]+b/s[i]);
        }
        for(int i=0;i<n-1;++i) {
            const float delta=c.points[i+1].y-c.points[i].y;
            out.coefficients[channel*8+i]={c.points[i].y,h[i]*m[i],3*delta-h[i]*(2*m[i]+m[i+1]),-2*delta+h[i]*(m[i]+m[i+1])};
            out.ranges[channel*8+i]={c.points[i].x,h[i]};
        }
    }
    return out;
}
inline float EvaluateGradeCurve(const GradeCurveCoefficients& data,int channel,float x) {
    const int count=data.counts[channel];if(!count)return x;
    int i=0;while(i<count-1 && x>data.ranges[channel*8+i][0]+data.ranges[channel*8+i][1])++i;
    const auto c=data.coefficients[channel*8+i];const auto r=data.ranges[channel*8+i];const float t=(x-r[0])/r[1];
    if(t<0)return c[0]+c[1]*t;
    if(t>1)return c[0]+c[1]+c[2]+c[3]+(c[1]+2*c[2]+3*c[3])*(t-1);
    return c[0]+t*(c[1]+t*(c[2]+t*c[3]));
}
