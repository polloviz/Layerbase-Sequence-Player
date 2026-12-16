#include "App.h"
#include "ProjectIO.h"
#include "Platform.h"
#include "ImageIO.h"
#include "I18n.h"
#include "SceneCutsIO.h"
#include "DeflickerIO.h"
#include "DeliveryIO.h"
#include <algorithm>
#include <set>

using namespace ProjectIO;
namespace {
bool ConfigFile(const std::string& s) {return !s.empty() && s!="$OCIO" && s.rfind("ocio://",0)!=0;}
std::string LayerLabel(const std::vector<ExrLayer>& layers,int i) {return i>=0&&i<(int)layers.size()?layers[i].label:"";}
int LayerIndex(const std::vector<ExrLayer>& layers,const std::string& name) {
    if(name.empty())return layers.empty()?-1:0;
    for(int i=0;i<(int)layers.size();++i)if(layers[i].label==name)return i;
    throw std::runtime_error("Missing EXR layer: "+name);
}
}

void App::projectDialog(bool save)
{
    if(exporting()||m_batchRunning||m_opening)return;
    if(save && !m_seq)return;
    auto path=save ? ShowSaveFileDialog(m_hwnd,FromUtf8(tr(S::SaveProject)).c_str(),
        m_projectPath.empty()?m_seq->directory+L"\\"+SequenceBaseName(*m_seq)+L".lbsp":m_projectPath,
        L"Layerbase project",L"*.lbsp",L"lbsp") :
        ShowOpenFilteredDialog(m_hwnd,FromUtf8(tr(S::OpenProject)).c_str(),L"Layerbase project",L"*.lbsp");
    if(path.empty())return;
    if(save)saveProject(path);else requestOpen(path);
}

YAML::Node App::editToYaml(const EditState& s,const std::function<std::string(const std::wstring&)>& rel) const
{
    YAML::Node d;
    auto seq=[&](const auto& p){return p&&!p->empty()?rel(p->frames[0].path):std::string();};
    d["filters"]=Filters(s.filters);
    for(int i=0;i<FilterMaskCount;++i)d["filters"]["mask"+std::to_string(i)+".path"]=rel(FromUtf8(s.filters.masks[i].path));
    auto e=d["edit"];
#define SAVE(field) e[#field]=s.field
    SAVE(denoise);SAVE(bloom);SAVE(motionBlur);SAVE(managed);SAVE(inputChosen);SAVE(input);SAVE(display);SAVE(view);SAVE(look);
    SAVE(exposure);SAVE(gamma);SAVE(alpha);SAVE(crypto);SAVE(selection);
    SAVE(albedo);SAVE(normal);SAVE(flow);SAVE(maskLayer);SAVE(maskStack);SAVE(maskChannel);SAVE(maskTarget);SAVE(maskInvert);
#undef SAVE
    e["config"]=ConfigFile(s.config)?rel(FromUtf8(s.config)):s.config;
    e["lut"]=rel(FromUtf8(s.lut));e["lutPosition"]=(int)s.lutPosition;
    e["layer"]=LayerLabel(m_exrInfo.layers,s.layer);e["matte"]=(int)s.matte;e["maskSource"]=(int)s.maskSource;
    e["matteSequence"]=seq(s.matteSeq);e["motionSequence"]=seq(s.motionSeq);e["maskSequence"]=seq(s.maskSeq);
    d["stack"]=YAML::Node(YAML::NodeType::Sequence);
    for(const auto& l:s.stack) {
        YAML::Node n;n["source"]=seq(l.seq);n["layer"]=l.exrLayers?LayerLabel(*l.exrLayers,l.exrLayer):"";
#define SAVE(field) n[#field]=l.field
        SAVE(id);SAVE(name);SAVE(input);SAVE(inputAuto);SAVE(opacity);SAVE(exposure);SAVE(visible);SAVE(denoise);SAVE(bloom);SAVE(motionBlur);
#undef SAVE
        n["blend"]=(int)l.blend;d["stack"].push_back(n);
    }
    return d;
}

bool App::saveProject(const std::wstring& path)
{
    if(!m_seq || exporting() || m_batchRunning || m_opening)return false;
    try {
        const auto s=captureEditState(); YAML::Node d;
        d["format"]="LayerbaseSequencePlayer";d["version"]=1;
        auto rel=[&](const std::wstring& p){return Relative(p,path);};
        auto seq=[&](const auto& p){return p&&!p->empty()?rel(p->frames[0].path):std::string();};
        d["source"]=seq(m_seq);
        const YAML::Node edit=editToYaml(s,rel);d["filters"]=edit["filters"];d["edit"]=edit["edit"];d["stack"]=edit["stack"];
        auto v=d["viewer"];
        v["frame"]=m_seq->frames[m_index].number;v["in"]=m_seq->frames[m_in].number;v["out"]=m_seq->frames[m_out].number;
        v["fps"]=m_fps;v["loop"]=(int)m_loop;v["proxy"]=m_proxy;v["fit"]=m_fit;v["zoom"]=m_zoom;
        v["panX"]=m_panX;v["panY"]=m_panY;v["channel"]=(int)m_channel;
        const auto& b=m_settings.background;auto bg=v["background"];
        bg["mode"]=b.mode;for(float c:b.color)bg["color"].push_back(c);
        bg["checkerSize"]=b.checkerSize;bg["checkerDark"]=b.checkerDark;bg["checkerLight"]=b.checkerLight;
        bg["path"]=rel(FromUtf8(m_settings.backgroundPath));
        v["guideAspect"]=m_settings.guideAspect;v["guideSafe"]=m_settings.guideSafe;
        v["guideCenter"]=m_settings.guideCenter;v["guideThirds"]=m_settings.guideThirds;
        auto cmp=d["compare"];cmp["source"]=seq(m_cmpSeq);cmp["input"]=m_cmpInput;
        cmp["mode"]=(int)m_cmpMode;cmp["wipe"]=m_wipe;cmp["swap"]=m_cmpSwap;cmp["gain"]=m_diffGain;
        if(!m_cuts.empty())d["shots"]=cuts::ToYaml(m_cuts);
        // The measurements (a few bytes per frame): opening the project restores them and measures nothing.
        if(!m_flick.empty()) {
            if(m_flick.samples.size()<=100000)d["deflicker"]=flicker::ToYaml(m_flick);
            else{showToast(tr(S::DeflickerTooBig),true);Log("project save: %d deflicker measurements are too many for a project, left out",(int)m_flick.samples.size());}
        }
        DeliveryIO::Save(d,m_deliveries,path,DeliverySequenceKey(*m_seq));   // only what was added; nothing is run when it is opened
        Save(path,d);m_projectPath=path;showToast(tr(S::ProjectSaved));return true;
    } catch(const std::exception& e) {showToast(e.what(),true);Log("project save: %s",e.what());return false;}
}

App::EditState App::editFromYaml(const YAML::Node& d,const std::function<std::wstring(const std::string&)>& resolvePath,
                                 const std::shared_ptr<Sequence>& main,const ExrInfo& info) const
{
    const auto e=d["edit"];
    Require(e.IsMap(),"Incomplete project");
    auto resolve=[&](const std::string& p){auto w=resolvePath(p);Require(w.empty()||FileExists(w),"Missing dependency: "+ToUtf8(w));return w;};
    auto sequence=[&](const std::string& p)->std::shared_ptr<Sequence>{
        if(p.empty())return {};
        auto file=resolve(p);Require(IsSupportedExtension(GetFileExtension(file)),"Unsupported source: "+p);
        auto seq=std::make_shared<Sequence>(DetectSequence(file));Require(!seq->empty(),"Empty sequence: "+p);return seq;
    };
    auto matched=[&](const auto& seq)->std::shared_ptr<const std::vector<std::wstring>>{
        return seq?std::make_shared<const std::vector<std::wstring>>(MatchFrames(*main,*seq)):nullptr;
    };
    EditState s;s.filters=Filters(d["filters"]);
    if(d["shots"])s.shots=cuts::FromYaml(d["shots"]).list;
    for(auto& m:s.filters.masks)m.path=ToUtf8(resolvePath(m.path));
#define READ(field) s.field=Read(e,#field,s.field)
    READ(denoise);READ(bloom);READ(motionBlur);READ(managed);READ(inputChosen);READ(input);READ(display);READ(view);READ(look);
    READ(albedo);READ(normal);READ(flow);READ(maskLayer);READ(maskInvert);
#undef READ
    s.config=e["config"].as<std::string>();if(ConfigFile(s.config))s.config=ToUtf8(resolve(s.config));
    s.lut=ToUtf8(resolve(Read(e,"lut",std::string())));
    s.lutPosition=(LutPosition)Number(e,"lutPosition",0,0,1);
    s.exposure=Number(e,"exposure",0.f,-32,32);s.gamma=Number(e,"gamma",1.f,.01,10);
    s.alpha=Number(e,"alpha",-1,-1,2);s.layer=std::max(0,LayerIndex(info.layers,Read(e,"layer",std::string())));
    s.matte=(MatteMode)Number(e,"matte",0,0,4);
    if(e["selection"])s.selection=e["selection"].as<std::vector<uint32_t>>();
    Require(s.selection.size()<=100000,"Too many Cryptomatte IDs");std::sort(s.selection.begin(),s.selection.end());
    s.matteSeq=sequence(Read(e,"matteSequence",std::string()));s.matteFiles=matched(s.matteSeq);
    s.motionSeq=sequence(Read(e,"motionSequence",std::string()));s.motionFiles=matched(s.motionSeq);
    s.maskSeq=sequence(Read(e,"maskSequence",std::string()));s.maskFiles=matched(s.maskSeq);
    const auto matteInfo=s.matteSeq?ReadExrInfo(s.matteSeq->frames[0].path):info;
    s.crypto=Number(e,"crypto",0,0,std::max(0,(int)matteInfo.cryptos.size()-1));
    Require(s.matte==MatteMode::Off||!matteInfo.cryptos.empty(),"Missing Cryptomatte channels");
    s.maskSource=(BloomMaskSource)Number(e,"maskSource",0,0,3);s.maskStack=Number(e,"maskStack",-1,-1,1000000);
    s.maskChannel=Number(e,"maskChannel",0,0,4);s.maskTarget=Number(e,"maskTarget",(int)LBG_MASK_BOTH,1,3);
    std::set<int> ids;Require(!d["stack"]||d["stack"].IsSequence(),"Invalid stack");Require(d["stack"].size()<=128,"Too many stack layers");
    for(const auto& n:d["stack"]) {
        StackLayer l;l.seq=sequence(Read(n,"source",std::string()));l.files=matched(l.seq);
        const auto source=l.seq?l.seq:main;
        l.isFloat=IsFloatFormat(GetFileExtension(source->frames[0].path));
        auto layers=l.seq?ReadExrInfo(source->frames[0].path).layers:info.layers;
        l.exrLayer=LayerIndex(layers,Read(n,"layer",std::string()));
        if(!layers.empty())l.exrLayers=std::make_shared<const std::vector<ExrLayer>>(layers);
        l.id=Number(n,"id",0,0,1000000);Require(ids.insert(l.id).second,"Duplicate stack ID");
#define READ(field) l.field=Read(n,#field,l.field)
        READ(name);READ(input);READ(inputAuto);READ(visible);READ(denoise);READ(bloom);READ(motionBlur);
#undef READ
        l.opacity=Number(n,"opacity",1.f,0,1);l.exposure=Number(n,"exposure",0.f,-32,32);
        l.blend=(BlendMode)Number(n,"blend",0,0,(int)BlendMode::Count-1);
        l.missing=l.files?(int)std::count(l.files->begin(),l.files->end(),std::wstring()):0;
        l.key=l.seq?"seq|"+ToUtf8(ToLower(l.seq->directory+L"\\"+l.seq->displayName())):"own";
        if(l.exrLayer>=0){const auto& a=layers[l.exrLayer];l.key+="|"+std::to_string(a.part);for(const auto& c:a.channels)l.key+="|"+c;}
        s.stack.push_back(std::move(l));
    }
    return s;
}

bool App::openProject(const std::wstring& path,bool wait)
{
    if(exporting()||m_batchRunning||m_opening)return false;
    try {
        const auto d=Load(path);auto e=d["edit"],v=d["viewer"],bg=v["background"],cmp=d["compare"];
        Require(e.IsMap()&&v.IsMap(),"Incomplete project");
        auto resolve=[&](const std::string& p){auto w=Resolve(p,path);Require(w.empty()||FileExists(w),"Missing dependency: "+ToUtf8(w));return w;};
        auto sequence=[&](const std::string& p)->std::shared_ptr<Sequence>{
            if(p.empty())return {};
            auto file=resolve(p);Require(IsSupportedExtension(GetFileExtension(file)),"Unsupported source: "+p);
            auto seq=std::make_shared<Sequence>(DetectSequence(file));Require(!seq->empty(),"Empty sequence: "+p);return seq;
        };
        auto main=sequence(d["source"].as<std::string>());Require(bool(main),"Project has no source");
        auto info=GetFileExtension(main->frames[0].path)==L".exr"?ReadExrInfo(main->frames[0].path):ExrInfo{};
        auto matched=[&](const auto& seq)->std::shared_ptr<const std::vector<std::wstring>>{
            return seq?std::make_shared<const std::vector<std::wstring>>(MatchFrames(*main,*seq)):nullptr;
        };
        cuts::Set shots;if(d["shots"])shots=cuts::FromYaml(d["shots"]);
        flicker::Measurements flick;if(d["deflicker"])flick=flicker::FromYaml(d["deflicker"]);
        EditState s=editFromYaml(d,[&](const std::string& p){return Resolve(p,path);},main,info);
        const auto queue=std::make_shared<DeliveryQueue>();DeliveryIO::Load(d,path,DeliverySequenceKey(*main),*queue);   // descriptions only
        ColorManager color;if(!color.load(s.config))throw std::runtime_error(color.error());
        color.input=s.input;color.display=s.display;color.view=s.view;color.look=s.look;color.lutPath=s.lut;color.lutPosition=s.lutPosition;
        if(!s.lut.empty()&&!color.checkLut(s.lut))throw std::runtime_error(color.error());
        if(s.managed) {
            Require(color.hasColorSpace(s.input),"Missing input color space: "+s.input);
            if(!color.buildGpuProcessor())throw std::runtime_error(color.error());
            for(const auto& l:s.stack)Require(color.hasColorSpace(l.input),"Missing stack color space: "+l.input);
        }
        const bool denoise=s.denoise||std::any_of(s.stack.begin(),s.stack.end(),[](const auto& l){return l.denoise;});
        Require(!denoise || (s.filters.denoiseEngine==0?OidnInstalled():OptixBuiltIn()&&NvidiaDriverPresent()),"Project requires an unavailable denoiser");
        const bool bloom=s.bloom||std::any_of(s.stack.begin(),s.stack.end(),[](const auto& l){return l.bloom;});
        if(bloom){std::string err;if(!LoadBloomPlugin(err))throw std::runtime_error(err);}
        const double fps=Number(v,"fps",30.,1,240);const int proxy=Number(v,"proxy",1,1,4);
        Require(proxy==1||proxy==2||proxy==4,"Invalid proxy");
        const int frame=Read(v,"frame",main->frames[0].number),in=Read(v,"in",main->frames[0].number),out=Read(v,"out",main->frames.back().number);
        Require(in<=out,"Reversed range");
        const int loop=Number(v,"loop",0,0,2),channel=Number(v,"channel",0,0,5);
        const bool fit=Read(v,"fit",true);const float zoom=Number(v,"zoom",1.f,.001,1000),panX=Number(v,"panX",0.f,-1e7,1e7),panY=Number(v,"panY",0.f,-1e7,1e7);
        ViewerBackground background;
        background.mode=Number(bg,"mode",0,0,4);
        if(bg["color"]){Require(bg["color"].size()==3,"Invalid background color");for(int i=0;i<3;++i){background.color[i]=bg["color"][i].as<float>();Require(std::isfinite(background.color[i])&&background.color[i]>=0&&background.color[i]<=1,"Invalid background color");}}
        background.checkerSize=Number(bg,"checkerSize",16.f,4,128);background.checkerDark=Number(bg,"checkerDark",.15f,0,1);background.checkerLight=Number(bg,"checkerLight",.35f,0,1);
        auto backgroundPath=resolve(Read(bg,"path",std::string()));
        const int aspect=Number(v,"guideAspect",0,0,8);const bool safe=Read(v,"guideSafe",false),center=Read(v,"guideCenter",false),thirds=Read(v,"guideThirds",false);
        auto compare=sequence(Read(cmp,"source",std::string()));const auto compareInput=Read(cmp,"input",std::string());
        const int mode=Number(cmp,"mode",0,0,(int)CompareMode::Count-1);const float wipe=Number(cmp,"wipe",.5f,0,1),gain=Number(cmp,"gain",1.f,1,1000);const bool swap=Read(cmp,"swap",false);
        // Everything above is validated before replacing the open sequence.
        openPath(main->frames[0].path,true,[=,this]{
            if(!restoreEditState(s))return;
            m_cuts.params=shots.params;m_cuts.source=shots.source;m_cuts.list=shots.list;shotsChanged();
            m_flick=flick;++m_flickRev;m_flickKey=0;if(!m_flick.empty())Log("deflicker: %d measured frames restored from the project (nothing is analysed)",(int)m_flick.samples.size());
            if(shotsStale())Log("shots: the sequence differs from the one analysed (boundaries kept by frame number)");
            m_fps=fps;m_proxy=proxy;m_loop=(LoopMode)loop;m_channel=(ChannelMode)channel;
            m_in=m_seq->indexOfNumber(in);m_out=m_seq->indexOfNumber(out);m_index=m_seq->indexOfNumber(frame);
            m_fit=fit;m_zoom=zoom;m_panX=panX;m_panY=panY;m_settings.background=background;
            m_settings.backgroundPath=ToUtf8(backgroundPath);m_backgroundReference.reset();if(!backgroundPath.empty())loadBackground(backgroundPath);
            m_settings.background=background;
            m_settings.guideAspect=aspect;m_settings.guideSafe=safe;m_settings.guideCenter=center;m_settings.guideThirds=thirds;
            if(compare&&!stackActive()){setCompare(compare->frames[0].path,false);m_cmpInput=compareInput;m_cmpMode=(CompareMode)mode;m_wipe=wipe;m_diffGain=gain;m_cmpSwap=swap;}
            adoptDeliveries(std::move(*queue),DeliverySequenceKey(*m_seq));
            m_stackPanel=stackActive();m_projectPath=path;applyLoadOptions();m_colorDirty=true;
            m_editHistory.reset(captureEditState());showToast(tr(S::ProjectOpened));
        },wait);
        return true;
    } catch(const std::exception& e) {showToast(e.what(),true);Log("project open: %s",e.what());return false;}
}
