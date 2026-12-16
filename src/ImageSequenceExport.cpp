#include "ImageSequenceExport.h"
#include "Platform.h"
#include <OpenEXR/ImfOutputFile.h>
#include <OpenEXR/ImfChannelList.h>
#include <OpenEXR/ImfFrameBuffer.h>
#include <OpenEXR/ImfHeader.h>
#include <OpenEXR/ImfStringAttribute.h>
#include <Imath/half.h>
#include <tiffio.h>
#include <zlib.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

std::wstring ImageExportName(const ImageSequenceOptions& o,int sourceNumber,int offset)
{
    const int64_t number=o.sourceNumbers?sourceNumber:int64_t(o.startNumber)+offset;
    std::wostringstream name;name<<FromUtf8(o.prefix)<<L'.';
    if(number<0)name<<L'-';
    name<<std::setfill(L'0')<<std::setw(std::clamp(o.padding,1,12))<<std::abs(number);
    name<<(o.format==ImageExportFormat::Png16?L".png":o.format==ImageExportFormat::Tiff16?L".tif":L".exr");
    return (std::filesystem::path(o.directory)/name.str()).wstring();
}
namespace {
void Check(bool ok,const char* error){if(!ok)throw std::runtime_error(error);}
uint16_t Quantize(float v){return uint16_t(std::lround(std::clamp(std::isfinite(v)?v:0.f,0.f,1.f)*65535.f));}
void BigEndian(std::ostream& file,uint32_t v){for(int shift=24;shift>=0;shift-=8)file.put(char(v>>shift));}
void Chunk(std::ostream& f,const char* tag,const std::vector<uint8_t>& data){
    BigEndian(f,(uint32_t)data.size());f.write(tag,4);
    if(!data.empty())f.write((const char*)data.data(),data.size());
    uLong crc=crc32(0,(const Bytef*)tag,4);if(!data.empty())crc=crc32(crc,data.data(),(uInt)data.size());BigEndian(f,crc);
}
void Png(const std::wstring& path,const std::vector<uint16_t>& pixels,int w,int h,int channels,const std::string& color){
    std::ofstream f(std::filesystem::path(path),std::ios::binary);Check(bool(f),"Cannot create PNG");
    f.write("\x89PNG\r\n\x1a\n",8);
    std::vector<uint8_t> header(13);for(int i=0;i<4;++i){header[i]=uint8_t(uint32_t(w)>>(24-i*8));header[4+i]=uint8_t(uint32_t(h)>>(24-i*8));}
    header[8]=16;header[9]=channels==4?6:2;Chunk(f,"IHDR",header);
    std::vector<uint8_t> text;const std::string key="Color pipeline";text.insert(text.end(),key.begin(),key.end());
    text.insert(text.end(),5,0);text.insert(text.end(),color.begin(),color.end());Chunk(f,"iTXt",text);
    const size_t stride=size_t(w)*channels*2;
    Check((stride+1)*h<=UINT32_MAX,"PNG exceeds encoder size limit");
    std::vector<uint8_t> raw((stride+1)*h);
    for(int y=0;y<h;++y){
        auto row=raw.data()+size_t(y)*(stride+1);row[0]=1; // Sub filter, big-endian samples.
        const auto p=pixels.data()+size_t(y)*w*channels;
        for(size_t i=0;i<stride;++i){uint8_t value=uint8_t(p[i/2]>>(i%2?0:8));uint8_t prev=i>=size_t(channels*2)?uint8_t(p[i/2-channels]>>(i%2?0:8)):0;row[i+1]=value-prev;}
    }
    uLongf size=compressBound((uLong)raw.size());std::vector<uint8_t> compressed(size);
    Check(compress2(compressed.data(),&size,raw.data(),(uLong)raw.size(),Z_BEST_SPEED)==Z_OK,"PNG compression failed");
    compressed.resize(size);Chunk(f,"IDAT",compressed);Chunk(f,"IEND",{});f.close();Check(!f.fail(),"Cannot finish PNG");
}
void Tiff(const std::wstring& path,const std::vector<uint16_t>& pixels,int w,int h,int channels,bool premult,const std::string& color){
    TIFF* t=TIFFOpenW(path.c_str(),"w");Check(t!=nullptr,"Cannot create TIFF");
    TIFFSetField(t,TIFFTAG_IMAGEWIDTH,uint32_t(w));TIFFSetField(t,TIFFTAG_IMAGELENGTH,uint32_t(h));
    TIFFSetField(t,TIFFTAG_SAMPLESPERPIXEL,uint16_t(channels));TIFFSetField(t,TIFFTAG_BITSPERSAMPLE,uint16_t(16));
    TIFFSetField(t,TIFFTAG_PHOTOMETRIC,PHOTOMETRIC_RGB);TIFFSetField(t,TIFFTAG_PLANARCONFIG,PLANARCONFIG_CONTIG);
    TIFFSetField(t,TIFFTAG_COMPRESSION,COMPRESSION_ADOBE_DEFLATE);TIFFSetField(t,TIFFTAG_PREDICTOR,PREDICTOR_HORIZONTAL);
    TIFFSetField(t,TIFFTAG_ROWSPERSTRIP,TIFFDefaultStripSize(t,0));TIFFSetField(t,TIFFTAG_IMAGEDESCRIPTION,color.c_str());
    if(channels==4){uint16_t association=premult?EXTRASAMPLE_ASSOCALPHA:EXTRASAMPLE_UNASSALPHA;TIFFSetField(t,TIFFTAG_EXTRASAMPLES,1,&association);}
    bool ok=true;for(int y=0;y<h&&ok;++y)ok=TIFFWriteScanline(t,const_cast<uint16_t*>(pixels.data()+size_t(y)*w*channels),y)>=0;
    ok=ok&&TIFFFlush(t)!=0;TIFFClose(t);Check(ok,"Cannot finish TIFF");
}
void Exr(const std::wstring& path,const std::vector<float>& rgba,int w,int h,const ImageSequenceOptions& o,const std::string& color){
    namespace Imf=OPENEXR_IMF_NAMESPACE;
    Imf::Header header(w,h);header.compression()=Imf::ZIP_COMPRESSION;
    header.insert("colorPipeline",Imf::StringAttribute(color));
    header.insert("alphaAssociation",Imf::StringAttribute(o.alpha?(o.premultiplied?"premultiplied":"straight"):"none"));
    const auto type=o.format==ImageExportFormat::ExrHalf?Imf::HALF:Imf::FLOAT;
    const char* names[]={"R","G","B","A"};const int channels=o.alpha?4:3;
    for(int c=0;c<channels;++c)header.channels().insert(names[c],Imf::Channel(type));
    std::vector<Imath::half> half;
    if(type==Imf::HALF){half.resize(rgba.size());for(size_t i=0;i<rgba.size();++i){
        Check(!std::isfinite(rgba[i])||std::abs(rgba[i])<=65504.f,"Value exceeds EXR half range; choose EXR float");
        half[i]=Imath::half(rgba[i]);
    }}
    char* data=type==Imf::HALF?(char*)half.data():(char*)rgba.data();const size_t b=type==Imf::HALF?2:4;
    Imf::FrameBuffer buffer;
    for(int c=0;c<channels;++c)buffer.insert(names[c],Imf::Slice(type,data+c*b,4*b,size_t(w)*4*b));
    Imf::OutputFile file(ToUtf8(path).c_str(),header);file.setFrameBuffer(buffer);file.writePixels(h);
}
}
bool WriteSequenceImage(const std::wstring& path,const std::vector<float>& input,int width,int height,
                        const ImageSequenceOptions& o,const std::string& color,std::string& error,bool colorFinal)
{
    std::wstring temporary;
    try {
        Check(width>0&&height>0&&input.size()==size_t(width)*height*4,"Invalid frame buffer");
        Check(!std::filesystem::exists(path),"Output already exists; no files were overwritten");
        wchar_t name[MAX_PATH];auto dir=std::filesystem::path(path).parent_path().wstring();
        Check(GetTempFileNameW(dir.c_str(),L"lbi",0,name)!=0,"Cannot create temporary image");temporary=name;
        const bool png=o.format==ImageExportFormat::Png16;
        // PNG specifies straight alpha. A missing alpha is composited over black.
        const bool premult=(!o.alpha || o.premultiplied) && !png;
        std::vector<float> rgba=input;
        for(size_t p=0;p<rgba.size();p+=4){
            float alpha=std::clamp(std::isfinite(rgba[p+3])?rgba[p+3]:0.f,0.f,1.f);rgba[p+3]=alpha;
            if((premult || !o.alpha)&&!colorFinal)for(int c=0;c<3;++c)rgba[p+c]*=alpha;
        }
        if(o.format==ImageExportFormat::ExrHalf||o.format==ImageExportFormat::ExrFloat)Exr(temporary,rgba,width,height,o,color);
        else {
            const int channels=o.alpha?4:3;std::vector<uint16_t> quantized(size_t(width)*height*channels);
            for(size_t p=0;p<size_t(width)*height;++p)for(int c=0;c<channels;++c)quantized[p*channels+c]=Quantize(rgba[p*4+c]);
            if(png)Png(temporary,quantized,width,height,channels,color);else Tiff(temporary,quantized,width,height,channels,premult,color);
        }
        Check(MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH)!=0,"Cannot publish image (output exists or write failed)");
        return true;
    }catch(const std::exception& e){error=e.what();if(!temporary.empty()){std::error_code ec;std::filesystem::remove(temporary,ec);}return false;}
}
