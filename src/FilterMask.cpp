#include "FilterMask.h"
#include <Imath/half.h>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
bool HasPixels(const ImagePtr& image) {
    if(!image || !image->valid())return false;
    const size_t pixelBytes=4*BytesPerChannel(image->type);
    return size_t(image->width)<=std::numeric_limits<size_t>::max()/size_t(image->height)/pixelBytes &&
        image->data.size()>=size_t(image->width)*image->height*pixelBytes;
}
float Read(const Image& image,size_t pixel,int channel) {
    const size_t at=pixel*4+channel;
    switch(image.type) {
    case PixelType::U8:return image.data[at]/255.f;
    case PixelType::U16:return reinterpret_cast<const uint16_t*>(image.data.data())[at]/65535.f;
    case PixelType::F16:return float(reinterpret_cast<const Imath::half*>(image.data.data())[at]);
    case PixelType::F32:return reinterpret_cast<const float*>(image.data.data())[at];
    }
    return 0;
}
void Write(Image& image,size_t pixel,int channel,float value) {
    const size_t at=pixel*4+channel;
    switch(image.type) {
    case PixelType::U8:image.data[at]=uint8_t(std::lround(std::clamp(value,0.f,1.f)*255));break;
    case PixelType::U16:reinterpret_cast<uint16_t*>(image.data.data())[at]=uint16_t(std::lround(std::clamp(value,0.f,1.f)*65535));break;
    case PixelType::F16:reinterpret_cast<Imath::half*>(image.data.data())[at]=Imath::half(value);break;
    case PixelType::F32:reinterpret_cast<float*>(image.data.data())[at]=value;break;
    }
}
float Coverage(const Image& image,int x,int y) {
    const float value=Read(image,size_t(y)*image.width+x,0);
    return std::isfinite(value)?std::clamp(value,0.f,1.f):0.f;
}
// Separable square dilation/erosion and box feather; edges repeat the border pixel.
void SpatialPass(std::vector<float>& plane,int w,int h,int radius,bool vertical,int operation) {
    if(radius<=0)return;
    std::vector<float> result(plane.size());
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        float value=operation>0?0.f:operation<0?1.f:0.f;
        for(int d=-radius;d<=radius;++d) {
            const int sx=vertical?x:std::clamp(x+d,0,w-1),sy=vertical?std::clamp(y+d,0,h-1):y;
            const float sample=plane[size_t(sy)*w+sx];
            if(operation>0)value=std::max(value,sample);
            else if(operation<0)value=std::min(value,sample);
            else value+=sample;
        }
        result[size_t(y)*w+x]=operation?value:value/float(radius*2+1);
    }
    plane.swap(result);
}
int Radius(float radius,int actual,int full) {
    if(!std::isfinite(radius))return 0;
    return std::clamp(int(std::lround(std::clamp(std::abs(radius),0.f,32.f)*actual/std::max(actual,full))),0,32);
}
}

ImagePtr BuildFilterMask(const ImagePtr& source,const FilterMask& settings,int fallbackWidth,int fallbackHeight) {
    const bool valid=HasPixels(source);
    auto out=std::make_shared<Image>();
    out->width=valid?source->width:std::max(1,fallbackWidth);
    out->height=valid?source->height:std::max(1,fallbackHeight);
    if(valid){out->fullW=source->fullW;out->fullH=source->fullH;}
    out->type=PixelType::F32;out->hasAlpha=true;out->straightAlpha=true;
    out->description="Filter mask coverage";
    const size_t count=size_t(out->width)*out->height;
    out->data.resize(count*4*sizeof(float));
    std::vector<float> plane(count,0);
    const bool parameters=std::isfinite(settings.black)&&std::isfinite(settings.white)&&settings.white>settings.black&&
        std::isfinite(settings.gamma)&&settings.gamma>0&&std::isfinite(settings.strength);
    if(valid && parameters) {
        const bool luma=settings.source==2||settings.source==4;
        for(size_t i=0;i<count;++i) {
            const float raw=luma?.2126f*Read(*source,i,0)+.7152f*Read(*source,i,1)+.0722f*Read(*source,i,2):source->hasAlpha?Read(*source,i,3):1.f;
            if(!std::isfinite(raw))continue; // Invalid samples stay zero even when inverted.
            const double normalized=std::clamp((double(raw)-settings.black)/(double(settings.white)-settings.black),0.0,1.0);
            // Gamma > 1 lifts intermediate coverage, as with a conventional levels control.
            const float value=float(std::pow(normalized,1.0/settings.gamma));
            plane[i]=settings.invert?1-value:value;
        }
        const int operation=settings.expand>0?1:-1;
        SpatialPass(plane,out->width,out->height,Radius(settings.expand,out->width,source->fullWidth()),false,operation);
        SpatialPass(plane,out->width,out->height,Radius(settings.expand,out->height,source->fullHeight()),true,operation);
        SpatialPass(plane,out->width,out->height,Radius(settings.feather,out->width,source->fullWidth()),false,0);
        SpatialPass(plane,out->width,out->height,Radius(settings.feather,out->height,source->fullHeight()),true,0);
        const float strength=std::clamp(settings.strength,0.f,1.f);
        for(float& value:plane)value=std::clamp(value*strength,0.f,1.f);
    }
    auto pixels=reinterpret_cast<float*>(out->data.data());
    for(size_t i=0;i<count;++i){pixels[i*4]=pixels[i*4+1]=pixels[i*4+2]=plane[i];pixels[i*4+3]=1;}
    return out;
}

ImagePtr BlendFilterMask(const ImagePtr& input,const ImagePtr& filtered,const ImagePtr& coverage,int channels) {
    if(input==filtered || !HasPixels(input)||!HasPixels(filtered)||!HasPixels(coverage) ||
       input->width!=filtered->width||input->height!=filtered->height||input->type!=filtered->type)return input;
    std::shared_ptr<Image> out;
    for(int y=0;y<input->height;++y)for(int x=0;x<input->width;++x) {
        const float sx=std::clamp((x+.5f)*coverage->width/input->width-.5f,0.f,float(coverage->width-1));
        const float sy=std::clamp((y+.5f)*coverage->height/input->height-.5f,0.f,float(coverage->height-1));
        const int x0=int(sx),y0=int(sy),x1=std::min(x0+1,coverage->width-1),y1=std::min(y0+1,coverage->height-1);
        const float fx=sx-x0,fy=sy-y0;
        const float top=Coverage(*coverage,x0,y0)*(1-fx)+Coverage(*coverage,x1,y0)*fx;
        const float bottom=Coverage(*coverage,x0,y1)*(1-fx)+Coverage(*coverage,x1,y1)*fx;
        const float weight=top*(1-fy)+bottom*fy;
        if(weight<=0)continue; // Do not evaluate 0 * NaN from an unselected filtered sample.
        if(!out)out=std::make_shared<Image>(*input);
        const size_t i=size_t(y)*input->width+x;
        for(int c=0;c<channels;++c) {
            if(weight>=1)Write(*out,i,c,Read(*filtered,i,c));
            else {
                const double a=Read(*input,i,c),b=Read(*filtered,i,c);
                Write(*out,i,c,float(a*(1.0-weight)+b*weight));
            }
        }
    }
    if(out)out->description=filtered->description+" | Mask";
    return out?ImagePtr(out):input;
}
