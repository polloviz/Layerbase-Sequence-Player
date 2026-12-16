#include "ImageSequenceExport.h"
#include <OpenEXR/ImfInputFile.h>
#include <OpenEXR/ImfOutputFile.h>
#include <OpenEXR/ImfStringAttribute.h>
#include <Imath/half.h>
#include <OpenEXR/ImfHeader.h>
#include <OpenEXR/ImfChannelList.h>
#include <OpenEXR/ImfFrameBuffer.h>
#include <tiffio.h>
#include <zlib.h>
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <stdexcept>

// UTF-8 helpers, without linking the GUI/platform services into this standalone test.
std::string ToUtf8(const std::wstring& w){int n=WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),nullptr,0,nullptr,nullptr);std::string s(n,0);WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),s.data(),n,nullptr,nullptr);return s;}
std::wstring FromUtf8(const std::string& s){int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);std::wstring w(n,0);MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),n);return w;}
void check(bool b,const char* e){if(!b)throw std::runtime_error(e);}
std::vector<float> readExr(const std::wstring& path,int& w,int& h){
    namespace Imf=OPENEXR_IMF_NAMESPACE;
    Imf::InputFile f(ToUtf8(path).c_str());auto window=f.header().dataWindow();check(window.min.x==0&&window.min.y==0,"origin");
    w=window.max.x+1;h=window.max.y+1;std::vector<float> pixels(size_t(w)*h*4);Imf::FrameBuffer b;
    const char* names[]={"R","G","B","A"};for(int c=0;c<4;++c)b.insert(names[c],Imf::Slice(Imf::FLOAT,(char*)(pixels.data()+c),16,w*16,1,1,c==3?1:0));
    f.setFrameBuffer(b);f.readPixels(0,h-1);return pixels;
}
uint32_t be(const unsigned char* p){return(uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];}
int wmain(int argc,wchar_t** argv){try{
    if(argc==4&&std::wstring(argv[1])==L"--read-exr"){
        int w,h;auto p=readExr(std::wstring(argv[2]),w,h);std::ofstream out(std::filesystem::path(std::wstring(argv[3])),std::ios::binary);
        out.write((char*)&w,4);out.write((char*)&h,4);out.write((char*)p.data(),p.size()*4);return 0;
    }
    if(argc==3&&std::wstring(argv[1])==L"--mask-fixture") {
        namespace Imf=OPENEXR_IMF_NAMESPACE;
        const auto dir=std::filesystem::path(argv[2]);std::filesystem::create_directories(dir);
        Imf::Header header(16,8);header.insert("alphaAssociation",Imf::StringAttribute("straight"));
        header.insert("cryptomatte/test/name",Imf::StringAttribute("CryptoObject"));
        header.insert("cryptomatte/test/manifest",Imf::StringAttribute(R"({"left":"3f800000","right":"40000000"})"));
        const char* names[]={"R","G","B","A","CryptoObject00.R","CryptoObject00.G","CryptoObject00.B","CryptoObject00.A"};
        std::vector<float> pixels(16*8*8);for(int y=0;y<8;++y)for(int x=0;x<16;++x){auto* c=&pixels[(y*16+x)*8];c[0]=.4f;c[1]=.2f;c[2]=.1f;c[3]=.5f;c[4]=1.f;c[5]=x<8?.25f:.75f;c[6]=2.f;c[7]=1-c[5];}
        Imf::FrameBuffer buffer;for(int c=0;c<8;++c){header.channels().insert(names[c],Imf::Channel(Imf::FLOAT));buffer.insert(names[c],Imf::Slice(Imf::FLOAT,(char*)(pixels.data()+c),32,16*32));}
        for(int frame:{1001,1002,1003}){Imf::OutputFile out(ToUtf8((dir/(L"crypto."+std::to_wstring(frame)+L".exr")).wstring()).c_str(),header);out.setFrameBuffer(buffer);out.writePixels(8);}
        return 0;
    }
    if(argc==3&&std::wstring(argv[1])==L"--gradient-fixture"){
        // Very shallow float ramp (0.013 LSB of 16 bit per pixel): rounding without dither leaves visible steps.
        auto dir=std::wstring(argv[2]);std::filesystem::create_directories(dir);ImageSequenceOptions o;o.directory=dir;o.prefix="grad";o.format=ImageExportFormat::ExrFloat;
        std::vector<float> p(256*16*4);for(int y=0;y<16;++y)for(int x=0;x<256;++x){float* c=&p[(size_t(y)*256+x)*4];c[0]=c[1]=c[2]=.3f+x*2e-7f;c[3]=1;}
        std::string e;for(int frame:{1001,1002,1003})check(WriteSequenceImage(ImageExportName(o,frame,0),p,256,16,o,"gradient fixture",e),e.c_str());
        return 0;
    }
    if(argc==3&&std::wstring(argv[1])==L"--fixture"){
        auto dir=std::wstring(argv[2]);std::filesystem::create_directories(dir);ImageSequenceOptions o;o.directory=dir;o.prefix="hdr";o.format=ImageExportFormat::ExrHalf;o.premultiplied=true;
        std::vector<float> p(32*16*4);for(size_t i=0;i<p.size();i+=4){p[i]=-2;p[i+1]=8;p[i+2]=.12345f;p[i+3]=.5f;}
        std::string e;for(int frame:{1001,1003,1004})check(WriteSequenceImage(ImageExportName(o,frame,0),p,32,16,o,"scene-linear source fixture",e),e.c_str());
        o.prefix="float";o.format=ImageExportFormat::ExrFloat;o.premultiplied=false;
        for(size_t i=0;i<p.size();i+=4){p[i+1]=70000;p[i+2]=.12345679f;}
        for(int frame:{1001,1003,1004})check(WriteSequenceImage(ImageExportName(o,frame,0),p,32,16,o,"float32 precision fixture",e),e.c_str());
        // Mixed HALF/FLOAT AOVs and an overscan data window exercise both decoder paths.
        namespace Imf=OPENEXR_IMF_NAMESPACE;
        Imf::Header header(32,16);header.dataWindow()=Imath::Box2i(Imath::V2i(-2,-1),Imath::V2i(33,16));
        header.insert("alphaAssociation",Imf::StringAttribute("straight"));
        const char* channels[]={"R","G","B","A"};Imf::FrameBuffer buffer;
        std::vector<Imath::half> halfPixels(36*18*4,Imath::half(.5f));std::vector<float> fullPixels(36*18*4);
        for(size_t i=0;i<fullPixels.size();i+=4){fullPixels[i]=-2;fullPixels[i+1]=70000;fullPixels[i+2]=.12345679f;fullPixels[i+3]=.5f;}
        for(int c=0;c<4;++c){
            header.channels().insert(channels[c],Imf::Channel(Imf::HALF));
            buffer.insert(channels[c],Imf::Slice(Imf::HALF,(char*)(halfPixels.data()+38*4+c),8,36*8));
            std::string name=std::string("precise.")+channels[c];header.channels().insert(name,Imf::Channel(Imf::FLOAT));
            buffer.insert(name,Imf::Slice(Imf::FLOAT,(char*)(fullPixels.data()+38*4+c),16,36*16));
        }
        Imf::OutputFile mixed(ToUtf8((std::filesystem::path(dir)/L"mixed.1001.exr").wstring()).c_str(),header);
        mixed.setFrameBuffer(buffer);mixed.writePixels(18);
        Imf::Header grayHeader(32,16);
        grayHeader.channels().insert("Y",Imf::Channel(Imf::FLOAT));
        grayHeader.channels().insert("A",Imf::Channel(Imf::HALF));
        grayHeader.insert("alphaAssociation",Imf::StringAttribute("straight"));
        std::vector<float> luminance(32*16,70000.f);
        std::vector<Imath::half> alpha(32*16,Imath::half(.5f));
        Imf::FrameBuffer grayBuffer;
        grayBuffer.insert("Y",Imf::Slice(Imf::FLOAT,(char*)luminance.data(),4,32*4));
        grayBuffer.insert("A",Imf::Slice(Imf::HALF,(char*)alpha.data(),2,32*2));
        Imf::OutputFile gray(ToUtf8((std::filesystem::path(dir)/L"gray.1001.exr").wstring()).c_str(),grayHeader);
        gray.setFrameBuffer(grayBuffer);gray.writePixels(16);
        return 0;
    }
    auto dir=std::filesystem::absolute(std::filesystem::path("image-writer-tests")/std::to_string(GetTickCount64()));std::filesystem::create_directories(dir);
    std::vector<float> pixels={1.234567f,-.1234567f,.100023f,.5f,.3456789f,.3333333f,8.123456f,1, .5f,.2f,.1f,.25f, .3f,.6f,.9f,1};
    ImageSequenceOptions o;o.directory=dir.wstring();o.prefix="test";
    for(int format=0;format<4;++format){
        o.format=(ImageExportFormat)format;const auto path=ImageExportName(o,1001+format,0);std::string error;
        check(WriteSequenceImage(path,pixels,2,2,o,"test working space",error),error.c_str());
        auto size=std::filesystem::file_size(path);check(!WriteSequenceImage(path,pixels,2,2,o,"",error),"must reject overwrite");check(std::filesystem::file_size(path)==size,"existing file changed");
        if(format>=2){int w,h;auto decoded=readExr(path,w,h);check(w==2&&h==2,"EXR dimensions");
            for(size_t i=0;i<pixels.size();++i)check(std::abs(decoded[i]-pixels[i])<(format==3?1e-7f:.004f),"EXR precision/HDR/negative/alpha");
            OPENEXR_IMF_NAMESPACE::InputFile f(ToUtf8(path).c_str());check(f.header().channels()["R"].type==(format==3?OPENEXR_IMF_NAMESPACE::FLOAT:OPENEXR_IMF_NAMESPACE::HALF),"EXR storage type");
        }else if(format==1){TIFF* t=TIFFOpenW(path.c_str(),"r");check(t!=nullptr,"TIFF open");uint16_t bits=0,channels=0;TIFFGetField(t,TIFFTAG_BITSPERSAMPLE,&bits);TIFFGetField(t,TIFFTAG_SAMPLESPERPIXEL,&channels);check(bits==16&&channels==4,"TIFF precision/channels");
            uint16_t row[8];check(TIFFReadScanline(t,row,0)>=0,"TIFF read");check(row[0]==65535&&row[1]==0&&row[2]==6555&&row[3]==32768,"TIFF clamp/16-bit/alpha");TIFFClose(t);
        }else{std::ifstream f(std::filesystem::path(path),std::ios::binary);std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(f)),{});check(bytes[24]==16&&bytes[25]==6,"PNG precision/channels");
            std::vector<unsigned char> compressed;
            for(size_t at=8;at<bytes.size();){auto n=be(bytes.data()+at);auto crc=crc32(0,bytes.data()+at+4,n+4);check(crc==be(bytes.data()+at+8+n),"PNG CRC");if(std::memcmp(bytes.data()+at+4,"IDAT",4)==0)compressed.insert(compressed.end(),bytes.begin()+at+8,bytes.begin()+at+8+n);at+=12+n;}
            unsigned char raw[34];uLongf n=sizeof(raw);check(uncompress(raw,&n,compressed.data(),(uLong)compressed.size())==Z_OK&&n==34,"PNG deflate");check(raw[1]==255&&raw[2]==255&&raw[3]==0&&raw[4]==0&&raw[5]==25&&raw[6]==155&&raw[7]==128&&raw[8]==0,"PNG big-endian 16-bit/alpha");
        }
        std::filesystem::remove(path);
    }
    for(const auto& entry:std::filesystem::directory_iterator(dir))check(false,"temporary file was not removed");
    std::filesystem::remove(dir);puts("PASS image writer: PNG/TIFF 16-bit, EXR half/float HDR/negative/alpha, no overwrite, temp cleanup");return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}
