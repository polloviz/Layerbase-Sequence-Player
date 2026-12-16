#pragma once
#include <string>
#include <vector>

enum class ImageExportFormat { Png16=0,Tiff16,ExrHalf,ExrFloat };
struct ImageSequenceOptions {
    std::wstring directory;
    std::string prefix="frame";
    ImageExportFormat format=ImageExportFormat::Png16;
    bool linear=false,alpha=true,premultiplied=false,sourceNumbers=true;
    int startNumber=1,padding=4;
    bool resume=false;      // keep and skip the frames already in the folder (see ImageExportResume.h)
};
std::wstring ImageExportName(const ImageSequenceOptions& options,int sourceNumber,int offset);
// RGBA float, top-down. Publishes a completed file without overwriting any existing file.
// Integers clamp at quantization only. EXR float retains negative/HDR values.
// colorFinal: the caller already folded alpha into the color (and rounded it, e.g. dithered, on the 16-bit grid).
bool WriteSequenceImage(const std::wstring& path,const std::vector<float>& rgba,int width,int height,
                        const ImageSequenceOptions& options,const std::string& colorDescription,std::string& error,bool colorFinal=false);
