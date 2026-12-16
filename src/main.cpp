#include "App.h"
#include "Platform.h"

#include <windows.h>
#include <shellapi.h>

#include <cwchar>
#include <memory>

// Usage:
//   SequencePlayer.exe [--fps <rate>] [--play] [--proxy 2|4] [--config <file.ocio | ocio://name>] [--display <name>] [--view <name>] [path]
//   SequencePlayer.exe <path> --export <out.mp4|out.mov> [--codec h264|h265|prores-proxy|prores-lt|prores|prores-hq|prores-4444|gif|apng|webp] [--anim loops=0,colors=256,palette=global|frame,dither=bayer:3,alpha=opaque|keep,background=white|black|viewer|#rrggbb,...] [--nvenc] [--alpha [--premultiplied]]
//   SequencePlayer.exe --batch <folder> [--out-dir <folder>] [--codec ...] [--nvenc] [--overwrite]   (recursive)
//   Export and batch: [--aspect 2.39:1|2:1|1.85:1|16:9|4:3|1:1|4:5|9:16 [--bars]] [--burn-in name,frame,timecode,date] [--burn-text "..."]
//                     [--denoise oidn|oidn-cpu|oidn-gpu|optix|optix-temporal]   (Open Image Denoise must have been downloaded once)
//   SequencePlayer.exe <project.lbsp> --run-deliveries [--stop-on-error] [--deliveries-report <file>]   (runs the enabled jobs of the queue; exit 1 if one failed)
//   SequencePlayer.exe <path> --export-images <folder> [--image-format png16|tiff16|exr-half|exr-float] [--linear (EXR only)] [--image-prefix <name>] [--start-number <n>] [--padding <digits>]
//                     [--range-in <frame>] [--range-out <frame>] [--no-image-alpha] [--image-premultiplied] [--image-resume]   (--image-resume: keep the finished frames of an interrupted run)
//   Export: [--motion-blur]   (motion blur with the settings of the Filters panel)
//   EXR: [--layer <name>] [--crypto-layer CryptoObject] [--matte ids|overlay|masked|matte] [--select name1,name2]
//        [--crypto-seq <frame of a Cryptomatte sequence>]   (external matte, matched by frame number)
//   SequencePlayer.exe --register | --unregister     (used by the installer)
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring path;
    double fps = 0.0;
    bool play = false;
    std::wstring config;
    StartupOptions opts;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--register") return RegisterFileAssociations() ? 0 : 1;
        if (a == L"--unregister") return UnregisterFileAssociations() ? 0 : 1;
        if (a == L"--fps" && i + 1 < argc) fps = _wtof(argv[++i]);
        else if (a == L"--play") play = true;
        else if (a == L"--config" && i + 1 < argc) config = argv[++i];
        else if (a == L"--display" && i + 1 < argc) opts.display = ToUtf8(argv[++i]);
        else if (a == L"--view" && i + 1 < argc) opts.view = ToUtf8(argv[++i]);
        else if (a == L"--export" && i + 1 < argc) opts.exportPath = argv[++i];
        else if (a == L"--export-images" && i + 1 < argc) opts.imageExport.directory=argv[++i];
        else if (a == L"--image-format" && i + 1 < argc) {
            const std::wstring format=argv[++i];
            if(format==L"png16")opts.imageExport.format=ImageExportFormat::Png16;
            else if(format==L"tiff16")opts.imageExport.format=ImageExportFormat::Tiff16;
            else if(format==L"exr-half")opts.imageExport.format=ImageExportFormat::ExrHalf;
            else if(format==L"exr-float")opts.imageExport.format=ImageExportFormat::ExrFloat;
            else {LocalFree(argv);return 1;}
        }
        else if (a == L"--linear") opts.imageExport.linear=true;
        else if (a == L"--image-resume") opts.imageExport.resume=true;
        else if (a == L"--image-prefix" && i + 1 < argc) opts.imageExport.prefix=ToUtf8(argv[++i]);
        else if (a == L"--start-number" && i + 1 < argc) {opts.imageExport.sourceNumbers=false;opts.imageExport.startNumber=_wtoi(argv[++i]);}
        else if (a == L"--padding" && i + 1 < argc) opts.imageExport.padding=_wtoi(argv[++i]);
        else if (a == L"--range-in" && i + 1 < argc) opts.imageFirst=_wtoi(argv[++i]);
        else if (a == L"--range-out" && i + 1 < argc) opts.imageLast=_wtoi(argv[++i]);
        else if (a == L"--no-image-alpha") opts.imageExport.alpha=false;
        else if (a == L"--image-premultiplied") opts.imageExport.premultiplied=true;
        else if (a == L"--codec" && i + 1 < argc) opts.exportCodec = ToUtf8(argv[++i]);
        else if (a == L"--anim" && i + 1 < argc) opts.exportAnim = ToUtf8(argv[++i]);
        else if (a == L"--nvenc") opts.exportHardware = true;
        else if (a == L"--alpha") opts.exportAlpha = true;
        else if (a == L"--premultiplied") opts.exportPremultiplied = true;
        else if (a == L"--batch" && i + 1 < argc) opts.batchRoot = argv[++i];
        else if (a == L"--out-dir" && i + 1 < argc) opts.batchOutDir = argv[++i];
        else if (a == L"--overwrite") opts.overwrite = true;
        else if (a == L"--proxy" && i + 1 < argc) opts.proxy = _wtoi(argv[++i]);
        else if (a == L"--layer" && i + 1 < argc) opts.layer = ToUtf8(argv[++i]);
        else if (a == L"--matte" && i + 1 < argc) opts.matte = ToUtf8(argv[++i]);
        else if (a == L"--crypto-layer" && i + 1 < argc) opts.cryptoLayer = ToUtf8(argv[++i]);
        else if (a == L"--select" && i + 1 < argc) opts.cryptoSelect = ToUtf8(argv[++i]);
        else if (a == L"--crypto-seq" && i + 1 < argc) opts.matteSeq = argv[++i];
        else if (a == L"--aspect" && i + 1 < argc) opts.aspect = ToUtf8(argv[++i]);
        else if (a == L"--bars") opts.aspectBars = true;
        else if (a == L"--burn-in" && i + 1 < argc) opts.burnIn = ToUtf8(argv[++i]);
        else if (a == L"--burn-text" && i + 1 < argc) opts.burnText = ToUtf8(argv[++i]);
        else if (a == L"--denoise" && i + 1 < argc) opts.denoise = ToUtf8(argv[++i]);
        else if (a == L"--run-deliveries") opts.runDeliveries = true;
        else if (a == L"--stop-on-error") opts.stopOnError = true;
        else if (a == L"--deliveries-report" && i + 1 < argc) opts.deliveriesReport = argv[++i];
        else if (a == L"--motion-blur") opts.motionBlur = true;
        else if (path.empty()) path = a;
    }
    LocalFree(argv);
    if(!opts.imageExport.directory.empty()&&(!opts.exportPath.empty()||!opts.batchRoot.empty()))return 1;
    if(opts.runDeliveries&&(!opts.imageExport.directory.empty()||!opts.exportPath.empty()||!opts.batchRoot.empty()))return 1;

    // App is large (holds caches/threads); keep it off the stack.
    auto app = std::make_unique<App>();
    opts.config = ToUtf8(config);
    return app->run(path, fps, play, opts);
}
