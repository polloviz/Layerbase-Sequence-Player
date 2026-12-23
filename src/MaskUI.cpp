#include "App.h"
#include "I18n.h"
#include "Platform.h"
#include "FilterWidgets.h"
#include <imgui.h>
#include <windows.h>
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <set>
#include <map>
#include <algorithm>

namespace {
std::vector<uint32_t> MaskIds(const std::string& text) {
    std::vector<uint32_t> ids;std::istringstream in(text);std::string token;
    while(std::getline(in,token,','))if(!token.empty()) {
        try{size_t used;auto id=std::stoull(token,&used,16);if(used!=token.size()||id>UINT32_MAX)return {};ids.push_back(uint32_t(id));}catch(...){return {};}
    }
    std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());return ids;
}
std::string MaskIdsText(const std::vector<uint32_t>& ids){std::ostringstream out;for(auto id:ids){if(out.tellp()>0)out<<',';out<<std::hex<<id;}return out.str();}
}
bool App::filterMaskNeeded(int target) const {
    if(m_commonMaskPreview==target)return true;
    const auto& g=m_settings.grade;const auto& f=m_settings.finishing;
    const bool grade=g.active()&&m_colorManaged&&!m_color.workingSpace().empty();
    switch(MaskTarget(target)) {
    case MaskTarget::Grade:return grade;
    case MaskTarget::Texture:return grade&&g.textureEnabled&&g.textureAmount!=0;
    case MaskTarget::Clarity:return grade&&g.clarityEnabled&&g.clarityAmount!=0;
    case MaskTarget::Sharpen:return !f.bypass&&f.sharpen&&f.sharpenAmount>0;
    case MaskTarget::Deband:return !f.bypass&&f.deband&&f.debandAmount>0;
    case MaskTarget::Vignette:return !f.bypass&&f.vignette&&f.vignetteAmount!=0;
    case MaskTarget::Grain:return !f.bypass&&f.grain&&f.grainAmount>0;
    case MaskTarget::Defirefly:return m_settings.defirefly.enabled;
    case MaskTarget::Denoise:return denoiseInUse();
    case MaskTarget::Bloom:return bloomInUse();
    case MaskTarget::Dither:return m_settings.dither.active();
    case MaskTarget::Deflicker:return m_settings.deflicker.active()&&deflickerAvailable()&&m_flickGains&&!m_flickGains->empty();
    case MaskTarget::MotionBlur:return motionBlurInUse();
    default:return false;
    }
}
void App::appendFilterMasks(LoadPlan& plan) {
    m_commonMaskKeys={};m_observedMasks=m_settings.masks;m_maskNeededBits=0;
    std::set<std::wstring> directories;std::map<std::string,Sequence> sequences;std::map<std::wstring,ExrInfo> infos;
    if(!m_seq){m_maskWatchers.clear();return;}
    const size_t originalLayers=plan.layers.size();
    for(int i=0;i<FilterMaskCount;++i) {
        if(filterMaskNeeded(i))m_maskNeededBits|=1u<<i;
        const auto& m=m_settings.masks[i];if(!m.source||!(m_maskNeededBits&(1u<<i)))continue;
        const bool external=m.source==3||m.source==4||(m.source==5&&!m.path.empty());
        const std::wstring first=external?FromUtf8(m.path):m_seq->frames[0].path;
        auto files=std::make_shared<std::vector<std::wstring>>(frameCount());
        if(external&&!first.empty()) {
            if(!sequences.count(m.path))sequences.emplace(m.path,DetectSequence(first));
            const auto& seq=sequences.at(m.path);std::map<int,std::wstring> numbered;
            for(const auto& f:seq.frames)numbered[f.number]=f.path;
            for(int frame=0;frame<frameCount();++frame){auto found=numbered.find(m_seq->frames[frame].number);if(found!=numbered.end())(*files)[frame]=found->second;}
        }else if(!external)for(int frame=0;frame<frameCount();++frame)(*files)[frame]=m_seq->frames[frame].path;
        if(!first.empty())directories.insert(std::filesystem::path(first).parent_path().wstring());
        // The configured first frame may have been removed while later frames still exist.
        std::wstring infoPath=first;
        if(!FileExists(infoPath))for(const auto& file:*files)if(!file.empty()&&FileExists(file)){infoPath=file;break;}
        if(!infos.count(infoPath))infos.emplace(infoPath,GetFileExtension(infoPath)==L".exr"?ReadExrInfo(infoPath):ExrInfo{});
        const auto& info=infos.at(infoPath);auto options=std::make_shared<LoadOptions>();bool valid=true;
        if(m.source==5) {
            valid=false;
            for(const auto& c:info.cryptos)if(c.name==m.layer){options->cryptoPart=c.part;options->cryptoChannels=c.channels;options->selection=MaskIds(m.cryptoIds);valid=true;break;}
        }else if(!m.layer.empty()) {
            valid=false;for(const auto& l:info.layers)if(l.label==m.layer){options->part=l.part;options->channels=l.channels;valid=true;break;}
        }else if(!external&&m_loadOpts){options->part=m_loadOpts->part;options->channels=m_loadOpts->channels;}
        if(!valid)std::fill(files->begin(),files->end(),std::wstring());
        std::ostringstream key;key<<std::setprecision(9)<<"mask:"<<ToUtf8(first)<<':'<<m_commonMaskRevision;
        VisitMaskFields(m,[&](const char* name,const auto& value,double,double){key<<'|'<<name<<'='<<value;});
        key<<'|'<<options->part;for(const auto& c:options->channels)key<<'|'<<c;
        LayerLoad layer;layer.key=key.str();layer.files=files;layer.opts=options;layer.mask=std::make_shared<FilterMask>(m);
        plan.maskKeys[i]=m_commonMaskKeys[i]=layer.key;
        if(std::none_of(plan.layers.begin(),plan.layers.end(),[&](const auto& l){return l.key==layer.key;}))plan.layers.push_back(std::move(layer));
    }
    // Filtered cache entries depend on the effective coverage, not only filter parameters.
    for(size_t i=0;i<originalLayers;++i) {
        auto& l=plan.layers[i];const auto old=l.key;
        if(l.defirefly&&!plan.maskKeys[int(MaskTarget::Defirefly)].empty())l.key+='|'+plan.maskKeys[int(MaskTarget::Defirefly)];
        if(l.denoise&&!plan.maskKeys[int(MaskTarget::Denoise)].empty())l.key+='|'+plan.maskKeys[int(MaskTarget::Denoise)];
        if(l.bloom&&!plan.maskKeys[int(MaskTarget::Bloom)].empty())l.key+='|'+plan.maskKeys[int(MaskTarget::Bloom)];
        if(l.motionBlur&&!plan.maskKeys[int(MaskTarget::MotionBlur)].empty())l.key+='|'+plan.maskKeys[int(MaskTarget::MotionBlur)];
        for(auto& s:m_stack)if(s.loadKey==old)s.loadKey=l.key;
        for(size_t j=0;j<originalLayers;++j)if(plan.layers[j].bloom&&plan.layers[j].bloom->mask.stackKey==old&&old!=l.key){
            auto b=std::make_shared<BloomSpec>(*plan.layers[j].bloom);b->mask.stackKey=l.key;plan.layers[j].bloom=b;
        }
    }
    if(m_batchMode)directories.clear();
    for(auto it=m_maskWatchers.begin();it!=m_maskWatchers.end();)if(!directories.count((*it)->dir()))it=m_maskWatchers.erase(it);else ++it;
    for(const auto& dir:directories)if(std::none_of(m_maskWatchers.begin(),m_maskWatchers.end(),[&](const auto& w){return w->dir()==dir;})) {
        auto watcher=std::make_unique<DirWatcher>();watcher->start(dir,[hwnd=m_hwnd]{PostMessageW(hwnd,kMaskChangedMsg,0,0);});m_maskWatchers.push_back(std::move(watcher));
    }
}
void App::setViewerMasks(const FrameSetPtr& set) {
    std::array<ImagePtr,FilterMaskCount> images;std::array<bool,FilterMaskCount> active{};
    for(int i=0;i<FilterMaskCount;++i)if(!m_commonMaskKeys[i].empty()){active[i]=true;if(set)images[i]=set->find(m_commonMaskKeys[i]);}
    m_viewer.setFilterMasks(images,active,exporting()||m_batchRunning?-1:m_commonMaskPreview);
}
// The mask of one filter, folded inside its row. The state of the fold line says which source
// is in use, so a mask is seen without opening it.
void App::drawFilterMask(int target) {
    const float s=m_dpiScale;
    auto& m=m_settings.masks[target];
    const char* sources[]={tr(S::MaskGlobal),tr(S::MaskOwnAlpha),tr(S::MaskOwnLuma),tr(S::MaskExternalAlpha),tr(S::MaskExternalLuma),"Cryptomatte"};
    const bool bloom=target==int(MaskTarget::Bloom);
    std::string title=tr(bloom?S::FilterMaskOutput:S::BloomMask);
    if(m.source)title+=std::string(" \xC2\xB7 ")+sources[std::clamp(m.source,0,5)];
    std::string hint=tr(S::CommonMasksHint);
    if(bloom)hint=std::string(tr(S::MaskBloomOutput))+"\n\n"+hint;
    ImGui::PushID(target);
    if(_wgetenv(L"SP_TEST_MASK_UI")) {
        const auto* wanted=_wgetenv(L"SP_TEST_MASK_TARGET");
        if((wanted?_wtoi(wanted):0)==target)ImGui::SetNextItemOpen(true,ImGuiCond_Once);
    }
    bool unused=false;
    if(!FilterSub("mask",title.c_str(),nullptr,hint.c_str(),unused,false)){ImGui::PopID();return;}
    ImGui::Indent(6*s);
    ImGui::BeginDisabled(exporting()||m_batchRunning||m_opening);
    const auto before=m;const int oldPreview=m_commonMaskPreview;
    FilterLabel(tr(S::BloomMaskSource));
    if(ImGui::Combo("##maskSource",&m.source,sources,6)){m.layer.clear();m.cryptoIds.clear();m_commonMaskPreview=-1;}
    if(m.source) {
        if(m.source>=3) {
            ImGui::TextWrapped("%s",m.path.empty()?tr(S::MaskSameFile):m.path.c_str());
            if(ImGui::Button(tr(S::MaskChoose)))defer([this,target]{auto p=ShowOpenFileDialog(m_hwnd,false,L"Filter mask sequence");if(!p.empty()){m_settings.masks[target].path=ToUtf8(p);m_settings.masks[target].layer.clear();m_settings.masks[target].cryptoIds.clear();applyLoadPlan();}});
            if(m.source==5){ImGui::SameLine();if(ImGui::Button(tr(S::MaskSameFile)))m.path.clear();}
        }
        const auto file=(m.source==3||m.source==4||(m.source==5&&!m.path.empty()))?FromUtf8(m.path):m_seq?m_seq->frames[0].path:std::wstring();
        // Several masks can be open at once, each on its own file: the headers are read once per file.
        static std::map<std::wstring,ExrInfo> infos;static uint64_t revision=~uint64_t(0);
        if(revision!=m_commonMaskRevision||infos.size()>32){infos.clear();revision=m_commonMaskRevision;}
        auto found=infos.find(file);
        if(found==infos.end())found=infos.emplace(file,GetFileExtension(file)==L".exr"?ReadExrInfo(file):ExrInfo{}).first;
        const ExrInfo& info=found->second;
        FilterLabel(tr(S::MaskLayer));
        if(ImGui::BeginCombo("##maskLayer",m.layer.empty()?tr(S::MaskDefault):m.layer.c_str())) {
            if(m.source!=5&&ImGui::Selectable(tr(S::MaskDefault),m.layer.empty()))m.layer.clear();
            if(m.source==5){for(const auto& c:info.cryptos)if(ImGui::Selectable(c.name.c_str(),m.layer==c.name)){m.layer=c.name;m.cryptoIds.clear();}}
            else for(const auto& l:info.layers)if(ImGui::Selectable(l.label.c_str(),m.layer==l.label))m.layer=l.label;
            ImGui::EndCombo();
        }
        if(m.source==5)for(const auto& c:info.cryptos)if(c.name==m.layer) {
            auto ids=MaskIds(m.cryptoIds);
            if(ImGui::BeginChild("##maskIds",ImVec2(0,150*m_dpiScale),ImGuiChildFlags_Borders)) {
                for(const auto& item:c.manifest){bool selected=std::binary_search(ids.begin(),ids.end(),item.second);if(ImGui::Checkbox(item.first.c_str(),&selected)){
                    if(selected)ids.push_back(item.second);else ids.erase(std::remove(ids.begin(),ids.end(),item.second),ids.end());std::sort(ids.begin(),ids.end());m.cryptoIds=MaskIdsText(ids);
                }}
                if(c.manifest.empty())ImGui::TextWrapped("%s",tr(S::MaskNoManifest));
            }ImGui::EndChild();
        }
        if(m.source==5) {
            char ids[4096];snprintf(ids,sizeof(ids),"%s",m.cryptoIds.c_str());
            FilterLabel("IDs (hex)");
            if(ImGui::InputText("##maskIdsText",ids,sizeof(ids)))m.cryptoIds=ids;
        }
        auto field=[&](S label,float& value,float lo,float hi,const char* format,bool drag=false){
            FilterLabel(tr(label));ImGui::PushID(int(label));
            if(drag)ImGui::DragFloat("##value",&value,.01f,lo,hi,format,ImGuiSliderFlags_AlwaysClamp);
            else ImGui::SliderFloat("##value",&value,lo,hi,format);ImGui::PopID();
        };
        field(S::MaskBlack,m.black,-100000,m.white-.01f,"%.3f",true);
        field(S::MaskWhite,m.white,m.black+.01f,100000,"%.3f",true);
        FilterLabel("Gamma");ImGui::SliderFloat("##maskGamma",&m.gamma,.1f,8,"%.2f");
        field(S::FinishAmount,m.strength,0,1,"%.3f");field(S::MaskFeather,m.feather,0,32,"%.1f px");field(S::MaskExpand,m.expand,-32,32,"%+.1f px");
        FilterCheckbox(tr(S::MaskInvert),&m.invert);
        bool preview=m_commonMaskPreview==target;if(FilterCheckbox(tr(S::GradeSelectPreview),&preview))m_commonMaskPreview=preview?target:-1;
        const auto image=m_shownSet?m_shownSet->find(m_commonMaskKeys[target]):nullptr;
        const bool missing=filterMaskNeeded(target)&&(!image||image->description.find("Missing filter mask")!=std::string::npos);
        FilterStatusLine(missing?tr(S::MaskMissing):"",ImGui::GetStyleColorVec4(ImGuiCol_Text));   // also while a frame loads: its room stays
    }
    if(ImGui::Button(tr(S::FinishReset))){m=FilterMask{};if(m_commonMaskPreview==target)m_commonMaskPreview=-1;}
    ImGui::SameLine();if(ImGui::Button(tr(S::MaskReload))){++m_commonMaskRevision;applyLoadPlan();}
    if(m!=before||oldPreview!=m_commonMaskPreview){if(m_bloomPreview)m_bloomPreview->clear();applyLoadPlan();}
    ImGui::EndDisabled();
    ImGui::Unindent(6*s);
    ImGui::PopID();
}
