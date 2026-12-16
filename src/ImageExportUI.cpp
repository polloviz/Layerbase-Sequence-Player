#include "App.h"
#include "I18n.h"
#include "Platform.h"
#include "FilterFields.h"
#include "ImageExportResume.h"
#include <imgui.h>
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <set>
#include <sstream>
#include <stdexcept>

void App::openImageExportDialog()
{
    if(!m_seq||!m_shown||!m_shown->valid()||exporting()||m_batchRunning)return;
    m_playDir=0;m_openImageExport=true;m_imageExportStatus.clear();m_imageExportFailed=false;
    m_imageFirstNumber=m_seq->frames[m_in].number;m_imageLastNumber=m_seq->frames[m_out].number;
    m_imageExportOpt.prefix=ToUtf8(SequenceBaseName(*m_seq));
    m_imageExportOpt.directory=m_seq->directory+L"\\"+SequenceBaseName(*m_seq)+L"_frames";
}

bool App::startImageExport()
{
    if(!m_seq||exporting()||(m_batchRunning&&!m_queueRunning)||m_opening)return false;
    try {
        auto require=[](bool ok,const std::string& reason){if(!ok)throw std::runtime_error(reason);};
        auto& o=m_imageExportOpt;
        require(!bloomBlocksExport(),tr(S::LicExportBlocked));
        if(const std::string w=motionBlurExportWarning();!w.empty()){showToast(w,true);Log("export: %s",w.c_str());}
        require(!o.directory.empty(),"Choose an output folder");
        require(!o.prefix.empty()&&o.prefix.find_first_of("\\/:*?\"<>|")==std::string::npos&&o.prefix.back()!='.'&&o.prefix.back()!=' ',"Invalid output prefix");
        require(o.padding>=1&&o.padding<=12,"Padding must be 1..12 digits");
        require((int)o.format>=0&&(int)o.format<=3,"Invalid image format");
        require(!o.linear||(o.format==ImageExportFormat::ExrHalf||o.format==ImageExportFormat::ExrFloat),"Linear HDR output requires EXR");
        require(!o.linear||(m_colorManaged&&!m_color.workingSpace().empty()),"Linear export requires OCIO and a scene_linear role");
        require(!o.linear||(m_matte!=MatteMode::Ids&&m_matte!=MatteMode::Overlay),"IDs and colored matte overlays are display outputs");
        if(o.format==ImageExportFormat::Png16)o.premultiplied=false;
        const auto& frames=m_seq->frames;
        const auto first=std::lower_bound(frames.begin(),frames.end(),m_imageFirstNumber,[](const auto& f,int n){return f.number<n;});
        const auto end=std::upper_bound(frames.begin(),frames.end(),m_imageLastNumber,[](int n,const auto& f){return n<f.number;});
        require(first<end,"The selected range contains no frames");
        m_exportFirst=(int)(first-frames.begin());m_exportLast=(int)(end-frames.begin())-1;
        auto normalized=[](const std::wstring& p){return ToLower(std::filesystem::weakly_canonical(std::filesystem::absolute(p)).wstring());};
        std::set<std::wstring> sources;
        auto remember=[&](const auto& seq){if(seq)for(const auto& f:seq->frames)sources.insert(normalized(f.path));};
        remember(m_seq);remember(m_matteSeq);remember(m_mvSeq);remember(m_bloomMaskSeq);remember(m_cmpSeq);
        for(const auto& l:m_stack)remember(l.seq);
        m_imageTargets.clear();m_imageSkip.clear();m_imageSkipped=0;std::set<std::wstring> outputs;
        for(int i=m_exportFirst;i<=m_exportLast;++i){
            auto path=ImageExportName(o,frames[i].number,i-m_exportFirst);auto key=normalized(path);
            require(!sources.count(key),"Output would replace a source image: "+ToUtf8(path));
            const bool present=std::filesystem::exists(path);
            require(!present||o.resume,"Output already exists: "+ToUtf8(path));
            require(!present||IsFinishedImageFile(path),std::string(tr(S::ImageResumeEmpty))+ToUtf8(path));
            require(outputs.insert(key).second,"Duplicate output names");m_imageTargets.push_back(path);m_imageSkip.push_back(present);
            if(present)++m_imageSkipped;
        }
        if(!deflickerExportCheck(m_exportFirst,m_exportLast,[this]{startImageExport();}))return false;   // asks first when frames get no correction
        rebuildColorIfNeeded();require(m_colorError.empty(),m_colorError);
        std::string error;
        if(o.linear){
            const auto input=m_color.buildConversion(stackActive()?m_color.workingSpace():m_color.input,m_color.workingSpace());
            require(bool(input),m_color.error());if(!m_viewer.setLinearExportProcessor(input,error))throw std::runtime_error(error);
        }
        m_imageColorDescription=o.linear?"scene-linear: "+m_color.workingSpace()+"; grade + exposure; no LUT/view/gamma/finishing":
            m_colorManaged?"display: "+m_color.display+" / "+m_color.view+"; OCIO "+m_color.source():"display: unmanaged file values";
        m_exportFinishSettings=m_settings.finishing;m_exportDither=m_settings.dither;
        if(imageDithered())m_imageColorDescription+="; output dither: "+std::string(m_exportDither.method==int(DitherMethod::Ordered)?"ordered 8x8":"triangular noise")+
            ", "+std::to_string(m_exportDither.intensity).substr(0,4)+" LSB of 16 bit, "+(m_exportDither.animated?"changes per frame":"static")+", seed "+std::to_string(m_exportDither.seed);
        // What a resume has to match: anything that changes the pixels or the names of the frames.
        const auto size=m_settings.reframe.size(m_shown->fullWidth(),m_shown->fullHeight());
        std::ostringstream filters;VisitFilterFields(static_cast<const FilterSettings&>(m_settings),[&](const char* name,const auto& value,double,double){filters<<name<<'='<<value<<';';});
        uint64_t hash=1469598103934665603ull;for(unsigned char c:filters.str()){hash^=c;hash*=1099511628211ull;}
        std::ostringstream stack;for(const auto& l:m_stack)stack<<(l.seq?ToUtf8(l.seq->frames[0].path):std::string())<<'|';
        ExportDescription description={{"format",std::to_string(int(o.format))},{"alpha",o.alpha?"1":"0"},{"premultiplied",o.premultiplied?"1":"0"},
            {"linear",o.linear?"1":"0"},{"color",m_imageColorDescription},{"size",std::to_string(size.first)+"x"+std::to_string(size.second)},
            {"prefix",o.prefix},{"padding",std::to_string(o.padding)},
            {"numbering",o.sourceNumbers?"source":"start-minus-first-index "+std::to_string(o.startNumber-m_exportFirst)},
            {"source",ToUtf8(m_seq->directory+L"\\"+SequenceBaseName(*m_seq))},{"filters",std::to_string(hash)},{"exposure",std::to_string(m_exposure)},
            {"gamma",std::to_string(m_gamma)},{"layer",currentLayerLabel()},{"stack",stack.str()},{"matte",std::to_string(int(m_matte))}};
        // The whole look (stack layer flags, denoise / bloom / motion blur, confirmed shot boundaries, ...) as the delivery queue stores it.
        {uint64_t lookHash=1469598103934665603ull;for(unsigned char c:lookText(captureEditState())){lookHash^=c;lookHash*=1099511628211ull;}
         description.push_back({"look",std::to_string(lookHash)});}
        // The measurements are not in the filter hash; a resume with different gains must be refused
        if(m_settings.deflicker.active()&&m_flickGains)description.push_back({"deflicker",std::to_string(m_flickGains->hash())});
        const auto sidecar=ImageExportSidecarPath(o.directory,o.prefix);
        std::filesystem::create_directories(o.directory);
        bool writeSidecar=true;
        if(o.resume){
            const int removed=RemoveStaleImageTemporaries(o.directory);if(removed)Log("image export: removed %d stale temporary files",removed);
            std::string differences;const auto match=CompareImageExportSidecar(sidecar,description,differences);
            if(m_imageSkipped>0){
                require(match!=SidecarMatch::Missing&&match!=SidecarMatch::Unreadable,tr(S::ImageResumeNoDescription));
                require(match==SidecarMatch::Same,std::string(tr(S::ImageResumeMismatch))+differences);
            }else if(match==SidecarMatch::Different)throw std::runtime_error(std::string(tr(S::ImageResumeMismatch))+differences);
            writeSidecar=match!=SidecarMatch::Same;
        }
        if(writeSidecar){std::string sidecarError;require(WriteImageExportSidecar(sidecar,description,sidecarError),sidecarError);}
        m_imageExportRunning=true;m_imageExportCancel=false;m_imageExportFailed=false;m_imageWritten=0;
        m_exportNext=m_exportFirst;m_index=m_exportFirst;m_playDir=0;m_imageExportStatus.clear();
        applyLoadPlan();return true;
    }catch(const std::exception& e){m_imageExportStatus=e.what();m_imageExportFailed=true;showToast(e.what(),true);return false;}
}

void App::finishImageExport(bool ok,const std::string& message)
{
    m_exportResultReady=true;m_exportResultOk=ok;m_exportResultMsg=message;   // read by the delivery queue
    m_imageExportRunning=false;m_imageExportFailed=!ok&&!m_imageExportCancel;
    m_imageExportStatus=m_imageExportOpt.resume?message+" ("+std::to_string(m_imageWritten)+" "+tr(S::ImageWrittenWord)+", "+std::to_string(m_imageSkipped)+" "+tr(S::ImageSkippedWord)+")":
        message+" ("+std::to_string(m_imageWritten)+" "+tr(S::ImageFilesKept)+")";
    m_viewer.releaseLinearExport();applyLoadPlan();m_renderFrames=3;
    showToast(m_imageExportStatus,m_imageExportFailed);Log("image export: %s",m_imageExportStatus.c_str());
    if(m_imageExportQuit){m_exitCode=ok?0:m_imageExportCancel?2:1;PostMessageW(m_hwnd,WM_CLOSE,0,0);m_imageExportQuit=false;}
}

void App::processImageExport()
{
    try {
    if(!m_cliImages.imageExport.directory.empty()&&!m_opening){
        if(!m_seq || (m_shown&&!m_shown->valid())){
            m_cliImages=StartupOptions{};m_imageExportQuit=true;finishImageExport(false,"No readable source sequence");return;
        }
        if(!m_shown)return;
        const auto cli=std::move(m_cliImages);m_cliImages=StartupOptions{};
        openImageExportDialog();m_imageExportOpt=cli.imageExport;m_openImageExport=false;m_imageExportQuit=true;
        if(cli.imageFirst!=std::numeric_limits<int>::min())m_imageFirstNumber=cli.imageFirst;
        if(cli.imageLast!=std::numeric_limits<int>::min())m_imageLastNumber=cli.imageLast;
        if(!startImageExport())finishImageExport(false,m_imageExportStatus);
        return;
    }
    if(!m_imageExportRunning)return;
    if(m_imageWrite.valid()){
        if(m_imageWrite.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        const auto error=m_imageWrite.get();
        if(!error.empty()){finishImageExport(false,error);return;}
        ++m_imageWritten;++m_exportNext;
        if(const auto* limit=_wgetenv(L"SP_TEST_IMAGE_CANCEL_AFTER"))if(m_imageWritten>=_wtoi(limit))m_imageExportCancel=true;
    }
    if(m_imageExportCancel){finishImageExport(false,tr(S::ImageCancelled));return;}
    while(m_exportNext<=m_exportLast&&m_imageSkip[m_exportNext-m_exportFirst])++m_exportNext;   // finished by an earlier run (counted at the start)
    if(m_exportNext>m_exportLast){finishImageExport(true,tr(S::Exported));return;}
    const auto set=m_cache.get(m_exportNext);if(!set)return;
    const auto img=baseImage(set);
    if(!img||!img->valid()){finishImageExport(false,img?img->error:"No image");return;}
    if(set->plan->proxy!=1){finishImageExport(false,"Export requires full-resolution frames");return;}
    if(stackActive()){
        const auto layers=compLayers(set);
        for(const auto& l:layers)if(!l.image||!l.image->valid()){finishImageExport(false,"Missing or unreadable stack layer");return;}
        m_viewer.setComposite(layers,img->width,img->height,img->fullWidth(),img->fullHeight());
    }else{m_viewer.setImage(img);m_viewer.setMatteMode(m_matte);m_viewer.setAlphaMode(alphaModeFor(img));}
    setViewerMasks(set);
    m_viewer.setPremultipliedOutput(false);m_viewer.setFinishing(m_exportFinishSettings,m_seq->frames[m_exportNext].number);deflickerApply(m_seq->frames[m_exportNext].number);
    m_viewer.setDither(m_exportDither);
    // Dithered at 16 bit, with the color already folded with alpha when the file needs it, so the rounding is the last step.
    const bool dither=imageDithered(),fold=dither&&(!m_imageExportOpt.alpha||(m_imageExportOpt.format!=ImageExportFormat::Png16&&m_imageExportOpt.premultiplied));
    std::vector<float> pixels;
    if(!m_viewer.renderFloatToMemory(m_imageExportOpt.linear,pixels,dither?16:0,fold)){finishImageExport(false,"GPU render failed");return;}
    m_index=m_exportNext;
    auto path=m_imageTargets[m_exportNext-m_exportFirst];const auto options=m_imageExportOpt;const auto color=m_imageColorDescription;
    const auto size=m_settings.reframe.size(img->width,img->height);
    m_imageWrite=std::async(std::launch::async,[path,options,color,fold,width=size.first,height=size.second,pixels=std::move(pixels)]{
        std::string error;WriteSequenceImage(path,pixels,width,height,options,color,error,fold);return error;
    });
    }catch(const std::exception& e){finishImageExport(false,e.what());}
}

void App::drawImageExportDialog()
{
    const bool forceClose=m_deliveries.closeImageDialog;m_deliveries.closeImageDialog=false;
    if(m_openImageExport){ImGui::OpenPopup(tr(S::ExportImages));m_openImageExport=false;}
    ImGui::SetNextWindowSize(ImVec2(580*m_dpiScale,0),ImGuiCond_Appearing);
    if(!ImGui::BeginPopupModal(tr(S::ExportImages),nullptr,ImGuiWindowFlags_AlwaysAutoResize))return;
    if(forceClose||(m_queueRunning&&!m_imageExportRunning)){ImGui::CloseCurrentPopup();ImGui::EndPopup();return;}   // between two deliveries
    if(m_imageExportRunning){
        if(m_queueRunning)drawDeliveryRunStatus();
        const float total=float(m_exportLast-m_exportFirst+1);ImGui::ProgressBar((m_imageWritten+m_imageSkipped)/total,ImVec2(-1,0));
        if(m_imageExportOpt.resume)ImGui::Text("%d / %d  (%d %s, %d %s)",m_imageWritten+m_imageSkipped,(int)total,m_imageWritten,tr(S::ImageWrittenWord),m_imageSkipped,tr(S::ImageSkippedWord));
        else ImGui::Text("%d / %d",m_imageWritten,(int)total);
        ImGui::TextWrapped("%s",tr(S::ImagePartialHint));
        ImGui::BeginDisabled(m_imageExportCancel);
        if(ImGui::Button(tr(m_queueRunning?S::DeliveryCancelJob:S::Cancel))){m_imageExportCancel=true;m_deliveries.cancelJob=m_queueRunning;}
        if(m_queueRunning){ImGui::SameLine();if(ImGui::Button(tr(S::DeliveryCancelQueue))){m_imageExportCancel=true;m_deliveries.cancelJob=m_deliveries.cancelAll=true;}}
        ImGui::EndDisabled();
    }else{
        auto& o=m_imageExportOpt;
        const bool editingJob=m_deliveries.editing>=0;
        if(editingJob){   // the destination of a queued delivery: templates
            if(const DeliveryJob* ej=deliveryJob(m_deliveries.editing)){char note[400];snprintf(note,sizeof(note),tr(S::DeliveryEditingNote),ej->name.c_str());ImGui::TextWrapped("%s",note);}
            char dest[2048],pre[1024];strncpy_s(dest,m_deliveryEditDest.c_str(),_TRUNCATE);strncpy_s(pre,m_deliveryEditPrefix.c_str(),_TRUNCATE);
            ImGui::SetNextItemWidth(410*m_dpiScale);if(ImGui::InputText(tr(S::ImageFolder),dest,sizeof(dest)))m_deliveryEditDest=dest;
            ImGui::SetItemTooltip("%s",tr(S::DeliveryTemplateHint));
            if(ImGui::InputText(tr(S::ImagePrefix),pre,sizeof(pre)))m_deliveryEditPrefix=pre;
            ImGui::SetItemTooltip("%s",tr(S::DeliveryTemplateHint));
        }else{
        char directory[2048];strncpy_s(directory,ToUtf8(o.directory).c_str(),_TRUNCATE);
        ImGui::SetNextItemWidth(410*m_dpiScale);if(ImGui::InputText(tr(S::ImageFolder),directory,sizeof(directory)))o.directory=FromUtf8(directory);
        if(ImGui::Button(tr(S::ImageBrowse)))defer([this]{auto p=ShowOpenFileDialog(m_hwnd,true,FromUtf8(tr(S::ImageFolder)).c_str());if(!p.empty())m_imageExportOpt.directory=p;});
        char prefix[256];strncpy_s(prefix,o.prefix.c_str(),_TRUNCATE);if(ImGui::InputText(tr(S::ImagePrefix),prefix,sizeof(prefix)))o.prefix=prefix;
        }
        int format=(int)o.format;const char* formats[]={"PNG 16-bit","TIFF 16-bit","OpenEXR half (16-bit)","OpenEXR float (32-bit)"};
        if(ImGui::Combo(tr(S::ImageFormat),&format,formats,4)){o.format=(ImageExportFormat)format;if(format<2)o.linear=false;o.premultiplied=format>=2;}
        if(format>=2)ImGui::Checkbox(tr(S::ImageLinear),&o.linear);
        ImGui::TextWrapped("%s",tr(o.linear?S::ImageLinearHint:S::ImageDisplayHint));
        ImGui::Checkbox(tr(S::ImageAlpha),&o.alpha);
        if(o.alpha&&format!=0)ImGui::Checkbox(tr(S::ImagePremult),&o.premultiplied);
        ImGui::InputInt(tr(S::ImageFirst),&m_imageFirstNumber);ImGui::InputInt(tr(S::ImageLast),&m_imageLastNumber);
        ImGui::Checkbox(tr(S::ImageSourceNumbers),&o.sourceNumbers);
        if(!o.sourceNumbers)ImGui::InputInt(tr(S::ImageStartNumber),&o.startNumber);
        ImGui::SliderInt(tr(S::ImagePadding),&o.padding,1,12);
        if(!editingJob)ImGui::TextWrapped("%s",ToUtf8(ImageExportName(o,m_imageFirstNumber,0)).c_str());
        ImGui::Checkbox(tr(S::ImageResume),&o.resume);
        ImGui::TextWrapped("%s",tr(o.resume?S::ImageResumeHint:S::ImageOverwriteHint));
        if(!m_imageExportStatus.empty())ImGui::TextWrapped("%s",m_imageExportStatus.c_str());
        if(editingJob){
            if(ImGui::Button(tr(S::DeliverySaveChanges))){saveDeliveryEdit(DeliveryKind::Images);ImGui::CloseCurrentPopup();}
            ImGui::SameLine();if(ImGui::Button(tr(S::Cancel))){m_deliveries.editing=-1;m_deliveries.openRequest=true;ImGui::CloseCurrentPopup();}
        }else{
        if(ImGui::Button(tr(S::ExportImages)))startImageExport();
        ImGui::SameLine();
        if(ImGui::Button(tr(S::DeliveryAddQueue))){addDelivery(DeliveryKind::Images);ImGui::CloseCurrentPopup();}
        ImGui::SetItemTooltip("%s",tr(S::DeliveryAddQueueHint));
        ImGui::SameLine();if(ImGui::Button(tr(S::Close)))ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
}
