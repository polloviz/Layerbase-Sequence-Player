#pragma once
// Kept in one function for the display pipeline and linear HDR exports.
inline constexpr const char* kGradeGLSL=R"(
uniform int uGrade;
uniform vec4 uGradeBasic; // contrast, pivot, saturation, vibrance
uniform vec4 uGradeTone; // shadows, highlights, blacks, whites (stops)
uniform vec3 uGradeLuma;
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
    return mix(vec3(y),c,sat);
}
)";
