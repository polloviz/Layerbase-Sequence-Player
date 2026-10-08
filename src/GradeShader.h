#pragma once
// Kept in one function for the display pipeline and linear HDR exports.
inline constexpr const char* kGradeGLSL=R"(
uniform int uGrade;
uniform vec4 uGradeBasic; // contrast, pivot, saturation, vibrance
uniform vec4 uGradeTone; // shadows, highlights, blacks, whites (stops)
uniform vec3 uGradeLuma;
uniform int uGradeCurves;
uniform ivec4 uGradeCurveCount;
uniform vec4 uGradeCurveCoeff[32];
uniform vec2 uGradeCurveRange[32];
uniform vec4 uGradeCurveTone;
uniform vec3 uGradeCurveSplit;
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
vec3 ApplyGrade(vec3 c) {
    if(uGrade==0)return c;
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
    return c;
}
)";
