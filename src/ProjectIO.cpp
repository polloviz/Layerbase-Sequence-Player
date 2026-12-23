#include "ProjectIO.h"
#include "Platform.h"
#include "GradeMath.h"
#include <fstream>
#include <windows.h>

namespace ProjectIO {
YAML::Node Filters(const FilterSettings& s) {
    YAML::Node n;
    VisitFilterFields(s,[&](const char* name,const auto& value,double,double){n[name]=value;});
    return n;
}
FilterSettings Filters(const YAML::Node& n) {
    Require(!n || n.IsMap(),"Invalid filters");
    FilterSettings s;
    if(n) VisitFilterFields(s,[&](const char* name,auto& value,double lo,double hi){
        using T=std::remove_reference_t<decltype(value)>;
        if constexpr(std::is_same_v<T,std::string>)value=Read(n,name,value);
        else value=Number<T>(n,name,value,lo,hi);
    });
    if(n&&n["bloomIntensity"]&&!n["bloomModel"])s.bloomModel=0;   // see FilterSettings
    Require(ValidGradeCurves(s.grade),"Invalid grade curve points or tonal boundaries");
    for(const auto& m:s.masks)Require(m.white>m.black&&m.path.size()<32768&&m.layer.size()<4096&&m.cryptoIds.size()<65536,"Invalid filter mask");
    return s;
}
YAML::Node Load(const std::filesystem::path& path) {
    Require(std::filesystem::file_size(path)<=4*1024*1024,"Project exceeds 4 MiB");
    std::ifstream file(path,std::ios::binary);
    Require(bool(file),"Cannot read project");
    auto doc=YAML::Load(file);
    Require(doc.IsMap() && doc["format"].as<std::string>("")=="LayerbaseSequencePlayer","Not a Layerbase project");
    Require(doc["version"].as<int>(0)==1,"Unsupported project version");
    return doc;
}
void Save(const std::filesystem::path& path,const YAML::Node& doc) {
    Require(GetFileExtension(path.wstring())==L".lbsp","Projects must use the .lbsp extension");
    YAML::Emitter emitter; emitter.SetFloatPrecision(9);emitter.SetDoublePrecision(17);emitter<<doc;
    Require(emitter.good(),"Cannot serialize project");
    Require(emitter.size()<=4*1024*1024,"Project exceeds 4 MiB");
    auto tmp=path;tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    try {
        std::ofstream f(tmp,std::ios::binary|std::ios::trunc);
        f<<emitter.c_str()<<'\n';f.close();Require(!f.fail(),"Cannot write project");
        Require(MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0,"Cannot replace project");
    } catch(...) {std::error_code e;std::filesystem::remove(tmp,e);throw;}
}
std::string Relative(const std::wstring& path,const std::filesystem::path& project) {
    if(path.empty())return {};
    const auto full=std::filesystem::absolute(path).lexically_normal();
    auto relative=full.lexically_relative(std::filesystem::absolute(project).parent_path());
    return ToUtf8((relative.empty()?full:relative).generic_wstring());
}
std::wstring Resolve(const std::string& path,const std::filesystem::path& project) {
    if(path.empty())return {};
    auto p=std::filesystem::path(FromUtf8(path));
    if(p.is_relative())p=std::filesystem::absolute(project).parent_path()/p;
    return p.lexically_normal().wstring();
}
void RewriteSnapshotPaths(YAML::Node& doc,const std::function<std::string(const std::string&)>& fn) {
    auto apply=[&](YAML::Node n,const std::string& key,bool configFile=false) {
        if(!n||!n.IsMap()||!n[key]||!n[key].IsScalar())return;
        const std::string v=n[key].as<std::string>();
        if(configFile&&(v.empty()||v=="$OCIO"||v.rfind("ocio://",0)==0))return;
        n[key]=v.empty()?v:fn(v);
    };
    YAML::Node filters=doc["filters"],edit=doc["edit"],stack=doc["stack"];
    for(int i=0;i<FilterMaskCount;++i)apply(filters,"mask"+std::to_string(i)+".path");
    apply(edit,"config",true);apply(edit,"lut");apply(edit,"matteSequence");apply(edit,"motionSequence");apply(edit,"maskSequence");
    if(stack&&stack.IsSequence())for(size_t i=0;i<stack.size();++i){YAML::Node layer=stack[i];apply(layer,"source");}
}
std::string NormalizeAbsolute(const std::string& path) {
    if(path.empty())return {};
    std::error_code ec;
    auto full=std::filesystem::absolute(std::filesystem::path(FromUtf8(path)),ec);
    return ToUtf8((ec?std::filesystem::path(FromUtf8(path)):full).lexically_normal().generic_wstring());
}
}
