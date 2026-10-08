#include "Defirefly.h"
#include <Imath/half.h>
#include <cstdio>
#include <stdexcept>
#include <cmath>
#include <chrono>
void check(bool b,const char* text){if(!b)throw std::runtime_error(text);}
int main(){try {
    auto i=std::make_shared<Image>(); i->width=i->height=7; i->type=PixelType::F16; i->hasAlpha=true;
    i->data.resize(7*7*8); auto p=reinterpret_cast<Imath::half*>(i->data.data());
    for(int k=0;k<49;++k){for(int c=0;c<3;++c)p[k*4+c]=1; p[k*4+3]=0.5f;}
    DefireflySettings f; check(DefireflyImage(i,f)==i,"disabled must not allocate");
    f.enabled=true; check(DefireflyImage(i,f)->data==i->data,"flat field must stay bit identical");
    for(int c=0;c<3;++c)p[24*4+c]=100;
    auto out=DefireflyImage(i,f); auto q=reinterpret_cast<const Imath::half*>(out->data.data());
    check(float(q[24*4])==8,"isolated HDR spike limited by neighborhood");
    for(int k=0;k<49;++k)check(q[k*4+3].bits()==p[k*4+3].bits(),"alpha changed");
    f.strength=0.5f; out=DefireflyImage(i,f); q=reinterpret_cast<const Imath::half*>(out->data.data());
    check(std::abs(float(q[24*4])-54)<0.1,"strength must blend with original");
    f.strength=0; check(DefireflyImage(i,f)==i,"zero strength must bypass"); f.strength=1;
    f.preview=true; out=DefireflyImage(i,f); q=reinterpret_cast<const Imath::half*>(out->data.data());
    check(float(q[24*4])==1 && float(q[24*4+1])==0,"preview must mark the changed pixel"); f.preview=false;
    for(int y=2;y<=4;++y)for(int x=2;x<=4;++x)for(int c=0;c<3;++c)p[(y*7+x)*4+c]=100;
    out=DefireflyImage(i,f); q=reinterpret_cast<const Imath::half*>(out->data.data()); check(float(q[24*4])==100,"coherent highlights must survive");
    p[0]=Imath::half(-2); p[1]=Imath::half(-3); p[2]=Imath::half(-4); p[4]=Imath::half::posInf();
    out=DefireflyImage(i,f); q=reinterpret_cast<const Imath::half*>(out->data.data());
    check(float(q[0])==-2 && q[4].isInfinity(),"negative and nonfinite source values must survive");
    auto full=std::make_shared<Image>();full->width=full->height=7;full->type=PixelType::F32;full->hasAlpha=true;
    full->data.resize(49*16);auto fp=reinterpret_cast<float*>(full->data.data());
    for(int k=0;k<49;++k){for(int c=0;c<3;++c)fp[k*4+c]=70000;fp[k*4+3]=.12345679f;}
    check(DefireflyImage(full,f)->data==full->data,"FLOAT coherent HDR and precise alpha must survive");
    for(int c=0;c<3;++c)fp[24*4+c]=7000000;
    out=DefireflyImage(full,f);auto fq=reinterpret_cast<const float*>(out->data.data());
    check(std::abs(fq[24*4]-560000.f)<1.f&&fq[24*4+3]==.12345679f,"FLOAT filtering must retain range and alpha");
    auto big=std::make_shared<Image>();big->width=1920;big->height=1080;big->type=PixelType::U8;
    big->data.assign(size_t(1920)*1080*4,128); for(size_t n=3;n<big->data.size();n+=4)big->data[n]=255;
    const auto t=std::chrono::steady_clock::now();out=DefireflyImage(big,f);
    check(out->data==big->data,"integer flat field must stay bit identical");
    printf("PASS Defirefly; HD CPU %.1f ms\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}
