#include "FilterMask.h"
#include <Imath/half.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace {
int checks=0;
void Check(bool condition,const char* message){++checks;if(!condition)throw std::runtime_error(message);}
bool Near(float a,float b,float tolerance=.00001f){return std::abs(a-b)<=tolerance;}
std::shared_ptr<Image> FloatImage(int w,int h,float r=0,float g=0,float b=0,float alpha=1) {
    auto image=std::make_shared<Image>();image->width=w;image->height=h;image->type=PixelType::F32;image->hasAlpha=true;
    image->data.resize(size_t(w)*h*16);auto p=reinterpret_cast<float*>(image->data.data());
    for(int i=0;i<w*h;++i){p[i*4]=r;p[i*4+1]=g;p[i*4+2]=b;p[i*4+3]=alpha;}
    return image;
}
float At(const ImagePtr& image,int pixel,int channel=0){return reinterpret_cast<const float*>(image->data.data())[pixel*4+channel];}
void Set(const std::shared_ptr<Image>& image,int pixel,int channel,float value){reinterpret_cast<float*>(image->data.data())[pixel*4+channel]=value;}
}
int main(){try {
    FilterMask settings;settings.source=1;
    auto input=FloatImage(3,2,8,-2,.25f,.3f);input->fullW=6;input->fullH=4;
    auto mask=BuildFilterMask(input,settings);
    Check(mask->type==PixelType::F32&&mask->fullW==6&&mask->fullH==4,"mask format and original resolution metadata");
    Check(Near(At(mask,0),.3f)&&At(mask,0,3)==1,"source alpha coverage independent of output alpha");
    settings.invert=true;settings.strength=.5f;mask=BuildFilterMask(input,settings);
    Check(Near(At(mask,0),.35f),"invert then strength");
    mask=BuildFilterMask({},settings,3,2);Check(mask->width==3&&mask->height==2&&At(mask,4)==0,"missing mask remains zero when inverted");
    auto broken=FloatImage(2,2);broken->data.resize(1);mask=BuildFilterMask(broken,settings);
    Check(At(mask,0)==0,"truncated storage rejected");
    settings={};settings.source=4;auto red=FloatImage(1,1,1,0,0,0);
    Check(Near(At(BuildFilterMask(red,settings),0),.2126f),"raw luma uses RGB not alpha or a display transform");
    settings.black=.1f;settings.white=.55f;settings.gamma=2;
    auto gray=FloatImage(1,1,.2125f,.2125f,.2125f);
    Check(Near(At(BuildFilterMask(gray,settings),0),.5f),"levels followed by inverse gamma");
    settings.white=settings.black;settings.invert=true;
    Check(At(BuildFilterMask(gray,settings),0)==0,"invalid levels fail closed");
    settings={};settings.source=1;settings.invert=true;
    auto bad=FloatImage(1,1,0,0,0,std::numeric_limits<float>::quiet_NaN());
    Check(At(BuildFilterMask(bad,settings),0)==0,"nonfinite alpha remains zero when inverted");
    auto noAlpha=FloatImage(1,1,0,0,0,0);noAlpha->hasAlpha=false;settings.invert=false;
    Check(At(BuildFilterMask(noAlpha,settings),0)==1,"RGB image has implicit opaque alpha");
    auto point=FloatImage(5,5,0,0,0,0);Set(point,12,3,1);settings.expand=1;
    mask=BuildFilterMask(point,settings);int selected=0;for(int i=0;i<25;++i)selected+=At(mask,i)==1;
    Check(selected==9,"separable one-pixel dilation");
    auto square=FloatImage(5,5,0,0,0,0);for(int y=1;y<=3;++y)for(int x=1;x<=3;++x)Set(square,y*5+x,3,1);
    settings.expand=-1;mask=BuildFilterMask(square,settings);selected=0;for(int i=0;i<25;++i)selected+=At(mask,i)==1;
    Check(selected==1&&At(mask,12)==1,"negative expansion erodes");
    settings.expand=0;settings.feather=1;mask=BuildFilterMask(point,settings);
    Check(Near(At(mask,12),1.f/9)&&Near(At(mask,6),1.f/9)&&At(mask,0)==0,"separable box feather");
    point->fullW=point->fullH=10;settings.feather=0;settings.expand=2;mask=BuildFilterMask(point,settings);
    selected=0;for(int i=0;i<25;++i)selected+=At(mask,i)==1;Check(selected==9,"radius measured in source pixels for proxy masks");
    auto before=FloatImage(4,1,70000,-4,.12345679f,.12345679f),after=FloatImage(4,1,140000,4,.9f,.8f);
    auto coverage=FloatImage(2,1);Set(coverage,1,0,1);
    auto result=BlendFilterMask(before,after,coverage);
    Check(At(result,0)==70000&&At(result,3)==140000&&Near(At(result,1),87500)&&Near(At(result,2),122500),"normalized bilinear resampling preserves HDR");
    Check(Near(At(result,1,1),-2)&&Near(At(result,2,1),2),"negative RGB interpolated without clamp");
    for(int i=0;i<4;++i)Check(std::memcmp(result->data.data()+i*16+12,before->data.data()+i*16+12,4)==0,"F32 alpha preserved byte for byte");
    Check(BlendFilterMask(before,after,{})==before,"missing coverage bypasses without allocation");
    Check(BlendFilterMask(before,before,coverage)==before,"identical image bypasses");
    Check(BlendFilterMask(before,FloatImage(3,1),coverage)==before,"mismatched filtered dimensions bypass safely");
    auto zero=FloatImage(1,1);Set(after,0,0,std::numeric_limits<float>::quiet_NaN());
    Check(BlendFilterMask(before,after,zero)==before,"unselected NaN does not contaminate output");
    Set(zero,0,0,std::numeric_limits<float>::quiet_NaN());Check(BlendFilterMask(before,after,zero)==before,"nonfinite coverage is zero");
    for(PixelType type:{PixelType::U8,PixelType::U16,PixelType::F16}) {
        auto a=std::make_shared<Image>();a->width=a->height=1;a->hasAlpha=true;a->type=type;a->data.resize(4*BytesPerChannel(type));
        auto b=std::make_shared<Image>(*a);
        if(type==PixelType::U8){a->data={0,20,40,71};b->data={200,220,240,9};}
        if(type==PixelType::U16){auto p=reinterpret_cast<uint16_t*>(a->data.data()),q=reinterpret_cast<uint16_t*>(b->data.data());for(int c=0;c<4;++c){p[c]=uint16_t(c*1000);q[c]=uint16_t(50000+c*1000);}}
        if(type==PixelType::F16){auto p=reinterpret_cast<Imath::half*>(a->data.data()),q=reinterpret_cast<Imath::half*>(b->data.data());p[0]=-8;p[1]=40000;p[2]=2;p[3].setBits(0x3555);q[0]=4;q[1]=60000;q[2]=4;q[3]=1;}
        auto half=FloatImage(1,1,.5f,.5f,.5f);auto out=BlendFilterMask(a,b,half);
        const size_t bytes=BytesPerChannel(type);
        Check(out->type==type&&std::memcmp(out->data.data()+3*bytes,a->data.data()+3*bytes,bytes)==0,"original integer/half type and alpha retained");
        if(type==PixelType::U8)Check(out->data[0]==100,"U8 stored RGB interpolation");
        if(type==PixelType::U16)Check(reinterpret_cast<const uint16_t*>(out->data.data())[0]==25000,"U16 stored RGB interpolation");
        if(type==PixelType::F16)Check(float(reinterpret_cast<const Imath::half*>(out->data.data())[0])==-2,"half HDR interpolation");
        settings={};settings.source=1;Check(At(BuildFilterMask(a,settings),0)>0,"mask alpha accepts all pixel types");
        Check(BlendFilterMask(a,before,half)==a,"mismatched filtered type rejected");
    }
    std::printf("PASS filter masks (%d checks)\n",checks);return 0;
}catch(const std::exception& error){std::fprintf(stderr,"FAIL filter masks: %s\n",error.what());return 1;}}
