#include "App.h"
#include "I18n.h"
#include "Platform.h"
#include <algorithm>

App::EditState App::captureEditState() const
{
    EditState s;
    s.filters=m_settings; s.denoise=m_denoise; s.bloom=m_bloom; s.motionBlur=m_motionBlur;
    s.managed=m_colorManaged; s.inputChosen=m_inputUserChosen;
    s.config=m_color.source(); s.input=m_color.input; s.display=m_color.display; s.view=m_color.view; s.look=m_color.look;
    s.lut=m_color.lutPath; s.lutPosition=m_color.lutPosition; s.exposure=m_exposure; s.gamma=m_gamma;
    s.alpha=m_alphaOverride; s.layer=m_layer; s.crypto=m_crypto; s.matte=m_matte; s.selection=m_cryptoSel;
    s.stack=m_stack;
    // Derived keys are rebuilt after restoring parameters; exclude them from equality.
    for(auto& l:s.stack) l.loadKey.clear();
    s.matteSeq=m_matteSeq; s.matteFiles=m_matteFiles;
    s.motionSeq=m_mvSeq; s.motionFiles=m_mvFiles; s.maskSeq=m_bloomMaskSeq; s.maskFiles=m_bloomMaskFiles;
    s.albedo=m_guideAlbedo; s.normal=m_guideNormal; s.flow=m_guideFlow;
    s.maskLayer=m_bloomMaskLayer; s.maskSource=m_bloomMaskSource; s.maskStack=m_bloomMaskStackId;
    s.maskChannel=m_bloomMaskChannel; s.maskTarget=m_bloomMaskTarget; s.maskInvert=m_bloomMaskInvert;
    s.shots=m_cuts.list;
    return s;
}

void App::trackEdits(bool dragging)
{
    if(!m_seq || exporting() || m_batchRunning || m_opening) return;
    m_editHistory.observe(captureEditState(),dragging);
}

bool App::restoreEditState(const EditState& s)
{
    const EditState old=captureEditState();
    const bool configChanged=s.config!=old.config;
    ColorManager check=m_color;
    if((configChanged && !check.load(s.config)) || (s.lut!=old.lut && !s.lut.empty() && !check.checkLut(s.lut))) {
        showToast(check.error(),true); return false;
    }
    if(s.bloom || std::any_of(s.stack.begin(),s.stack.end(),[](const auto& l){return l.bloom;})) {
        std::string err; if(!LoadBloomPlugin(err)) { showToast(err,true); return false; }
    }
    if(configChanged) loadConfig(s.config);
    static_cast<FilterSettings&>(m_settings)=s.filters;
    m_denoise=s.denoise; m_bloom=s.bloom; m_motionBlur=s.motionBlur;
    if(bloomInUse() && BloomPluginLoaded()) BloomSetBackend(m_settings.bloomBackend);
    m_colorManaged=s.managed; m_inputUserChosen=s.inputChosen;
    m_color.input=s.input; m_color.display=s.display; m_color.view=s.view; m_color.look=s.look;
    m_color.lutPath=s.lut; m_color.lutPosition=s.lutPosition; m_settings.lutPosition=(int)s.lutPosition;
    m_exposure=s.exposure; m_gamma=s.gamma; m_alphaOverride=s.alpha;
    m_layer=s.layer; m_crypto=s.crypto; m_matte=s.matte; m_cryptoSel=s.selection;
    m_stack=s.stack;
    m_stackSel=std::clamp(m_stackSel,0,std::max(0,(int)m_stack.size()-1));
    for(const auto& l:m_stack) m_stackNextId=std::max(m_stackNextId,l.id+1);
    m_matteSeq=s.matteSeq; m_matteFiles=s.matteFiles;
    if(old.matteSeq!=s.matteSeq) m_matteInfo=s.matteSeq ? ReadExrInfo(s.matteSeq->frames[0].path) : ExrInfo{};
    m_mvSeq=s.motionSeq; m_mvFiles=s.motionFiles;
    if(old.motionSeq!=s.motionSeq) m_mvLayers=s.motionSeq ? ReadExrInfo(s.motionSeq->frames[0].path).layers : std::vector<ExrLayer>{};
    m_bloomMaskSeq=s.maskSeq; m_bloomMaskFiles=s.maskFiles;
    auto missing=[](const auto& files){return files ? (int)std::count(files->begin(),files->end(),std::wstring()) : 0;};
    m_matteMissing=missing(m_matteFiles); m_mvMissing=missing(m_mvFiles); m_bloomMaskMissing=missing(m_bloomMaskFiles);
    m_guideAlbedo=s.albedo; m_guideNormal=s.normal; m_guideFlow=s.flow;
    m_bloomMaskLayer=s.maskLayer; m_bloomMaskSource=s.maskSource; m_bloomMaskStackId=s.maskStack;
    m_bloomMaskChannel=s.maskChannel; m_bloomMaskTarget=s.maskTarget; m_bloomMaskInvert=s.maskInvert;
    // Exposure/gamma and GPU finishing reuse textures. Other decode keys are compared
    // by FrameCache, so unchanged layers survive an undo of a stack/filter edit.
    if(old.shots!=s.shots) { m_cuts.list=s.shots; shotsChanged(); }
    EditState a=old,b=s;
    a.shots.clear(); b.shots.clear();
    a.filters.finishing=b.filters.finishing=FinishingSettings{};
    a.filters.dither=b.filters.dither=DitherSettings{};
    a.filters.deflicker=b.filters.deflicker=DeflickerSettings{};   // only changes the gains derived from the measurements
    a.filters.grade=b.filters.grade=GradeSettings{};
    a.filters.reframe=b.filters.reframe=ReframeSettings{};
    a.config=b.config="";a.input=b.input="";a.display=b.display="";a.view=b.view="";a.look=b.look="";a.lut=b.lut="";
    a.exposure=b.exposure=0; a.gamma=b.gamma=1; a.alpha=b.alpha=-1;
    a.managed=b.managed=true;a.inputChosen=b.inputChosen=false;a.lutPosition=b.lutPosition=LutPosition::Display;
    if(!(a==b)) { if(m_bloomPreview) m_bloomPreview->clear(); applyLoadOptions(); }
    // Stack keys are derived; rebuilding the plan is cheap and reuses identical pixels.
    if(!m_stack.empty()) applyLoadPlan();
    if(old.layer!=s.layer && compareActive()) setCompare(m_cmpSeq->frames[0].path,false);
    const bool colorChanged=configChanged || old.input!=s.input || old.display!=s.display || old.view!=s.view ||
        old.look!=s.look || old.lut!=s.lut || old.lutPosition!=s.lutPosition || old.managed!=s.managed || old.stack!=s.stack;
    if(colorChanged) { m_prebuiltGpu.reset(); m_colorDirty=true; }
    m_viewer.setMatteMode(m_matte); m_viewer.setAlphaMode(alphaModeFor(m_shown));
    if(!denoiseInUse()) ReleaseDenoisers();
    if(!bloomInUse()) ReleaseBloom();
    if(!motionBlurInUse()) ReleaseMotion();
    m_renderFrames=3;
    return true;
}

void App::undoEdit(bool redo)
{
    if(!m_seq || exporting() || m_batchRunning || m_opening) return;
    trackEdits(false);
    const auto state=redo ? m_editHistory.redo() : m_editHistory.undo();
    if(!state) return;
    if(!restoreEditState(*state)) { if(redo) m_editHistory.undo(); else m_editHistory.redo(); return; }
    showToast(tr(redo?S::Redo:S::Undo));
}
