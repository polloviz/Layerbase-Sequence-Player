#include "Defirefly.h"
#include <Imath/half.h>
#include <algorithm>
#include <array>
#include <cmath>

std::string DefireflySettings::key() const {
    return "fire:" + std::to_string(threshold) + "," + std::to_string(strength) + "," + std::to_string(radius) + (preview ? ",preview" : "");
}

ImagePtr DefireflyImage(const ImagePtr& image, const DefireflySettings& s)
{
    if (!image || !image->valid() || !s.enabled || s.strength <= 0) return image;
    const Image& src = *image;
    const int w=src.width, h=src.height, radius=std::clamp(s.radius,1,4);
    const float threshold=std::clamp(s.threshold,1.1f,100.0f), strength=std::clamp(s.strength,0.0f,1.0f);
    const size_t count=size_t(w)*h;
    auto read = [&](size_t i, int c) {
        if(src.type==PixelType::F32)return reinterpret_cast<const float*>(src.data.data())[i*4+c];
        if(src.type==PixelType::F16) return float(reinterpret_cast<const Imath::half*>(src.data.data())[i*4+c]);
        float v=src.type==PixelType::U8 ? src.data[i*4+c]/255.f : reinterpret_cast<const uint16_t*>(src.data.data())[i*4+c]/65535.f;
        return c==3 ? v : v<=0.04045f ? v/12.92f : std::pow((v+0.055f)/1.055f,2.4f);
    };
    std::vector<float> luminance(count),alpha(count);
    for(size_t i=0;i<count;++i) {
        alpha[i]=read(i,3);
        const float y=0.2126f*read(i,0)+0.7152f*read(i,1)+0.0722f*read(i,2);
        luminance[i]=std::isfinite(y) && alpha[i]>0 ? std::max(y,0.f) : -1.f;
    }
    auto out=std::make_shared<Image>(src);
    auto write = [&](size_t i,int c,float v) {
        if(src.type==PixelType::F32){reinterpret_cast<float*>(out->data.data())[i*4+c]=v;return;}
        if(src.type==PixelType::F16) { reinterpret_cast<Imath::half*>(out->data.data())[i*4+c]=Imath::half(v); return; }
        v=std::clamp(v,0.f,1.f); v=v<=0.0031308f ? v*12.92f : 1.055f*std::pow(v,1.f/2.4f)-0.055f;
        if(src.type==PixelType::U8) out->data[i*4+c]=(uint8_t)std::lround(v*255);
        else reinterpret_cast<uint16_t*>(out->data.data())[i*4+c]=(uint16_t)std::lround(v*65535);
    };
    for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
        const size_t i=size_t(y)*w+x; const float center=luminance[i];
        if(center<0) continue;
        std::array<float,80> neighbors{}; int n=0;
        for(int dy=-radius;dy<=radius;++dy) for(int dx=-radius;dx<=radius;++dx) {
            if((dx==0&&dy==0)||x+dx<0||x+dx>=w||y+dy<0||y+dy>=h) continue;
            size_t j=size_t(y+dy)*w+x+dx;
            // Do not mistake a coverage boundary for an isolated light.
            if(luminance[j]>=0 && std::min(alpha[i],alpha[j])>=0.5f*std::max(alpha[i],alpha[j])) neighbors[n++]=luminance[j];
        }
        bool changed=false;
        if(n>=3) {
            const int q=(n*3)/4;
            std::nth_element(neighbors.begin(),neighbors.begin()+q,neighbors.begin()+n);
            const float limit=std::max(0.0001f,neighbors[q])*threshold;
            if(center>limit) {
                const float scale=1-strength*(1-limit/center);
                for(int c=0;c<3;++c) write(i,c,read(i,c)*scale);
                changed=true;
            }
        }
        if(s.preview) for(int c=0;c<3;++c) write(i,c,changed ? (c==0?1.f:0.f) : read(i,c)*0.25f);
    }
    out->description += s.preview ? " | Defirefly preview" : " | Defirefly";
    return out;
}
