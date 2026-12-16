// Real OpenGL tests: no mocked shader math. Runs in a hidden Win32 window.
#include <GL/glew.h>
#include <windows.h>
#include <Imath/half.h>
#include "GLViewer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <chrono>
#include <stdexcept>
#include <vector>

void Log(const char*, ...) {} // TextureUploader diagnostic sink for this standalone test.
static int checks = 0;
static void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
    ++checks;
}
static ImagePtr makeImage(const std::function<void(int, int, float*)>& pixel, int w = 64, int h = 64) {
    auto im = std::make_shared<Image>();
    im->width = w; im->height = h; im->type = PixelType::F16; im->hasAlpha = true;
    im->data.resize(size_t(w) * h * 8);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float c[4]; pixel(x, y, c);
        for (int k = 0; k < 4; ++k) {
            const uint16_t b = Imath::half(c[k]).bits();
            std::memcpy(im->data.data() + ((size_t(y)*w+x)*4+k)*2, &b, 2);
        }
    }
    return im;
}
static ImagePtr solid(float r, float g, float b, float a = 1) {
    return makeImage([=](int, int, float* c) { c[0]=r; c[1]=g; c[2]=b; c[3]=a; });
}
static float value(const std::vector<uint8_t>& px, int x, int y, int channel = 0, int w = 64) {
    uint16_t v; std::memcpy(&v, px.data() + ((size_t(y)*w+x)*4+channel)*2, 2); return v/65535.f;
}
static bool closeEnough(float a, float b, float e = 0.002f) { return std::abs(a-b) <= e; }

int main(int argc, char**) {
    const HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSW wc{}; wc.style=CS_OWNDC; wc.lpfnWndProc=DefWindowProcW; wc.hInstance=inst; wc.lpszClassName=L"SPFinishingTests";
    RegisterClassW(&wc);
    HWND win=CreateWindowW(wc.lpszClassName,L"",WS_POPUP,0,0,64,64,nullptr,nullptr,inst,nullptr);
    HDC dc=GetDC(win);
    PIXELFORMATDESCRIPTOR pfd{}; pfd.nSize=sizeof(pfd); pfd.nVersion=1;
    pfd.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER; pfd.iPixelType=PFD_TYPE_RGBA; pfd.cColorBits=32;
    SetPixelFormat(dc,ChoosePixelFormat(dc,&pfd),&pfd);
    HGLRC rc=wglCreateContext(dc); wglMakeCurrent(dc,rc); glewInit();
    while(glGetError()!=GL_NO_ERROR) {}
    GLViewer viewer;
    int code=0;
    try {
        std::string err; require(viewer.init(err,dc,rc),err.c_str());
        std::printf("GPU: %s\n",glGetString(GL_RENDERER));
        FinishingSettings f;
        auto render = [&](ImagePtr image, int frame = 1001, AlphaMode alpha = AlphaMode::Straight, ChannelMode channel = ChannelMode::RGB) {
            viewer.setFinishing(f,frame); viewer.setAlphaMode(alpha);
            std::vector<uint8_t> pixels;
            require(viewer.renderToMemory(image,channel,true,true,pixels),viewer.finishingError().c_str());
            require(glGetError()==GL_NO_ERROR,"OpenGL error after render");
            return pixels;
        };
        auto gray=solid(0.5f,0.5f,0.5f,0.5f);
        const auto base=render(gray);
        f.sharpen=f.deband=f.vignette=f.grain=true;
        f.sharpenAmount=f.debandAmount=f.vignetteAmount=f.grainAmount=0;
        require(render(gray)==base,"zero amount must be an exact bypass");
        f=FinishingSettings{}; f.sharpen=f.deband=true;
        require(render(gray)==base,"spatial filters must preserve a flat field");
        f.grain=true; f.grainAmount=0.15f;
        const auto grain=render(gray,1001);
        require(grain!=base,"grain must affect RGB");
        require(render(gray,1002)!=grain,"animated grain must vary with source frame");
        require(render(gray,1001)==grain,"random seeks must reproduce the same grain");
        require(closeEnough(value(grain,12,20,3),0.5f),"grain must preserve alpha");
        require(value(grain,12,20,0)==value(grain,12,20,1),"monochrome grain must be achromatic");
        f.grainAnimated=false;
        require(render(gray,1001)==render(gray,9999),"fixed grain must ignore frame number");
        const auto fixed=render(gray); f.grainSeed=712;
        require(render(gray)!=fixed,"grain seed must affect the result");
        f.grainChroma=1; const auto chroma=render(gray);
        require(value(chroma,12,20,0)!=value(chroma,12,20,1),"color grain must vary per component");
        f.bypass=true; require(render(gray)==base,"bypass must restore exact input");
        f=FinishingSettings{}; f.vignette=true; f.vignetteAmount=-2;
        f.vignetteRadius=0.4f; f.vignetteSoftness=0.8f;
        f.vignetteRoundness=0;
        const auto rectangle=render(gray);
        require(closeEnough(value(rectangle,55,55),value(rectangle,55,32)),"zero roundness must have straight rectangular contours");
        f.vignetteRoundness=0.5f; const auto rounded=render(gray);
        f.vignetteRoundness=1; const auto ellipse=render(gray);
        require(value(rectangle,55,55)>value(rounded,55,55) && value(rounded,55,55)>value(ellipse,55,55),"roundness must progressively round the corners, including square images");
        require(closeEnough(value(rectangle,55,32),value(ellipse,55,32)),"roundness must preserve the radius on the horizontal axis");
        for (const auto dimensions : {std::pair<int,int>{128,64}, {64,128}}) {
            auto nonSquare=makeImage([](int,int,float* c){ c[0]=c[1]=c[2]=0.5f; c[3]=0.5f; },dimensions.first,dimensions.second);
            f.vignetteRoundness=0; const auto rectWide=render(nonSquare);
            f.vignetteRoundness=1; const auto ellipseWide=render(nonSquare);
            const int x=dimensions.first*7/8, y=dimensions.second*7/8;
            require(value(rectWide,x,y,0,dimensions.first)>value(ellipseWide,x,y,0,dimensions.first),"roundness must affect landscape and portrait images");
            require(closeEnough(value(ellipseWide,x,y,3,dimensions.first),0.5f),"vignette shape must preserve alpha");
        }
        f.vignetteRadius=0.65f; f.vignetteSoftness=0.5f;
        auto vignette=render(gray);
        require(closeEnough(value(vignette,32,32),0.5f),"vignette must preserve center");
        require(value(vignette,0,0)<0.2f,"vignette must darken corners");
        f.vignetteX=f.vignetteY=0;
        require(closeEnough(value(render(gray),0,0),0.5f),"vignette center must be movable");
        f.vignetteX=f.vignetteY=0.5f;
        auto hdr=render(solid(4,2,1));
        require(closeEnough(value(hdr,0,0),1) && closeEnough(value(hdr,0,0,1),0.5f),"HDR must remain float before finishing");
        f=FinishingSettings{}; f.grain=true; f.vignette=true;
        auto straight=render(solid(0.6f,0.4f,0.2f,0.5f));
        auto premult=render(solid(0.3f,0.2f,0.1f,0.5f),1001,AlphaMode::Premultiplied);
        require(straight==premult,"straight and premultiplied alpha must agree");
        viewer.setPremultipliedOutput(true);
        auto premultOut=render(solid(0.6f,0.4f,0.2f,0.5f));
        require(closeEnough(value(premultOut,22,22),value(straight,22,22)*0.5f),"premultiplied export must multiply after finishing");
        viewer.setPremultipliedOutput(false);
        require(closeEnough(value(render(gray,1001,AlphaMode::Straight,ChannelMode::Alpha),0,0),0.5f),"alpha inspection must bypass finishing");
        // The same finishing pipeline must run on the final AOV composite.
        auto compImage=solid(0.6f,0.4f,0.2f,0.5f);
        const auto single=render(compImage);
        require(viewer.setInputTransforms({nullptr},err),"composite input shader");
        CompLayer layer; layer.image=compImage; layer.transform=0; layer.straight=true;
        viewer.setComposite({layer},64,64,64,64);
        std::vector<uint8_t> composite;
        require(viewer.renderCompositeToMemory(ChannelMode::RGB,true,true,composite),"composite finishing render");
        require(composite==single,"single image and equivalent AOV composite must agree");
        // A nonlinear view must transform straight RGB before display compositing.
        auto config=OCIO::Config::CreateRaw();
        auto exponent=OCIO::ExponentTransform::Create();
        const double exponents[4]={2,2,2,1}; exponent->setValue(exponents);
        require(viewer.setProcessor(config->getProcessor(exponent)->getDefaultGPUProcessor(),err),"nonlinear color processor");
        f=FinishingSettings{}; f.sharpen=true;
        require(closeEnough(value(render(gray),32,32),0.25f),"finishing must follow OCIO exactly once");
        require(viewer.setProcessor(nullptr,err),"restore passthrough processor");
        f=FinishingSettings{};
        GradeSettings grade;grade.enabled=true;viewer.setGrade(grade);
        require(render(gray)==base,"neutral grade must be an exact bypass");
        grade.contrast=2;viewer.setGrade(grade);
        require(closeEnough(value(render(solid(.18f,.18f,.18f)),32,32),.18f),"contrast must preserve pivot");
        require(closeEnough(value(render(solid(.09f,.09f,.09f)),32,32),.045f),"contrast in linear light");
        require(viewer.setProcessor(config->getProcessor(exponent)->getDefaultGPUProcessor(),err),"grade view setup");
        require(closeEnough(value(render(solid(.3f,.3f,.3f)),32,32),.25f),"grade must run before nonlinear view");
        auto inputScale=OCIO::MatrixTransform::Create();double scaleM[16]={2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,1};inputScale->setMatrix(scaleM);
        require(viewer.setProcessor(config->getProcessor(exponent)->getDefaultGPUProcessor(),err,config->getProcessor(inputScale)->getDefaultGPUProcessor()),"grade input conversion setup");
        require(closeEnough(value(render(solid(.15f,.15f,.15f)),32,32),.25f),"input conversion must precede grade and view");
        require(viewer.setProcessor(nullptr,err),"grade passthrough");
        grade=GradeSettings{};grade.enabled=true;grade.saturation=0;viewer.setGrade(grade);
        auto desaturated=render(solid(.6f,.2f,.1f,.25f));
        require(closeEnough(value(desaturated,32,32,0),value(desaturated,32,32,2)),"saturation zero must be gray");
        require(closeEnough(value(desaturated,32,32,3),.25f),"grade must preserve alpha");
        ColorManager gradeColor;require(gradeColor.load(ColorManager::DefaultBuiltinUri()),"ACES config for working luminance");
        const auto luma=gradeColor.workingLuma();
        require(luma[0]>.25f&&luma[0]<.30f&&closeEnough(luma[0]+luma[1]+luma[2],1),"ACEScg must use its working primaries for luminance");
        viewer.setGradeLuma(luma);
        auto ap1=render(solid(.6f,.2f,.1f));
        require(closeEnough(value(ap1,32,32),.6f*luma[0]+.2f*luma[1]+.1f*luma[2]),"grade must use the supplied working luminance");
        viewer.setGradeLuma({.2126f,.7152f,.0722f});
        grade.saturation=1;grade.vibrance=1;viewer.setGrade(grade);
        require(render(gray)==base,"vibrance must preserve neutral gray");
        auto vibrant=render(solid(.5f,.4f,.3f));grade.vibrance=0;viewer.setGrade(grade);
        require(value(vibrant,32,32)>value(render(solid(.5f,.4f,.3f)),32,32),"vibrance must enrich low saturation colors");
        for(int zone=0;zone<4;++zone) {
            grade=GradeSettings{};grade.enabled=true;
            float* control[]={&grade.shadows,&grade.highlights,&grade.blacks,&grade.whites};*control[zone]=1;
            const float input=zone==0?.01125f:zone==1?.72f:zone==2?.0007f:8.f;
            // Scale HDR after grading so integer readback does not hide the result.
            double m[16]={.02,0,0,0,0,.02,0,0,0,0,.02,0,0,0,0,1};inputScale->setMatrix(m);
            require(viewer.setProcessor(config->getProcessor(inputScale)->getDefaultGPUProcessor(),err),"tone test scale");
            viewer.setGrade(grade);float changed=value(render(solid(input,input,input)),32,32);
            grade.bypass=true;viewer.setGrade(grade);float original=value(render(solid(input,input,input)),32,32);
            require(changed>original,"tone zone must brighten its range");
        }
        require(viewer.setProcessor(nullptr,err),"curve passthrough");
        grade=GradeSettings{};grade.enabled=grade.curvesEnabled=true;viewer.setGrade(grade);
        require(render(gray)==base,"identity curves exact bypass");
        grade.curves[0].count=4;grade.curves[0].points={{{0,0},{.125f,.2f},{.5f,.55f},{1,1}}};
        const auto coeff=BuildGradeCurves(grade);
        float previous=-1;
        for(int i=0;i<=1000;++i){float y=EvaluateGradeCurve(coeff,0,i/1000.f);require(y>=previous&&y<=1,"monotone curve cannot oscillate or overshoot");previous=y;}
        viewer.setGrade(grade);auto curved=render(solid(.18f,.18f,.18f,.25f));
        require(closeEnough(value(curved,32,32),.18f*(std::exp2(1.6f)-1),.003f),"GPU curve passes control points in log domain");
        require(closeEnough(value(curved,32,32,3),.25f),"curves preserve alpha");
        grade.curves[1]=grade.curves[0];grade.curves[0]=GradeCurve{};viewer.setGrade(grade);
        auto redCurve=render(solid(.18f,.18f,.18f));
        require(value(redCurve,32,32)>value(redCurve,32,32,1)&&closeEnough(value(redCurve,32,32,1),.18f),"RGB curve must affect only selected component");
        viewer.setImage(solid(128,-.1f,.18f,.5f));viewer.setAlphaMode(AlphaMode::Straight);std::vector<float> curveHdr;
        require(viewer.renderFloatToMemory(false,curveHdr)&&std::isfinite(curveHdr[0])&&curveHdr[0]>45.9f&&curveHdr[1]<0,"curves extend HDR and negative values without 0..1 clipping");
        grade.curves={};grade.curveTone={1,1,1,1};viewer.setGrade(grade);
        require(closeEnough(value(render(solid(.18f,.18f,.18f)),32,32),.36f),"parametric weights sum to one stop");
        grade.bypass=true;viewer.setGrade(grade);require(render(gray)==base,"grade bypass includes curves");
        grade=GradeSettings{};grade.enabled=grade.mixerEnabled=true;viewer.setGrade(grade);
        require(render(gray)==base,"neutral mixer exact bypass");
        grade.mixer[0].hue=45;
        auto gradeFloat=[&](ImagePtr image) {
            viewer.setGrade(grade);viewer.setImage(image);viewer.setAlphaMode(AlphaMode::Straight);viewer.setFinishing(FinishingSettings{},1001);
            std::vector<float> result;require(viewer.renderFloatToMemory(false,result),"advanced grade float render");return result;
        };
        auto mixed=gradeFloat(solid(.8f,.1f,.1f,.25f));
        const float originalY=.7998046875f*.2126f+.0999755859375f*(.7152f+.0722f);
        require(closeEnough(mixed[0]*.2126f+mixed[1]*.7152f+mixed[2]*.0722f,originalY,.00001f),"mixer hue must preserve working luminance");
        require(mixed[1]>.1f&&mixed[3]==.25f,"hue rotates selected reds and preserves alpha");
        const auto overlapBefore=gradeFloat(solid(.8f,.275f,.1f));
        grade.mixer[1].luminance=.0001f;const auto overlapAfter=gradeFloat(solid(.8f,.275f,.1f));
        for(int c=0;c<3;++c)require(closeEnough(overlapBefore[c],overlapAfter[c],.0001f),"activating an overlapping family must not jump or attenuate hue");
        grade.mixer[1]=GradeMixerBand{};
        require(render(gray)==base,"active mixer protects neutral pixels");
        auto blue=gradeFloat(solid(.1f,.1f,.8f));require(closeEnough(blue[2],.8f),"red family must not change blue");
        grade.mixer[0].hue=0;grade.mixer[0].saturation=-100;
        mixed=gradeFloat(solid(.8f,.1f,.1f));require(closeEnough(mixed[0],mixed[1],.00001f)&&closeEnough(mixed[1],mixed[2],.00001f),"minus 100 saturation removes selected chroma");
        grade.mixer[0].saturation=-30;
        const auto redLeft=gradeFloat(solid(.8f,.1001f,.1f)),redRight=gradeFloat(solid(.8f,.1f,.1001f));
        require(closeEnough(redLeft[0],redRight[0],.0002f)&&closeEnough(redLeft[1],redRight[1],.0002f),"mixer hue selection wraps continuously around red");
        grade.mixer[0].saturation=0;grade.mixer[0].luminance=1;
        mixed=gradeFloat(solid(8,1,1));require(closeEnough(mixed[0],16)&&closeEnough(mixed[1],2),"mixer luminance retains HDR range");
        auto neg=gradeFloat(solid(-2,-3,-4));require(neg[0]==-2&&neg[1]==-3&&neg[2]==-4,"mixer protects nonpositive luminance");
        grade=GradeSettings{};grade.enabled=grade.whiteBalanceEnabled=true;viewer.setGrade(grade);
        grade.textureEnabled=grade.clarityEnabled=true;
        require(gradeFloat(gray)[0]==.5f,"texture and clarity preserve flat fields");
        auto detailEdge=makeImage([](int x,int,float* c){c[0]=c[1]=c[2]=x<32?.2f:.8f;c[3]=.5f;});
        grade.textureProtect=grade.clarityProtect=0;
        auto detailed=gradeFloat(detailEdge);require(detailed[(32*64+32)*4]>.8f,"local detail increases edge contrast");
        grade.textureProtect=grade.clarityProtect=1;
        auto protectedDetail=gradeFloat(detailEdge);require(closeEnough(protectedDetail[(32*64+32)*4],.8f),"detail protection limits edge halos");
        require(protectedDetail[(32*64+32)*4+3]==.5f,"detail keeps alpha unchanged");
        grade.textureProtect=grade.clarityProtect=0;grade.textureAmount=grade.clarityAmount=-1;
        auto softened=gradeFloat(detailEdge);require(softened[(32*64+32)*4]<.8f,"negative texture/clarity softens local contrast");
        auto negativeDetail=gradeFloat(solid(-2,-3,-4));require(negativeDetail[0]==-2&&negativeDetail[2]==-4,"spatial grade preserves nonpositive luminance");
        grade=GradeSettings{};grade.enabled=grade.whiteBalanceEnabled=true;viewer.setGrade(grade);
        grade.selectiveEnabled=true;grade.selectiveEV=1;grade.selectHue=0;grade.selectHueWidth=20;
        auto selectedRed=gradeFloat(solid(.8f,.1f,.1f,.5f));
        require(closeEnough(selectedRed[0],1.6f)&&selectedRed[3]==.5f,"selective correction targets red and preserves alpha");
        auto unselectedBlue=gradeFloat(solid(.1f,.1f,.8f));require(closeEnough(unselectedBlue[2],.8f),"selective correction leaves other hues unchanged");
        grade.selectivePreview=true;auto previewExport=gradeFloat(solid(.8f,.1f,.1f,.5f));
        require(previewExport==selectedRed,"selection preview must never leak into export");
        viewer.draw(64,64,0,0,64,64,1,0,0,ChannelMode::RGB);float maskPixel[4];glReadPixels(32,32,1,1,GL_RGBA,GL_FLOAT,maskPixel);
        require(maskPixel[0]>.99f&&maskPixel[1]>.99f&&maskPixel[2]>.99f,"selection preview shows coverage in viewer");
        grade=GradeSettings{};grade.enabled=grade.whiteBalanceEnabled=true;viewer.setGrade(grade);
        require(render(gray)==base,"neutral white balance exact bypass");
        grade.temperature=1;auto warm=gradeFloat(solid(.25f,.25f,.25f,.5f));
        require(warm[0]>warm[2]&&closeEnough(warm[0]*.2126f+warm[1]*.7152f+warm[2]*.0722f,.25f),"warm balance preserves neutral luminance");
        require(warm[3]==.5f,"white balance preserves alpha");
        grade.temperature=0;grade.neutralGain={2,1,.5f};auto neutralized=gradeFloat(solid(.125f,.25f,.5f));
        require(neutralized[0]==neutralized[1]&&neutralized[1]==neutralized[2],"neutral sample gains equalize RGB");
        auto wbHdr=gradeFloat(solid(128,-2,8));require(wbHdr[0]==256&&wbHdr[1]==-2&&wbHdr[2]==4,"white balance retains negative/HDR");
        grade=GradeSettings{};grade.enabled=grade.wheelsEnabled=true;viewer.setGrade(grade);
        require(render(gray)==base,"neutral wheels exact bypass");
        grade.wheels[0]={0,.3f,0};
        auto tinted=gradeFloat(solid(.18f,.18f,.18f,.25f));
        require(tinted[0]>tinted[1]&&closeEnough(tinted[0]*.2126f+tinted[1]*.7152f+tinted[2]*.0722f,.18f,.0001f),"global tint must preserve working luminance");
        require(tinted[3]==.25f,"wheels must preserve alpha");
        grade.wheels[0].hue=360;auto hue360=gradeFloat(solid(.18f,.18f,.18f,.25f));
        require(hue360==tinted,"wheel hue wraps exactly at 360 degrees");
        auto blackWheel=gradeFloat(solid(0,0,0));require(blackWheel[0]==0&&blackWheel[1]==0&&blackWheel[2]==0,"wheels must not tint black");
        for(int zone=1;zone<4;++zone) {
            grade.wheels={};grade.wheels[zone]={0,.5f,0};
            const float light=zone==1?.001f:zone==2?.18f:8;
            auto inside=gradeFloat(solid(light,light,light));
            require(inside[0]>inside[1],"tonal wheel affects selected exposure zone");
            auto outside=gradeFloat(solid(zone==1?8:.001f,zone==1?8:.001f,zone==1?8:.001f));
            require(outside[0]==outside[1]&&outside[1]==outside[2],"tonal wheel leaves distant zones unchanged");
        }
        grade.wheels={};grade.wheels[1]={0,.3f,0};grade.wheelBalance=0;
        auto balanced=gradeFloat(solid(.18f,.18f,.18f));grade.wheelBalance=2;
        auto shiftedBalance=gradeFloat(solid(.18f,.18f,.18f));
        require(shiftedBalance[0]>balanced[0],"positive balance extends shadow range");
        grade.wheelBalance=0;grade.wheelBlend=4;
        for(float light:{.001f,.01f,.18f,2.f,16.f}) {
            grade.wheels={};grade.wheels[0]={225,.2f,.5f};auto global=gradeFloat(solid(light,light,light));
            grade.wheels[0]={};for(int i=1;i<4;++i)grade.wheels[i]={225,.2f,.5f};auto zones=gradeFloat(solid(light,light,light));
            for(int c=0;c<3;++c)require(closeEnough(global[c],zones[c],.00001f*std::max(light,1.f)),"tonal wheel weights must form a continuous partition of unity");
        }
        grade.wheels={};grade.wheels[0]={25,.5f,1};
        auto wheelHdr=gradeFloat(solid(16,16,16));require(wheelHdr[0]>16&&std::isfinite(wheelHdr[0]),"wheels retain HDR rather than clipping");
        neg=gradeFloat(solid(-2,-3,-4));require(neg[0]==-4&&neg[1]==-6&&neg[2]==-8,"wheel exposure preserves negative values without chromatic tint");
        grade.bypass=true;viewer.setGrade(grade);require(render(gray)==base,"whole grade bypass must include wheels");
        viewer.setGrade(GradeSettings{});require(viewer.setProcessor(nullptr,err),"reset grade pipeline");
        f=FinishingSettings{};viewer.setFinishing(f,1001);viewer.setImage(solid(8,-2,.25f,.5f));viewer.setAlphaMode(AlphaMode::Straight);
        std::vector<float> floats;
        require(viewer.renderFloatToMemory(false,floats),"float display readback");
        require(closeEnough(floats[0],8)&&closeEnough(floats[1],-2)&&closeEnough(floats[3],.5f),"float output must preserve HDR/negative/alpha");
        require(viewer.setLinearExportProcessor(nullptr,err),"linear export shader");
        f.vignette=true;viewer.setFinishing(f,1001);viewer.setExposure(1);
        require(viewer.renderFloatToMemory(true,floats),"linear readback");
        require(closeEnough(floats[0],16)&&closeEnough(floats[1],-4)&&closeEnough(floats[3],.5f),"linear export must include exposure and exclude display finishing");
        viewer.setExposure(0);viewer.releaseLinearExport();f=FinishingSettings{};
        f.sharpen=true;
        auto transparent=render(solid(8,4,2,0));
        require(value(transparent,22,22)==0 && value(transparent,22,22,3)==0,"fully transparent pixels must stay transparent");
        f=FinishingSettings{};
        auto edge=makeImage([](int x,int,float* c){ c[0]=c[1]=c[2]=x<32?0.2f:0.8f; c[3]=1; });
        auto edgeBase=render(edge); f.sharpen=true; f.sharpenProtect=0;
        auto sharp=render(edge);
        require(value(sharp,32,32)>value(edgeBase,32,32),"sharpen must increase edge contrast");
        f.sharpenProtect=1; sharp=render(edge);
        require(closeEnough(value(sharp,32,32),value(edgeBase,32,32)),"edge protection must limit overshoot");
        f=FinishingSettings{}; f.deband=true;
        require(render(edge)==edgeBase,"deband must preserve a strong edge");
        auto ramp=makeImage([](int x,int,float* c){ c[0]=c[1]=c[2]=0.4f+float(x/8)*0.008f; c[3]=1; });
        f.deband=false; auto rampBase=render(ramp); f.deband=true; auto smooth=render(ramp);
        require(value(smooth,8,32)-value(smooth,7,32)<value(rampBase,8,32)-value(rampBase,7,32),"deband must reduce gradient steps");
        f.preview=2; require(render(ramp)==smooth,"difference preview must not leak into exports");
        // Common masks: independent targets, alpha preservation, fail-closed missing coverage.
        std::array<ImagePtr,FilterMaskCount> masks{};std::array<bool,FilterMaskCount> active{};
        auto mask=[&](MaskTarget target,ImagePtr im,int preview=-1){masks[int(target)]=im;active[int(target)]=true;viewer.setFilterMasks(masks,active,preview);};
        auto clearMasks=[&]{masks={};active={};viewer.setFilterMasks(masks,active);};
        f=FinishingSettings{};grade=GradeSettings{};grade.enabled=true;grade.whiteBalanceEnabled=true;grade.neutralGain={1.5f,1,1};viewer.setGrade(grade);
        auto fullGrade=render(gray);mask(MaskTarget::Grade,solid(0,0,0));require(render(gray)==base,"zero grade mask bypass");
        mask(MaskTarget::Grade,solid(.5f,.5f,.5f));auto halfGrade=render(gray);
        require(closeEnough(value(halfGrade,10,10),(value(base,10,10)+value(fullGrade,10,10))*.5f),"fractional point grade coverage");
        require(value(halfGrade,10,10,3)==value(base,10,10,3),"grade mask preserves alpha");
        mask(MaskTarget::Grade,nullptr);require(render(gray)==base,"missing grade mask bypass");
        mask(MaskTarget::Grade,solid(1,1,1));require(render(gray)==fullGrade,"full grade coverage");clearMasks();
        grade=GradeSettings{};grade.enabled=true;grade.textureEnabled=true;grade.textureProtect=0;viewer.setGrade(grade);
        const auto textureFull=render(edge);mask(MaskTarget::Texture,solid(0,0,0));require(render(edge)==edgeBase,"zero texture mask bypass");
        mask(MaskTarget::Texture,solid(.5f,.5f,.5f));auto textureHalf=render(edge);require(closeEnough(value(textureHalf,32,32),(value(textureFull,32,32)+value(edgeBase,32,32))*.5f),"texture coverage blends RGB");
        grade.clarityEnabled=true;grade.clarityProtect=0;viewer.setGrade(grade);mask(MaskTarget::Clarity,solid(0,0,0));require(render(edge)==textureHalf,"distinct simultaneous detail masks");
        clearMasks();grade.textureEnabled=false;viewer.setGrade(grade);auto clarityFull=render(edge);
        mask(MaskTarget::Clarity,solid(1,1,1));require(render(edge)==clarityFull,"full clarity mask");
        mask(MaskTarget::Clarity,nullptr);require(render(edge)==edgeBase,"missing clarity mask");clearMasks();viewer.setGrade(GradeSettings{});
        for(int effect=0;effect<4;++effect) {
            auto source=effect==1?ramp:edge;f=FinishingSettings{};auto original=render(source);
            f.sharpen=effect==0;f.sharpenProtect=0;f.deband=effect==1;f.vignette=effect==2;f.grain=effect==3;
            auto full=render(source);auto target=MaskTarget(int(MaskTarget::Sharpen)+effect);
            require(full!=original,"finishing fixture must exercise effect");
            mask(target,solid(0,0,0));require(render(source)==original,"zero finishing mask bypass");
            mask(target,nullptr);require(render(source)==original,"missing finishing mask bypass");
            mask(target,solid(1,1,1),int(target));require(render(source)==full,"full finishing mask and preview excluded from export");
            mask(target,solid(.5f,.5f,.5f));auto half=render(source);
            for(int x:{1,8,31,32,48,62}){require(closeEnough(value(half,x,32),(value(full,x,32)+value(original,x,32))*.5f),"fractional finishing mask");require(value(half,x,32,3)==value(original,x,32,3),"finishing mask alpha");}
            clearMasks();
        }
        f=FinishingSettings{};
        ViewerBackground bg; bg.mode=1; viewer.setBackground(bg,nullptr);
        require(render(gray)==base,"background must not leak into exports");
        viewer.setImage(gray); viewer.setAlphaMode(AlphaMode::Straight);
        unsigned target, fb; glGenTextures(1,&target); glBindTexture(GL_TEXTURE_2D,target);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16,64,64,0,GL_RGBA,GL_UNSIGNED_SHORT,nullptr);
        glGenFramebuffers(1,&fb); glBindFramebuffer(GL_FRAMEBUFFER,fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);
        auto screen = [&] {
            glBindFramebuffer(GL_FRAMEBUFFER,fb);
            viewer.draw(64,64,0,0,64,64,1,0,0,ChannelMode::RGB);
            std::vector<uint8_t> pixels(64*64*8);
            glReadPixels(0,0,64,64,GL_RGBA,GL_UNSIGNED_SHORT,pixels.data());
            require(glGetError()==GL_NO_ERROR,"OpenGL error in viewer");
            return pixels;
        };
        mask(MaskTarget::Grade,solid(.25f,.25f,.25f),int(MaskTarget::Grade));
        require(closeEnough(value(screen(),32,32),.25f),"common coverage preview bypasses view and background");
        require(render(gray)==base,"common preview excluded from export");clearMasks();
        require(closeEnough(value(screen(),32,32),0.75f),"white background must composite in display space");
        bg.mode=3; viewer.setBackground(bg,nullptr); auto checker=screen();
        require(!closeEnough(value(checker,4,4),value(checker,20,4)),"checkerboard must alternate");
        bg.mode=2; bg.color[0]=1; bg.color[1]=bg.color[2]=0; viewer.setBackground(bg,nullptr);
        auto color=screen(); require(closeEnough(value(color,32,32),0.75f)&&closeEnough(value(color,32,32,1),0.25f),"custom background color");
        bg.mode=4; viewer.setBackground(bg,solid(0,1,0)); auto reference=screen();
        require(closeEnough(value(reference,32,32,1),0.75f),"reference image background");
        f.grain=true; viewer.setFinishing(f,1001);
        auto finishedScreen=screen(); require(finishedScreen!=reference,"finishing must render into the original viewer framebuffer");
        require(viewer.setProcessorB(nullptr,err),"comparison B shader");
        viewer.setCompare(solid(0.25f,0.25f,0.25f),CompareMode::Toggle,0.5f,true,1,AlphaMode::Straight);
        auto bScreen=screen();
        require(closeEnough(value(bScreen,10,10),0.25f) && value(bScreen,10,10)==value(bScreen,24,24),"comparison B must exclude A finishing");
        viewer.releaseCompare();
        viewer.setBackground(bg,nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER,0); glDeleteFramebuffers(1,&fb); glDeleteTextures(1,&target);
        // Reframe uses the same output-to-source transform for display and captures.
        viewer.setBackground(ViewerBackground{},nullptr);f=FinishingSettings{};viewer.setFinishing(f,0);
        ReframeSettings framing;framing.enabled=true;viewer.setReframe(framing);
        require(render(gray)==base,"identity reframe preserves alpha and color");
        auto coordinates=makeImage([](int x,int y,float* c){c[0]=x/64.f;c[1]=y/64.f;c[2]=2;c[3]=.5f;});
        framing.width=framing.height=.5f;viewer.setReframe(framing);viewer.setImage(coordinates);
        std::vector<float> crop;require(viewer.renderFloatToMemory(false,crop),"reframe float crop");
        require(crop.size()==32*32*4&&closeEnough(crop[0],16/64.f,.00001f)&&closeEnough(crop[1],16/64.f,.00001f)&&crop[2]==2&&crop[3]==.5f,"crop coordinates dimensions HDR alpha");
        framing.rotation=90;viewer.setReframe(framing);require(viewer.renderFloatToMemory(false,crop),"rotated crop");
        require(closeEnough(crop[0],47/64.f,.00001f)&&closeEnough(crop[1],16/64.f,.00001f),"90 degree output mapping");
        framing.centerX=-2;framing.border=0;viewer.setReframe(framing);require(viewer.renderFloatToMemory(false,crop),"outside transparent");require(crop[0]==0&&crop[3]==0,"transparent border");
        framing.border=1;viewer.setReframe(framing);require(viewer.renderFloatToMemory(false,crop),"outside black");require(crop[0]==0&&crop[3]==1,"opaque black border");
        framing.border=2;viewer.setReframe(framing);require(viewer.renderFloatToMemory(false,crop),"outside extended");require(crop[0]==0&&crop[3]==.5f,"extended edge alpha");
        framing=ReframeSettings{};framing.enabled=true;framing.centerX+=.5f/64;viewer.setReframe(framing);
        auto alphaEdge=makeImage([](int x,int,float* c){c[0]=x<32?0:100;c[1]=0;c[2]=x<32?2:0;c[3]=x<32?1:0;});viewer.setImage(alphaEdge);
        require(viewer.renderFloatToMemory(false,crop),"fractional alpha edge");
        require(crop[31*4]==0&&crop[31*4+2]==2&&closeEnough(crop[31*4+3],.5f,.00001f),"premultiplied interpolation excludes hidden RGB");
        framing.outputWidth=20;framing.outputHeight=12;viewer.setReframe(framing);require(viewer.setLinearExportProcessor(nullptr,err),"reframe linear program");
        require(viewer.renderFloatToMemory(true,crop)&&crop.size()==20*12*4,"explicit linear output size");viewer.releaseLinearExport();
        viewer.setReframe(ReframeSettings{});
        // Portrait presets crop a square sideways, without adding empty rows.
        framing=ReframeSettings{};framing.enabled=true;framing.fitAspect(9.f/16,64,64);
        require(framing.width==9.f/16&&framing.height==1,"portrait preset fills source height");
        auto opaqueCoordinates=makeImage([](int x,int y,float* c){c[0]=x/64.f;c[1]=y/64.f;c[2]=.25f;c[3]=1;});
        viewer.setImage(opaqueCoordinates);viewer.setReframe(framing);
        require(viewer.renderFloatToMemory(false,crop)&&crop.size()==36*64*4,"portrait output dimensions");
        for(size_t i=3;i<crop.size();i+=4)require(crop[i]==1,"portrait crop has no transparent bars");
        require(closeEnough(crop[0],14/64.f)&&closeEnough(crop[1],0)&&closeEnough(crop[(63*36)*4+1],63/64.f),"portrait cuts sides and keeps full height");
        framing.fitAspect(16.f/9,64,64);require(framing.width==1&&framing.height==9.f/16,"landscape preset fills source width");
        framing.fitAspect(9.f/16,64,128);require(framing.width==1&&closeEnough(framing.height,8.f/9),"preset adapts to taller source");
        framing.fitAspect(9.f/16,64,64);framing.rotation=-17;framing.scale=1.3f;framing.centerX=.45f;framing.centerY=.55f;
        viewer.setReframe(framing,true,true);
        require(viewer.renderFloatToMemory(false,crop)&&crop.size()==36*64*4,"editor mode never changes export framing");
        viewer.draw(64,64,0,0,64,64,1,0,0,ChannelMode::RGB);
        std::vector<unsigned char> editor(64*64*4);glReadPixels(0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,editor.data());
        for(int y=16;y<=48;y+=16)for(int x=6;x<=30;x+=12)for(int k=0;k<3;++k)
            require(closeEnough(editor[((63-y)*64+x+14)*4+k]/255.f,crop[(y*36+x)*4+k],.008f),"fixed editor gate matches rotated/scaled/translated export");
        viewer.setReframe(framing);std::vector<float> preview;
        require(viewer.renderFloatToMemory(false,preview)&&preview==crop,"editor and output export are identical");
        viewer.setReframe(ReframeSettings{});
        // Output dithering: float picture rounded to the integers of the output, with noise first.
        {
            clearMasks(); viewer.setGrade(GradeSettings{}); viewer.setReframe(ReframeSettings{}); f=FinishingSettings{}; viewer.setFinishing(f,1001);
            constexpr int W=256,H=32;
            auto truth=[](int x){return float(Imath::half(0.3f+x*0.00002f));};   // 1.3 steps of 8 bit over the width
            auto gradient=makeImage([&](int x,int,float* c){c[0]=c[1]=c[2]=truth(x);c[3]=1;},W,H);
            DitherSettings d; viewer.setDither(d);
            auto grab=[&](int frame,bool sixteen,int bits){
                viewer.setFinishing(f,frame); viewer.setAlphaMode(AlphaMode::Straight);
                std::vector<uint8_t> out; require(viewer.renderToMemory(gradient,ChannelMode::RGB,sixteen,true,out,bits),viewer.finishingError().c_str());
                require(glGetError()==GL_NO_ERROR,"OpenGL error after dithered render"); return out;
            };
            auto sample=[&](const std::vector<uint8_t>& px,int x,int y,int c,bool sixteen){
                if(sixteen){uint16_t v;std::memcpy(&v,px.data()+((size_t(y)*W+x)*4+c)*2,2);return v/65535.0;}
                return px[(size_t(y)*W+x)*4+c]/255.0;};
            // Mean absolute error of the 16-column block averages against the exact float values.
            auto blockError=[&](const std::vector<uint8_t>& px,bool sixteen){
                double sum=0;int n=0;
                for(int b=0;b<W/16;++b){double mean=0,exact=0;
                    for(int y=0;y<H;++y)for(int x=b*16;x<b*16+16;++x){mean+=sample(px,x,y,1,sixteen);exact+=truth(x);}
                    sum+=std::abs(mean-exact)/(16.0*H);++n;}
                return sum/n;};
            const auto plain8=grab(1001,false,8);
            const double plainError=blockError(plain8,false);
            for(int method=0;method<2;++method){
                d=DitherSettings{};d.enabled=true;d.method=method;viewer.setDither(d);
                const auto dithered=grab(1001,false,8);
                require(dithered!=plain8,"dither must change the rounding");
                require(blockError(dithered,false)<plainError*0.5,"dither must bring block averages closer to the float value (8 bit)");
                require(grab(1001,false,8)==dithered,"dither must reproduce the same pixels");
                for(size_t i=3;i<dithered.size();i+=4)require(dithered[i]==plain8[i],"dither must not touch alpha");
                require(grab(1002,false,8)==dithered,"static dither must be the same on every frame");
                d.animated=true;viewer.setDither(d);
                const auto frame1=grab(1001,false,8),frame2=grab(1002,false,8);
                require(frame1!=frame2&&grab(1002,false,8)==frame2,"animated dither must change with the source frame and repeat on a seek");
                require(blockError(frame2,false)<plainError*0.5,"animated dither must also converge");
                d.animated=false;d.seed=7;viewer.setDither(d);
                require(grab(1001,false,8)!=dithered,"the seed must change the pattern");
                d.seed=1;d.intensity=0;viewer.setDither(d);
                require(grab(1001,false,8)==plain8,"zero intensity must be plain rounding");
                d.intensity=1;d.enabled=false;viewer.setDither(d);
                require(grab(1001,false,8)==plain8,"disabled dither must be plain rounding");
            }
            // 10-bit target in a 16-bit buffer: every value sits on the 10-bit grid, and the averages converge.
            const auto plain16=grab(1001,true,0);
            d=DitherSettings{};d.enabled=true;viewer.setDither(d);
            const auto ten=grab(1001,true,10);
            for(int x=0;x<W;x+=7){const double k=sample(ten,x,3,1,true)*1023.0;require(std::abs(k-std::round(k))<0.02,"10-bit dither must land on the 10-bit grid");}
            require(blockError(ten,true)<blockError(plain16,true)+0.0005,"16-bit buffer without dither must stay precise");
            // Float outputs: no dither on scene-linear, or on EXR-style readback (no depth given).
            std::vector<float> floatPlain,floatLinear;
            d.enabled=false;viewer.setDither(d);require(viewer.renderFloatToMemory(false,floatPlain),"float render");
            d.enabled=true;viewer.setDither(d);
            std::vector<float> floatDithered;require(viewer.renderFloatToMemory(false,floatDithered)&&floatDithered==floatPlain,"float output without depth must be untouched");
            require(viewer.renderFloatToMemory(false,floatDithered,16)&&floatDithered!=floatPlain,"16-bit float readback must be dithered when asked");
            for(size_t i=3;i<floatDithered.size();i+=4)require(floatDithered[i]==floatPlain[i],"dither must not touch alpha (float readback)");
            for(size_t i=0;i<floatDithered.size();i+=97){const double k=floatDithered[i]*65535.0;require(std::abs(k-std::round(k))<0.01,"values must sit on the 16-bit grid");}
            // Folding alpha first: color*alpha is what gets rounded.
            auto half=makeImage([&](int x,int,float* c){c[0]=c[1]=c[2]=truth(x);c[3]=0.5f;},W,H);
            viewer.setAlphaMode(AlphaMode::Straight);viewer.setImage(half);
            std::vector<float> folded;require(viewer.renderFloatToMemory(false,folded,16,true),"folded render");
            require(std::abs(folded[(size_t(5)*W+100)*4]-truth(100)*0.5f)<0.001f&&folded[(size_t(5)*W+100)*4+3]==0.5f,"premultiplied dither output keeps color*alpha and alpha");
            viewer.setImage(gradient);
            // Dither mask: coverage 0 gives plain rounding, coverage 1 the dithered result.
            d.enabled=true;viewer.setDither(d);
            auto halfMask=makeImage([&](int x,int,float* c){c[0]=c[1]=c[2]=x<W/2?0.f:1.f;c[3]=1;},W,H);
            mask(MaskTarget::Dither,halfMask);
            const auto masked=grab(1001,false,8);const auto full=[&]{clearMasks();return grab(1001,false,8);}();
            bool leftPlain=true;
            for(int y=0;y<H;++y)for(int x=0;x<W/2-1;++x)for(int c=0;c<3;++c)if(masked[(size_t(y)*W+x)*4+c]!=plain8[(size_t(y)*W+x)*4+c])leftPlain=false;
            require(leftPlain,"dither mask coverage 0 must be plain rounding");
            for(int y=0;y<H;++y)for(int x=W/2+2;x<W;++x)require(masked[(size_t(y)*W+x)*4+1]==full[(size_t(y)*W+x)*4+1],"dither mask coverage 1 must equal the unmasked dither");
            // Viewer simulation allocates nothing until used and is released with the dither.
            d.enabled=false;viewer.setDither(d);viewer.setDitherSimulation(0);
        }
        if (argc > 1) {
            // Includes GPU processing and synchronous RGBA16 readback, not decode/encode.
            for (const auto size : {std::pair<int,int>{1920,1080}, {3840,2160}}) {
                auto large=makeImage([](int x,int y,float* c) {
                    c[0]=float(x%512)/512; c[1]=float(y%512)/512; c[2]=0.4f; c[3]=1;
                },size.first,size.second);
                for (int effect=0;effect<6;++effect) {
                    f=FinishingSettings{}; viewer.setFinishing(f,0); // release resources before activation
                    f.sharpen=effect==1||effect==5; f.deband=effect==2||effect==5;
                    f.vignette=effect==3||effect==5; f.grain=effect==4||effect==5;
                    std::vector<double> times;
                    for (int frame=0;frame<6;++frame) {
                        const auto start=std::chrono::steady_clock::now();
                        auto pixels=render(large,frame);
                        times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
                    }
                    const double first=times[0]; std::sort(times.begin()+1,times.end());
                    const char* labels[]={"off","sharpen","deband","vignette","grain","all"};
                    std::printf("BENCH %dx%d %-8s first %.2f ms warm median %.2f ms\n",size.first,size.second,labels[effect],first,times[3]);
                }
            }
        }
        std::printf("PASS: %d GPU checks\n",checks);
    } catch(const std::exception& e) { std::fprintf(stderr,"FAIL after %d checks: %s\n",checks,e.what()); code=1; }
    viewer.shutdown(); wglMakeCurrent(nullptr,nullptr); wglDeleteContext(rc); ReleaseDC(win,dc); DestroyWindow(win);
    return code;
}

