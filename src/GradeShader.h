#pragma once
// Kept in one function for the display pipeline and linear HDR exports.
inline constexpr const char* kGradeGLSL=R"(
uniform int uGrade;
uniform int uGradeWhiteBalance;
uniform vec3 uGradeNeutral;
uniform vec2 uGradeTempTint;
uniform int uGradeSelective;
uniform vec3 uGradeSelectCenter;
uniform vec4 uGradeSelectRange;
uniform vec3 uGradeSelectChange;
vec3 GradeHSL(vec3 c) {
    float hi=max(c.r,max(c.g,c.b)),lo=min(c.r,min(c.g,c.b)),delta=hi-lo;
    float hue=delta<1e-8?0.0:hi==c.r?(c.g-c.b)/delta:hi==c.g?2.0+(c.b-c.r)/delta:4.0+(c.r-c.g)/delta;
    return vec3(fract(hue/6.0+1.0)*360.0,clamp(delta/max(abs(hi),1e-8),0.0,1.0),0);
}
uniform vec4 uGradeBasic; // contrast, pivot, saturation, vibrance
uniform vec4 uGradeTone; // shadows, highlights, blacks, whites (stops)
uniform vec3 uGradeLuma;
uniform int uGradeCurves;
uniform ivec4 uGradeCurveCount;
uniform vec4 uGradeCurveCoeff[32];
uniform vec2 uGradeCurveRange[32];
uniform vec4 uGradeCurveTone;
uniform vec3 uGradeCurveSplit;
uniform int uGradeMixer;
uniform vec4 uGradeMix[8]; // hue degrees, saturation percent, luminance stops, half-width degrees
uniform float uGradeMixSoft[8];
uniform int uGradeWheels;
uniform vec3 uGradeWheel[4]; // hue, amount, luminance
uniform vec2 uGradeWheelRange; // balance, blending width in stops
float GradeSelection(vec3 c) {
    float light=dot(c,uGradeLuma);if(light<=1e-8)return 0.0;
    vec3 value=GradeHSL(c);value.z=log2(light/.18);
    vec3 d=abs(value-uGradeSelectCenter);d.x=min(d.x,360.0-d.x);
    vec3 weight=vec3(1)-smoothstep(uGradeSelectRange.xyz*(1-uGradeSelectRange.w),uGradeSelectRange.xyz,d);
    if(uGradeSelectRange.x>=180.0||value.y<.01)weight.x=1;
    if(uGradeSelectRange.y>=1.0)weight.y=1;
    return weight.x*weight.y*weight.z;
}
vec3 GradeHueRGB(float hue) {
    hue=fract(hue);
    return clamp(abs(fract(hue+vec3(0,2.0/3.0,1.0/3.0))*6.0-3.0)-1.0,0.0,1.0);
}
vec3 GradeWheels(vec3 c) {
    float y=dot(c,uGradeLuma);
    float zone=log2(max(y,1e-8)/.18)-uGradeWheelRange.x;
    float blending=uGradeWheelRange.y;
    float shadows=1.0-smoothstep(-2.0-blending,-2.0+blending,zone);
    float highlights=smoothstep(2.0-blending,2.0+blending,zone);
    vec4 weights=vec4(1,shadows,max(0.0,1.0-shadows-highlights),highlights);
    vec3 chroma=vec3(0);float exposure=0;
    for(int i=0;i<4;++i) {
        vec3 tint=GradeHueRGB(uGradeWheel[i].x/360.0);
        tint-=vec3(dot(tint,uGradeLuma));
        chroma+=weights[i]*tint*uGradeWheel[i].y*2.0;
        exposure+=weights[i]*uGradeWheel[i].z;
    }
    // Luminance-relative tint protects black, keeps HDR and has zero working luma.
    return (c+max(y,0.0)*chroma)*exp2(exposure);
}
vec3 GradeMixer(vec3 c) {
    float hi=max(c.r,max(c.g,c.b)),lo=min(c.r,min(c.g,c.b)),delta=hi-lo;
    float y=dot(c,uGradeLuma);
    if(delta<1e-8 || y<=0.0)return c;
    float hue=hi==c.r ? (c.g-c.b)/delta : hi==c.g ? 2.0+(c.b-c.r)/delta : 4.0+(c.r-c.g)/delta;
    hue=fract(hue/6.0+1.0);
    const float centers[8]=float[8](0,30,60,120,180,240,270,300);
    vec3 change=vec3(0);
    for(int i=0;i<8;++i) {
        if(all(equal(uGradeMix[i].xyz,vec3(0))))continue;
        float distance=abs(hue*360.0-centers[i]);distance=min(distance,360.0-distance);
        float width=uGradeMix[i].w;
        float weight=1.0-smoothstep(width*(1.0-uGradeMixSoft[i]),width,distance);
        change+=weight*uGradeMix[i].xyz;
    }
    // Additive, bounded parameter changes: crossing zero never renormalizes another band.
    change=clamp(change,-vec3(60,100,2),vec3(60,100,2));
    change*=smoothstep(.01,.05,delta/max(abs(hi),1e-8));
    if(all(equal(change,vec3(0))))return c;
    vec3 shifted=c;
    if(change.x!=0.0) {
        shifted=vec3(lo)+delta*GradeHueRGB(fract(hue+change.x/360.0+1.0));
        shifted+=vec3(y-dot(shifted,uGradeLuma));
    }
    return (vec3(y)+(shifted-vec3(y))*max(0.0,1.0+change.y*.01))*exp2(change.z);
}
float GradeCurve(float v,int channel) {
    int count=uGradeCurveCount[channel];if(count==0)return v;
    float x=sign(v)*log2(1.0+abs(v)/.18)/8.0;
    int slot=channel*8;
    for(int i=0;i<7;++i) {
        if(i>=count-1 || x<=uGradeCurveRange[slot].x+uGradeCurveRange[slot].y)break;
        ++slot;
    }
    vec4 c=uGradeCurveCoeff[slot];vec2 r=uGradeCurveRange[slot];float t=(x-r.x)/r.y;
    float y=t<0.0 ? c.x+c.y*t : t>1.0 ? dot(c,vec4(1))+(c.y+2*c.z+3*c.w)*(t-1.0) : c.x+t*(c.y+t*(c.z+t*c.w));
    return sign(y)*.18*(exp2(min(abs(y)*8.0,120.0))-1.0);
}
vec3 ApplyGrade(vec3 c,vec3 selectionSource) {
    if(uGrade==0)return c;
    float selectiveMask=uGradeSelective!=0?GradeSelection(selectionSource):0;
    if(uGradeWhiteBalance!=0) {
        vec3 balance=exp2(vec3(uGradeTempTint.x,-uGradeTempTint.y,-uGradeTempTint.x));
        if(any(notEqual(uGradeTempTint,vec2(0))))balance/=dot(balance,uGradeLuma);
        c*=uGradeNeutral*balance;
    }
    float pivot=max(uGradeBasic.y,0.0001);
    // Signed power keeps negative HDR values rather than clipping them.
    if(uGradeBasic.x!=1.0)c=sign(c)*pivot*pow(abs(c)/pivot,vec3(uGradeBasic.x));
    vec3 weights=uGradeLuma;
    float y=dot(c,weights);
    float stops=log2(max(y,1e-8)/pivot);
    float gain=uGradeTone.x*(1.0-smoothstep(-4.0,0.0,stops))
              +uGradeTone.y*smoothstep(0.0,4.0,stops)
              +uGradeTone.z*(1.0-smoothstep(-8.0,-3.0,stops))
              +uGradeTone.w*smoothstep(2.0,6.0,stops);
    c*=exp2(gain);y=dot(c,weights);
    float peak=max(c.r,max(c.g,c.b)),floorValue=min(c.r,min(c.g,c.b));
    float chroma=clamp((peak-floorValue)/max(abs(peak),1e-6),0.0,1.0);
    float sat=uGradeBasic.z*max(0.0,1.0+uGradeBasic.w*(1.0-chroma));
    c=mix(vec3(y),c,sat);
    if(uGradeCurves!=0) {
        c=vec3(GradeCurve(c.r,0),GradeCurve(c.g,0),GradeCurve(c.b,0));
        c=vec3(GradeCurve(c.r,1),GradeCurve(c.g,2),GradeCurve(c.b,3));
        float zone=log2(max(dot(c,weights),1e-8)/.18);
        vec3 blend=smoothstep(uGradeCurveSplit-vec3(1),uGradeCurveSplit+vec3(1),vec3(zone));
        c*=exp2(dot(uGradeCurveTone,vec4(1-blend.x,blend.x-blend.y,blend.y-blend.z,blend.z)));
    }
    if(uGradeMixer!=0)c=GradeMixer(c);
    if(uGradeWheels!=0)c=GradeWheels(c);
    if(selectiveMask>0.0&&any(notEqual(uGradeSelectChange,vec3(0)))) {
        float y=dot(c,uGradeLuma),lo=min(c.r,min(c.g,c.b)),delta=max(c.r,max(c.g,c.b))-lo;
        vec3 shifted=vec3(lo)+delta*GradeHueRGB((GradeHSL(c).x+uGradeSelectChange.x)/360.0);
        shifted+=vec3(y-dot(shifted,uGradeLuma));
        vec3 adjusted=(vec3(y)+(shifted-vec3(y))*max(0.0,1.0+uGradeSelectChange.y*.01))*exp2(uGradeSelectChange.z);
        c=mix(c,adjusted,selectiveMask);
    }
    return c;
}
)";
