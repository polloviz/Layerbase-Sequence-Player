#include <GL/glew.h>
#include "GLViewer.h"

// Input is the display-referred float picture; output is the same picture on the grid of a
// (2^bits - 1)-level integer output, with the noise added before the rounding. Alpha is never
// dithered. Coverage 0 of the Dither mask gives plain rounding.
static const char* kDitherMain = R"(
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uImage,uFilterMask;
uniform int uFilterMaskMode;
uniform vec4 uMaskRect;     // viewer: image rectangle in framebuffer pixels (w,h > 0); export: unused
uniform float uLevels;
uniform float uAmount;      // LSB of the output depth, 0 = plain rounding
uniform int uMethod;
uniform int uPremult;
uniform uint uSeed;
uniform uint uFrame;
uint hash(uint x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16);
}
float uniform01(ivec2 p, uint salt) {
    uint h = hash(uint(p.x) + hash(uint(p.y) + hash(salt + hash(uSeed + hash(uFrame)))));
    return float(h >> 8) * (1.0 / 16777216.0);
}
float bayer8(ivec2 p) {
    uint k = hash(uSeed + hash(uFrame));
    int x = (p.x + int(k & 7u)) & 7, y = (p.y + int((k >> 3) & 7u)) & 7, xy = x ^ y;
    int v = ((xy & 1) << 5) | ((x & 1) << 4) | ((xy & 2) << 2) | ((x & 2) << 1) | ((xy & 4) >> 1) | ((x & 4) >> 2);
    return (float(v) + 0.5) / 64.0;
}
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 s = texelFetch(uImage, p, 0);
    vec3 c = s.rgb;
    float alpha = s.a;
    if (uPremult != 0) { alpha = clamp(alpha, 0.0, 1.0); c *= alpha; }
    vec2 uv = uMaskRect.z > 0.0 ? vec2((gl_FragCoord.x - uMaskRect.x) / uMaskRect.z, 1.0 - (gl_FragCoord.y - uMaskRect.y) / uMaskRect.w) : vUV;
    float coverage = uFilterMaskMode == 0 ? 1.0 : uFilterMaskMode == 2 ? 0.0 : clamp(texture(uFilterMask, uv).r, 0.0, 1.0);
    vec3 noise = vec3(0.0);
    if (uAmount > 0.0 && coverage > 0.0) {
        if (uMethod == 1) noise = vec3(bayer8(p) - 0.5);
        else noise = vec3(uniform01(p, 11u) + uniform01(p, 23u) - 1.0, uniform01(p, 37u) + uniform01(p, 41u) - 1.0, uniform01(p, 53u) + uniform01(p, 67u) - 1.0);
    }
    c = clamp(c, 0.0, 1.0);
    fragColor = vec4(clamp(floor(c * uLevels + noise * (uAmount * coverage) + 0.5) / uLevels, 0.0, 1.0), alpha);
}
)";

void GLViewer::setDither(const DitherSettings& settings)
{
    m_dither = settings;
    if (!m_dither.active() && !m_ditherSim) releaseDither();
}

void GLViewer::setDitherSimulation(int bits)
{
    m_ditherSim = bits;
    if (!m_dither.active() && !m_ditherSim) releaseDither();
}

void GLViewer::releaseDither()
{
    if (!m_ditherProgram.id && !m_ditherTex && !m_simTex) return;
    releaseProgram(m_ditherProgram);
    for (unsigned* t : { &m_ditherTex, &m_simTex }) if (*t) glDeleteTextures(1, t);
    for (unsigned* f : { &m_ditherFbo, &m_simFbo }) if (*f) glDeleteFramebuffers(1, f);
    m_ditherTex = m_simTex = m_ditherFbo = m_simFbo = 0;
    m_ditherW = m_ditherH = m_simW = m_simH = 0;
}

// A float RGBA target of the given size, created or resized on demand. The previous framebuffer binding is kept.
bool GLViewer::ditherTarget(unsigned& fbo, unsigned& tex, int& tw, int& th, int w, int h)
{
    if (fbo && tw == w && th == h) return true;
    GLint previous = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
    if (!fbo) glGenFramebuffers(1, &fbo);
    if (tex) glDeleteTextures(1, &tex);
    tex = createTexture();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, previous);
    if (!ok) { m_finishingError = "Dither: cannot allocate a float GPU buffer"; tw = th = 0; return false; }
    tw = w; th = h;
    return true;
}

bool GLViewer::ditherPass(unsigned src, int w, int h, int bits, bool useNoise, bool premultiply, const float* maskRect, bool useMask)
{
    if (!m_ditherProgram.id && !buildOcioProgram(m_ditherProgram, nullptr, "Unused", "", kDitherMain, m_finishingError)) return false;
    const unsigned id = m_ditherProgram.id;
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(id);
    glUniform4f(m_ditherProgram.locRect, -1, 1, 1, -1);
    glUniform1i(m_ditherProgram.locImage, 0);
    glUniform1f(glGetUniformLocation(id, "uLevels"), float((1u << bits) - 1u));
    glUniform1f(glGetUniformLocation(id, "uAmount"), useNoise ? m_dither.intensity : 0.0f);
    glUniform1i(glGetUniformLocation(id, "uMethod"), m_dither.method);
    glUniform1i(glGetUniformLocation(id, "uPremult"), premultiply ? 1 : 0);
    glUniform1ui(glGetUniformLocation(id, "uSeed"), (unsigned)m_dither.seed);
    glUniform1ui(glGetUniformLocation(id, "uFrame"), m_dither.animated ? (unsigned)m_sourceFrame : 0u);
    glUniform4f(glGetUniformLocation(id, "uMaskRect"), maskRect ? maskRect[0] : 0.f, maskRect ? maskRect[1] : 0.f, maskRect ? maskRect[2] : 0.f, maskRect ? maskRect[3] : 0.f);
    int maskUnit = 1;
    bindFilterMask(id, "uFilterMask", "uFilterMaskMode", int(MaskTarget::Dither), maskUnit, useNoise && useMask);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, src);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    glUseProgram(0);
    return true;
}
