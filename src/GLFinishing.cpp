#include <GL/glew.h>
#include "GLViewer.h"

// Input/output are straight RGBA32F in the display domain. Alpha is never filtered.
// Fixed kernels, thresholds and seeds: no frame-dependent normalization or analysis.
static const char* kFinishMain = R"(
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uImage,uFilterMask;
uniform int uFilterMaskMode;
uniform vec2 uFullSize;
uniform int uPass;
uniform vec4 uParams;
uniform vec4 uVignette;
uniform vec2 uCenter;
uniform vec4 uGrain;
uniform vec2 uGrainLuma;
uniform uint uSeed;
uniform uint uFrame;
uniform int uPreview;
const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);
uint hash(uint x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16);
}
float randomAt(ivec2 p, uint salt) {
    uint h = hash(uint(p.x) ^ hash(uint(p.y)) ^ hash(uSeed) ^ hash(uFrame) ^ salt);
    return float(h >> 8) * (1.0 / 16777216.0) - 0.5;
}
float noise(vec2 p, uint salt) {
    ivec2 i = ivec2(floor(p)); vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float smoothNoise = mix(mix(randomAt(i, salt), randomAt(i + ivec2(1,0), salt), f.x),
                            mix(randomAt(i + ivec2(0,1), salt), randomAt(i + ivec2(1,1), salt), f.x), f.y);
    return mix(smoothNoise, randomAt(i, salt), uGrain.z);
}
void main() {
    vec4 s = texture(uImage, vUV);
    float mask=uFilterMaskMode==0?1.0:uFilterMaskMode==2?0.0:clamp(texture(uFilterMask,vUV).r,0.0,1.0);
    if(mask<=0.0){fragColor=s;return;}
    vec3 c = s.rgb;
    if (s.a <= 0.0) { fragColor = vec4(0.0, 0.0, 0.0, s.a); return; }
    if (uPass == 1 || uPass == 2) {
        vec3 sum = c; float weights = 1.0;
        vec3 lo = c, hi = c;
        float maxDifference = 0.0;
        // Two rings for debanding, one for sharpen. Radius in original source pixels.
        int count = uPass == 1 ? 8 : 16;
        for (int i = 0; i < count; ++i) {
            float angle = float(i % 8) * 0.78539816339 + (i >= 8 ? 0.3926990817 : 0.0);
            float radius = uParams.y * (i >= 8 ? 0.5 : 1.0);
            vec2 delta = vec2(cos(angle), sin(angle)) * radius / uFullSize;
            vec4 n = texture(uImage, vUV + delta);
            float diff = max(abs(n.r-c.r), max(abs(n.g-c.g), abs(n.b-c.b)));
            // A transparent neighbour must not introduce hidden RGB or an edge halo.
            float alphaWeight = min(1.0, max(n.a, 0.0) / max(s.a, 0.00001));
            float weight = alphaWeight;
            if (uPass == 2) weight *= 1.0 - smoothstep(uParams.z * 0.5, uParams.z, diff);
            sum += n.rgb * weight; weights += weight;
            if (alphaWeight > 0.5) {
                lo = min(lo, n.rgb); hi = max(hi, n.rgb); maxDifference = max(maxDifference, diff);
            }
        }
        vec3 mean = sum / weights;
        if (uPass == 1) {
            vec3 detail = c - mean;
            float strength = smoothstep(uParams.z, uParams.z + max(0.00001, uParams.z), length(detail));
            vec3 sharpened = c + detail * uParams.x * strength;
            c = mix(sharpened, clamp(sharpened, lo, hi), uParams.w);
        } else {
            float edge = smoothstep(uParams.z, uParams.z * 4.0, maxDifference);
            c = mix(c, mean, uParams.x * (1.0 - edge * uParams.w));
        }
        if (uPreview != 0) c = vec3(0.5) + (c - s.rgb) * 4.0;
    } else {
        if (uVignette.x != 0.0) {
            vec2 pos = abs((vUV - uCenter) * 2.0);
            // Superellipse: 0 is a rectangle, 1 an ellipse following the frame's
            // aspect ratio. Normalize before pow so even large exponents stay finite.
            float distance = max(pos.x, pos.y);
            if (uVignette.w > 0.0 && distance > 0.0) {
                float power = 2.0 / max(uVignette.w, 0.001);
                vec2 unit = pos / distance;
                distance *= pow(pow(unit.x, power) + pow(unit.y, power), 1.0 / power);
            }
            float falloff = smoothstep(uVignette.y, uVignette.y + uVignette.z, distance);
            c *= exp2(uVignette.x * falloff);
        }
        if (uGrain.x > 0.0) {
            vec2 pos = (vUV * uFullSize - 0.5) / uGrain.y;
            float mono = noise(pos, 0x1234567u);
            vec3 chroma = vec3(noise(pos, 0x58ad19u), noise(pos, 0x79fc37u), noise(pos, 0x9571abu));
            float y = clamp(dot(c, LUMA), 0.0, 1.0);
            float distribution = mix(uGrainLuma.x, uGrainLuma.y, y);
            // Approximate the area averaging of subpixel grain in a playback proxy.
            // Without this, 1-pixel grain becomes oversized noisy blocks at 1/4 res.
            vec2 footprint = uFullSize / vec2(textureSize(uImage, 0));
            float coverage = min(1.0, uGrain.y / sqrt(footprint.x * footprint.y));
            c += mix(vec3(mono), chroma, uGrain.w) * (uGrain.x * 2.0 * distribution * coverage);
        }
    }
    fragColor = vec4(mix(s.rgb,c,mask), s.a);
}
)";

void GLViewer::setFinishing(const FinishingSettings& settings, int sourceFrame)
{
    if (m_finishing.active() && !settings.active()) releaseFinishing();
    m_finishing = settings;
    m_sourceFrame = sourceFrame;
}

void GLViewer::releaseFinishing()
{
    releaseProgram(m_finishProgram);
    releaseProgram(m_finishDisplay);
    glDeleteTextures(2, m_finishTex);
    m_finishTex[0] = m_finishTex[1] = 0;
    if (m_finishFbo) glDeleteFramebuffers(1, &m_finishFbo);
    m_finishFbo = 0;
    m_finishW = m_finishH = 0;
    m_finishingError.clear();
}

unsigned GLViewer::finishTexture(const Program& p, unsigned tex, int matte, int alphaMode, bool viewer)
{
    const int w = m_useComp ? m_compW : m_image ? m_image->width : 0;
    const int h = m_useComp ? m_compH : m_image ? m_image->height : 0;
    const int fullW = m_useComp ? m_compFullW : m_image ? m_image->fullWidth() : 0;
    const int fullH = m_useComp ? m_compFullH : m_image ? m_image->fullHeight() : 0;
    if (w <= 0 || h <= 0) return 0;
    if (!m_finishProgram.id && !buildOcioProgram(m_finishProgram, nullptr, "Unused", "", kFinishMain, m_finishingError)) return 0;

    GLint framebuffer, viewport[4], scissor[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_SCISSOR_BOX, scissor);
    const bool clipped = glIsEnabled(GL_SCISSOR_TEST) != 0;
    auto restore = [&] {
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
        if (clipped) glEnable(GL_SCISSOR_TEST);
        glUseProgram(0);
    };
    glDisable(GL_SCISSOR_TEST);
    if (!m_finishFbo) glGenFramebuffers(1, &m_finishFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_finishFbo);
    if (m_finishW != w || m_finishH != h) {
        glDeleteTextures(2, m_finishTex);
        for (auto& t : m_finishTex) {
            t = createTexture();
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                m_finishingError = "Finishing: cannot allocate float GPU buffers";
                m_finishW = m_finishH = 0;
                restore(); return 0;
            }
        }
        m_finishW = w; m_finishH = h;
    }
    glViewport(0, 0, w, h);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_finishTex[0], 0);
    const bool premult = m_premultOut;
    m_premultOut = false;
    drawRawDisplay(p, -1, 1, 1, -1, true, ChannelMode::RGB, true, tex, matte, alphaMode, 0, false);
    m_premultOut = premult;
    int current = 0;
    auto pass = [&](int mode, float amount, float radius, float threshold, float protect, bool preview) {
        const unsigned id = m_finishProgram.id;
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_finishTex[1-current], 0);
        glUseProgram(id);
        glUniform4f(m_finishProgram.locRect, -1, 1, 1, -1);
        glUniform1i(m_finishProgram.locImage, 0);
        glUniform2f(glGetUniformLocation(id, "uFullSize"), (float)fullW, (float)fullH);
        glUniform1i(glGetUniformLocation(id, "uPass"), mode);
        glUniform4f(glGetUniformLocation(id, "uParams"), amount, radius, threshold, protect);
        glUniform1i(glGetUniformLocation(id, "uPreview"), preview ? 1 : 0);
        const auto& f = m_finishing;
        glUniform4f(glGetUniformLocation(id, "uVignette"), f.vignette && mode==3 ? f.vignetteAmount : 0, f.vignetteRadius, f.vignetteSoftness, f.vignetteRoundness);
        glUniform2f(glGetUniformLocation(id, "uCenter"), f.vignetteX, f.vignetteY);
        glUniform4f(glGetUniformLocation(id, "uGrain"), f.grain && mode==4 ? f.grainAmount : 0, f.grainSize, f.grainRoughness, f.grainChroma);
        glUniform2f(glGetUniformLocation(id, "uGrainLuma"), f.grainShadows, f.grainHighlights);
        glUniform1ui(glGetUniformLocation(id, "uSeed"), (unsigned)f.grainSeed);
        glUniform1ui(glGetUniformLocation(id, "uFrame"), f.grainAnimated ? (unsigned)m_sourceFrame : 0);
        int maskUnit=1;bindFilterMask(id,"uFilterMask","uFilterMaskMode",int(MaskTarget::Sharpen)+mode-1,maskUnit,true);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_finishTex[current]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindVertexArray(m_vao);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
        current = 1-current;
    };
    const auto& f = m_finishing;
    const bool apply=(&p!=&m_linearDisplay)&&f.active();
    const bool detail = viewer && f.preview == 1 && f.sharpen;
    const bool difference = viewer && f.preview == 2 && f.deband;
    if (apply && f.sharpen && f.sharpenAmount > 0) pass(1, f.sharpenAmount, f.sharpenRadius, f.sharpenThreshold, f.sharpenProtect, detail);
    if (apply && !detail && f.deband && f.debandAmount > 0) pass(2, f.debandAmount, f.debandRadius, f.debandThreshold, f.debandProtect, difference);
    if (apply && !detail && !difference && f.vignette && f.vignetteAmount != 0) pass(3, 0, 0, 0, 0, false);
    if (apply && !detail && !difference && f.grain && f.grainAmount > 0) pass(4, 0, 0, 0, 0, false);
    restore();
    m_finishingError.clear();
    return m_finishTex[current];
}
