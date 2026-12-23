<p align="center"><img src="res/logo.png" width="128" alt="Layerbase Sequence Player"></p>

# Layerbase Sequence Player

**Fast image sequence player for Windows, with OpenColorIO (ACES 2.0 / 1.3, AgX), multi-layer EXR, Cryptomatte and movie export.**
Free and open source ([MIT](LICENSE.txt)) · by [Layerbase Luxury Vision](https://layerbase.it) · English and Italian interface

**[⬇ Download the latest release](https://github.com/polloviz/Layerbase-Sequence-Player/releases/latest)** — installer or portable zip · Windows 10/11 64-bit, OpenGL 4.1 GPU

What it does and why it's useful: **[FEATURES.md](FEATURES.md)**.

Planned features and startup-performance requirements: **[ROADMAP.md](ROADMAP.md)** (Italian).

## Features

- **Defirefly (Filters):** remove isolated bright outliers before proxy downsampling, denoise and Bloom. Relative threshold, 1?4 source-pixel radius, strength and a viewer-only affected-pixel preview. Applies to A and AOV layers; preserves alpha and leaves B unchanged. CPU processing is cached and runs only when enabled. Integer inputs use linearized sRGB; HDR uses file values. Small legitimate highlights can also be affected.

- **Finishing (Filters → Finishing):** GPU sharpen (amount, source-pixel radius, threshold, halo protection), debanding (amount, radius, threshold, edge/texture protection), vignette (EV, radius, softness, roundness, center) and fixed/animated grain (size, roughness, color, shadow/highlight distribution, seed). Each has a switch and parameter reset; a global bypass and viewer-only detail/difference previews help comparison. Applied globally to A or to the final AOV composite; B stays unchanged. Parameters are remembered, effects start disabled.
- **Output dither (Filters → Finishing → Output dither):** adds a little noise just before the picture is rounded to an 8, 10 or 16-bit output, so smooth gradients do not band. It is separate from film grain and from debanding. Applies to movie export (at the codec's depth), 16-bit PNG/TIFF sequences and Save frame / copy; never to EXR, scene-linear output or alpha. Triangular noise or an 8x8 ordered pattern, intensity in output steps (1 = usual), the same pattern on every frame or one that changes with the source frame, seed. Preview, seek, reverse playback and export give the same result. It can be limited with a filter mask, and it is saved in the project and in undo. *Simulate output depth* shows the viewer rounded to 8, 10 or 6 bit (6 is exaggerated, to make the effect easy to see; use 100% zoom). Video codecs convert RGB to YUV after the dither, so triangular noise works best, and exporting below 100% scale weakens it (a notice is shown). When dither is on and the output is 8 bit, frames reach FFmpeg already at 8 bit, so FFmpeg's own dither is not added on top.
- **Motion blur (Filters → Motion blur):** adds blur along the movement, like a shutter left open. It uses motion vectors rendered with the sequence when they exist (an EXR layer or a separate sequence) and otherwise estimates the motion from the neighbouring frames with a built-in CPU optical flow, so no GPU is needed. Controls: *Shutter angle* (180 = half a frame of motion, 360 = a full frame), *Shutter position* (centered on the frame, opens at it or closes at it), *Intensity*, *Samples*, *Maximum radius*. The motion source (shared with the temporal denoise) is Auto, Estimate, or a separate motion vector sequence, with Invert, Flip Y, vector scale and vectors span for other conventions; estimation quality is Fast, Balanced or High, and samples along each streak are Draft, Normal or High. Estimated motion is kept in the disk cache, so changing the shutter or intensity does not estimate again. It never crosses confirmed shot boundaries, numbering gaps or the ends of the sequence: a frame with one usable neighbour is blurred on one side, a frame with none stays sharp and the reason is logged. Applied after denoise and defirefly, before Bloom&Glare; each AOV stack layer has its own switch; the common filter mask applies. An export warns before starting when motion is not available. Estimated motion is less clean than rendered vectors: the edges of fast objects can be ragged and small fast objects can be missed. NVIDIA hardware optical flow is not used by this filter yet.
- **Deflicker (Filters → Deflicker):** evens out frame-to-frame exposure flicker. Press *Analyse* first (all frames or In/Out): nothing is measured until then, and opening a project never analyses. The measurements are saved in the project. *Window* (frames averaged for the reference), *Strength* and *Largest correction (stops)* change the result at once, with no new analysis; the correction can be luminance only or per channel (which also removes color flicker); a bypass shows before/after and a plot compares measured and corrected values. The reference never crosses a confirmed shot boundary or a numbering gap, and slow fades and ramps are preserved. Frames not analysed, changed on disk since the analysis or not measurable get no correction: the row says how many, and an export warns before starting. It needs OCIO color management with a working space, and it applies to the composite when an AOV stack is active. Preview, seek, reverse playback and every export give the same result. The common filter mask limits where the correction is applied; choosing which pixels are measured is not available yet. It is not applied in multi-sequence batch conversion, and command-line exports need a project file that holds the measurements.
- **Bloom&Glare (Filters → Bloom, optional paid plugin):** lens bloom and star glare computed on the GPU (Direct3D 11 FFT convolution) on the scene-linear frame, before OCIO. Presets (Natural, Glow only, Dreamy, Star) to start from; glow and rays each have their own amount and size, so changing one leaves the other alone; the rays can be kept to the brighter lights only; the *Selected lights* view shows what the threshold lets through. Masks (AOV/EXR layers, sequences or Cryptomatte), resolution (automatic by default) and device are under *Advanced*. Projects saved with 1.9 or earlier render as they did and are converted, with the same look, when a control is changed. The plugin (`LayerbaseBloom.dll`) ships with the player but is **not open source**: without a license it runs as a demo (viewer watermark, export blocked); a perpetual license for up to 3 computers is sold at [Gumroad](https://paologiuliani.gumroad.com/l/bloomglare). It is loaded only when the Bloom tab is used, so startup is unaffected.
- **Alpha backgrounds (main menu → Viewer background):** black, white, custom display color, adjustable checkerboard or a display-ready PNG/JPEG/TIFF reference stretched to the frame. Reference loading is explicit; after restart use *Reload saved reference*. Captures, scopes and exports exclude the verification background. Color management operates on straight RGB, with display compositing afterwards, for consistent straight/premultiplied edges.
- **Formats:** EXR (half/float, all compressions, data/display window, multi-layer, multi-part), DPX (8/10/12/16-bit), TIFF (8/16-bit, half/float), PNG (8/16-bit), JPEG, TGA, BMP, HDR, PSD.
- **Sequences:** opening any file (`shot.1001.exr`, also `render_1001_v02.exr`) loads the whole sequence in the folder, starting from that frame. Gaps in numbering are allowed. Files or folders can be dropped onto the window. Selecting several frames in File Explorer and pressing Enter opens a single window.
- **Fast startup:** a single static exe. The first frame starts decoding *before* the window is created; a multi-threaded cache fills RAM in the background (timeline: blue = cached, red = error).
- **Disk cache (Settings):** proxies, PNG/TIFF frames and the results of denoise, Bloom&Glare, defirefly and motion blur (including estimated motion) are kept on disk, so sequences and projects already viewed open and export faster. Full-resolution EXR is not stored, because reading it back is not faster than decoding it, and the grade is never stored. An entry is reused only when the source file is unchanged (path, size, modification time) and every setting that changes pixels is the same; a new render is always decoded again. Temporal OptiX denoise, Bloom&Glare demo frames, failed frames and files written in the last few seconds are not cached. Settings: on/off, size limit (default 10 GB, 0 = off), folder, show size, clear. The default folder is `%LOCALAPPDATA%\SequencePlayer\cache`, or `data\cache` in portable mode. When the limit is reached the least recently used entries are deleted in the background; writes are in the background at low priority and wait while the current frame decodes. Nothing is scanned at launch. On a 4K test a 16-bit PNG took 990 ms to decode and 92 ms from the cache, and a project with defirefly showed its first image in about 0.6 s instead of 1.7 s.
- **Color (OCIO 2.5, transform on the GPU):**
  - built-in configs: **ACES 2.0** Studio/CG (default), ACES 1.3 and all the others shipped with OCIO;
  - **custom config.ocio** (*Config → Load custom config.ocio…* or `--config`): uses its color spaces, displays, views, looks and file rules; recent configs stay in the menu;
  - config from the `$OCIO` environment variable;
  - **AgX:** installed **Blender** configs appear in the Config menu (original AgX with its looks, Filmic…); on top of that the View menu of *any* config offers *AgX / AgX Punchy / AgX Golden · built-in* (Blender/Filament formulation, SDR sRGB, Rec.1886 or Display P3 depending on the display);
  - Input (searchable, grouped by family), Display, View, Look, exposure (EV) and gamma;
  - automatic input: EXR/HDR → `scene_linear` (ACEScg), integer formats → sRGB; custom configs use their file rules. The last choice is remembered per config and per format class;
  - **OCIO** button to turn color management off.
- **LUT:** the *LUT* button (top bar) loads a LUT file in any format OpenColorIO reads (`.cube`, `.3dl`, `.csp`, `.spi1d`/`.spi3d`, `.clf`, `.cc`…), applied after the view on the display output (creative LUTs made for Rec.709/sRGB) or before it, in the config's grading space (`color_timing` role, ACEScct in the ACES configs). With OCIO off the LUT is applied to the file values. It applies to playback, frame captures, export and batch conversion; recent LUTs stay in the menu.
- **Alpha:** for sequences with an alpha channel, the *α* menu (bottom bar) says whether the color is *straight* or *premultiplied*. Automatic: premultiplied, which is what renderers write (Cinema 4D too, unless *Straight Alpha* is on), except TIFF files that declare straight alpha. Images are composited over the chosen viewer background; captures and exports without alpha use black. ProRes 4444 with alpha is written with straight color (default, what Premiere Pro and Final Cut expect) or premultiplied, chosen in the export dialog.
- **Playback:** default **30 fps** (presets 12–120 or custom), loop / once / ping-pong, In/Out points (buttons beside the transport, I/O keys; click the In/Out label to clear), reverse playback, actual fps shown while playing. While playing, the next frame is sent to the GPU from a background thread, so large frames and AOV stacks do not stall the interface.
- **Playback resolution:** the *1:1 / 1:2 / 1:4* menu (bottom bar, or `--proxy 2|4`) decodes frames at half or quarter size: 4× or 16× less cache memory and GPU traffic, useful for 4K+ renders and AOV stacks. The image keeps its size on screen, the pixel inspector shows file coordinates, and export always reads full resolution.
- **Viewing:** fit/100%, wheel zoom around the cursor, pan, R/G/B/A/Luma channels, pixel inspector (float values under the cursor), fullscreen, hideable UI.
- **Command palette (Ctrl+P):** search actions, EXR layers and recent sequences from one keyboard-driven panel. Search understands abbreviated names, Italian and English keywords, and unaccented Italian text. Up/Down selects a result, Enter runs it, Esc closes the panel. Commands that need an open sequence or a readable frame explain why they are unavailable. The welcome screen also offers one-click opening and your three most recent sequences.
- **Current frame:** the buttons beside the frame number copy the frame to the clipboard (Ctrl+C), save it as PNG, JPEG or 16-bit TIFF (Ctrl+S), or show its file selected in File Explorer (Ctrl+Shift+R). Copies and saves are at full resolution (also with a playback proxy) with everything applied in the viewer: color, LUT, exposure, gamma, channel, layer, mask, AOV stack.
- **Replacing the open sequence:** opening or dropping another sequence asks for confirmation first and lists what would be lost (AOV stack, In/Out, Cryptomatte selection…). It can be turned off in the dialog or in Settings.
- **Live refresh:** while a render writes into the folder of the open sequence, new frames appear on the timeline by themselves and re-rendered or unreadable frames are read again; playback keeps going and an In/Out range that reached the end extends with it. Sequences tied to it (AOV passes, Cryptomatte, compare) follow. The folder is watched only once the first frame is on screen; it can be turned off in Settings.
- **Versions:** a `v<number>` in the file or folder name (`shot_v002.1001.exr`, `renders\v002\shot.1001.exr`) shows a version menu next to the frame number; Alt+Up / Alt+Down open the newer / older version keeping the frame, In/Out, input color space, Cryptomatte selection, AOV stack and compare.
- **A/B compare:** the *A/B* button (bottom bar) compares the open sequence with another sequence or one of its versions, matched by frame number: wipe (drag the line), side by side, difference of the file values (amplified) or toggle. W changes the mode, X swaps A and B. B goes through the same view from its own input space and shows the same EXR layer. Captures and exports use A.
- **QC:** the *QC* button (bottom bar) shows NaN, Inf and negative pixels (N, with a pixel count on the still frame), false color bands of the display luminance (E), zebra on clipped whites and crushed blacks (Z); scopes (H: waveform, histogram, vectorscope of the frame as viewed); guides (aspect masks 2.39:1 to 9:16, safe areas, rule of thirds, center cross); and the frame report. Checks are drawn only in the viewer, never in captures or exports.
- **Metadata (Ctrl+I):** the *Info* panel lists the header of the current frame's file (every EXR attribute of every part: renderer, camera, render settings, including the JSON Octane writes; TIFF tags), with a search field and *Copy all*.
- **Frame report:** missing frame numbers (also marked on the timeline), empty or much smaller files, frames that cannot be read; *Read every frame* decodes the whole sequence in the background to find damaged files; click an entry to go to that frame, *Copy report* for the render farm.
- **Timeline thumbnails (main menu → Timeline thumbnails):** two options, both saved in preferences: a preview of the frame under the cursor (on by default) and a filmstrip row above the timeline (off by default). Thumbnails show the source image through the current input and display/view, without grade, filters, masks or the AOV stack, so they do not change when a slider moves. They are made in the background, only for visible frames and at low priority; they pause during export and batch, and during playback only cached ones are used. Nothing is created while both options are off. The filmstrip fits as many pictures as the width allows, clicking or dragging on it scrubs, and the In/Out shading covers it. Placeholders: gray = not made yet, amber crossed box = missing frame, red crossed box = unreadable frame. They are kept in memory only (about 32 MB) and rebuilt when the sequence, a live refresh or the color setup changes.
- **Shots (main menu → Shots…):** finds cuts, fades/dissolves and numbering gaps for navigation and for temporal filters. It runs only when you press *Analyse* (whole sequence or In to Out), in the background, with progress and cancel, and never changes the sequence, the range or playback. *Sensitivity* sets how many candidates are proposed; analysing again with another sensitivity reuses what was already read. Flashes, fades, light changes, slow pans and fast motion are not taken for cuts. Each candidate shows its frame, kind, confidence and state; click to jump, then confirm, reject or remove it, *Confirm all* (cuts and gaps only), or add/remove a boundary at the current frame. Confirmed boundaries are solid cyan on the timeline and proposed ones dashed amber, also across the filmstrip; PageUp / PageDown go to the previous / next boundary, and *Set In/Out to the current shot* sets the range. They are saved in the `.lbsp` project with the analysis parameters and the identity of the analysed files, edits are undoable, and a warning appears if the sequence changed since the analysis. Confirmed boundaries are respected by the temporal filters: OptiX temporal denoise restarts its chain, deflicker does not smooth across them and motion blur does not estimate across them.
- **Movie export (Ctrl+E):** H.264 and H.265 (MP4, x264/x265 or NVIDIA NVENC), ProRes 422 Proxy/LT/422/HQ and 4444 (MOV). Color is applied exactly as displayed (input → display/view, look, exposure, gamma, channel) on the GPU; H.265 and ProRes are fed 16 bits per channel. Files are tagged with the display primaries/transfer (sRGB, Rec.1886, P3, Rec.2020, PQ). Full range or In/Out, 100/50/25% scale, frame rate. **Framing:** crop to an aspect ratio (2.39:1, 2:1, 1.85:1, 16:9, 4:3, 1:1, 4:5, 9:16) or keep the frame with black bars. **Burn-in:** shot name, frame number, timecode, date and a custom text in the corners (on the bars when there are bars). **FFmpeg is included**; another build can be chosen in the export dialog (also searched in PATH, `C:\FFMPEG\bin`, winget, choco).
- **Animated GIF, APNG and WebP:** formats of the movie export dialog next to H.264, H.265 and ProRes, with the same range, frame rate, size, framing, burn-in and color; also in batch conversion. Choose *Loop* (forever, once, N times) and *Max width*. GIF has up to 256 colors and on/off transparency (alpha threshold), times frames in 1/100 s (24 fps becomes 25 fps, and the dialog says so), and uses one palette for the whole clip (two passes, stable colors) or one per frame, with palette dither none, Bayer or error diffusion (Sierra, Floyd-Steinberg). APNG is lossless 8-bit with full alpha and makes large files. WebP is lossless or lossy (quality, effort), with full alpha and small files. Transparency is an explicit choice: fill with black, white, a color or the viewer background, or keep it. The palette dither replaces the output dither for GIF, and output dither is not applied to lossy WebP. These files carry no color tag, so viewers assume sRGB, and a note appears when the display is not sRGB-like. A lower frame rate than the shot skips frames and keeps the duration; a higher one plays faster. Limits are reported before the export starts (GIF: 2000 frames and 4 megapixels per frame; APNG: 10000 frames and 16 megapixels; WebP: 5000 frames and 16383 pixels per side). The file appears only when the export succeeds, and the completion message shows its size.
- **Multi-layer EXR:** layers and multi-part files are listed in the *Layer* menu (bottom bar); the selected layer is shown and exported (XYZ vectors and single channels such as Z are shown as RGB / gray). The layer stays selected when opening another shot that contains it.
- **Cryptomatte:** the *Cryptomatte* button (bottom bar) opens the panel: layer (CryptoObject/Material/Asset), *IDs* (colors per object), *Overlay*, *Masked* (only the selection, composited after the view using its coverage), *Matte* (black and white mask). Select objects by clicking in the viewer or from the manifest list (searchable). The mask applies to playback and export; in ProRes 4444 it can become the alpha channel. Channel names are matched case-insensitively (Octane writes `.r/.g/.b/.a`). A Cryptomatte-only file opens in IDs mode.
  - **External Cryptomatte sequence:** with a sequence open, *Load Cryptomatte sequence…* (panel or menu) masks it with the Cryptomatte of another sequence (e.g. Octane's `cm-*` pass). Frames are matched by number (by position if the numbering differs); a different resolution is scaled. Works with a beauty in any format. Opening another shot removes the external matte, so it does not apply to batch conversion.
- **AOV stack:** the *Stack* button (bottom bar) opens the panel. *Add layer* stacks AOVs of the open EXR, or other sequences holding one pass each (multi-select, or drop them on the window while the panel is open; frames are matched by number, a different resolution is stretched). Each layer has its own visibility, EXR layer, input color space, blend mode (*Normal*, *Add*, *Subtract*, *Multiply*, *Screen*), opacity and exposure; drag rows to reorder. Layers are converted to the config's scene-linear working space (`scene_linear` role), blended there on the GPU, and the view transform runs once on the result, for playback and export. Layers read from the same EXR are decoded in one pass; the stack costs nothing until it is used. Cryptomatte is not available while the stack is active; opening another shot closes the stack.
- **Denoise:** the *Filters* button (bottom bar) removes render noise from the viewed sequence with **Intel Open Image Denoise** (CPU, or GPU through CUDA / HIP / SYCL) or **NVIDIA OptiX** (GPU). Each frame is denoised once and then plays from the cache; captures, exports and batch conversion (*Denoise every sequence*, or `--denoise`) use the denoised frames. Albedo and normal passes of the same EXR (e.g. Cycles *Denoising Albedo* / *Denoising Normal*) are picked automatically as guides, or chosen in the panel. **OptiX temporal** removes the flicker between frames: frames are denoised in order, each with the previous denoised frame moved by the **motion vector AOV**, a layer of the EXR (e.g. the Cycles *Vector* pass) or a sequence of its own matched by frame number (*Invert* / *Flip Y* adapt other conventions). Without an AOV the motion is estimated from the frames by the **NVIDIA Optical Flow** unit of the GPU (GeForce RTX 20 / GTX 16 or later, part of the driver); vectors in flat areas, where there is nothing to match, are dropped. *Reduce trails* (on by default) keeps the result within the colors of the frame denoised on its own wherever the previous frame does not match (uncovered areas, missing or wrong motion), so moving objects leave no trails. With parallel decoding a frame waits for the one before it while that is in progress; a jump in the timeline starts a new chain, whose first frame is denoised on its own. *Strength* mixes the result with the original frame. In the **AOV stack** each layer has its own *Denoise* switch (guides from its own file). Integer formats are linearized from sRGB for the denoiser and encoded back; alpha is kept. Open Image Denoise is not bundled: the first use asks before downloading the official release (57 MB, from github.com/RenderKit/oidn, SHA-256 verified) into `%LOCALAPPDATA%\SequencePlayer`. OptiX is part of the NVIDIA driver (R535 or later), nothing is downloaded. Nothing is loaded until the first frame is denoised, so startup is unaffected. B of an A/B compare stays as it is, for a before/after.
- **Batch conversion (Ctrl+B):** add sequences (multi-select), a folder (with subfolders) or drop several files/folders on the window; every sequence found is converted with the same settings (format, quality, size, fps, layer, color). Output next to each sequence or into one folder, skipping existing files, with per-sequence status.
- **Deliveries (main menu → Deliveries…):** *Add to queue* in the movie and image export dialogs stores the current look and output settings as a job without rendering. A job's look is frozen when it is added, so later edits to the shot do not change it; *Update look* (one job) or *Update all looks* takes the current look, and the window shows when a job's look differs from the current one. Name and folder templates accept `{shot}`, `{version}`, `{job}`, `{codec}`, `{format}`, `{width}`, `{height}` and `{date}`, and the resolved path is shown live. A job whose output would overwrite another job's output, an existing file or a source image is refused before rendering, with the reason; a movie job can be set to replace its file and an image job can resume. *Run all* / *Run selected* render one job at a time, with the states prepared, running, done, cancelled, failed and skipped; you can cancel a job or the queue, retry, duplicate, reorder, disable a job with its checkbox, and tick *Stop on error*. Your own look, range and export settings come back afterwards. The queue is saved in the project file and never runs by itself when a project opens.
- **Windows integration:** the installer registers the formats → the player appears in **"Open with"** and in **Default apps**; for extensions without an associated program (often `.exr`, `.dpx`) it becomes the default. Windows does not let programs make themselves the default for extensions that are already associated: *Set as default app…* (Settings) opens the right Windows page.
- **Portable mode:** `portable.txt` next to the exe keeps settings in a `data` folder beside it, with nothing written to the registry.
- **Update check:** at most once a day, `installer/version.json` is read from this repository; a newer version shows a dismissible banner. It can be turned off in Settings; no personal data or statistics are sent.

## Shortcuts

| Key | Action |
|---|---|
| Ctrl+P | search actions, EXR layers and recent sequences |
| Space | play / pause |
| J / K / L | reverse / stop / forward |
| ← / → (Shift = 10) | previous / next frame |
| Home / End | first / last frame |
| PageUp / PageDown | previous / next shot boundary |
| I / O / U | set in / set out / clear |
| F, 1, 2, 3 | fit, 100%, 200%, 50% |
| Wheel, drag (left/middle) | zoom, pan |
| R G B A Y, C | channels, back to RGB |
| `-` `+` (or `[` `]`), Backspace | exposure ±0.5 EV, reset exposure/gamma |
| Tab | hide interface |
| F11 / Enter / double-click | fullscreen |
| Ctrl+C / Ctrl+S | copy the frame to the clipboard / save it as an image |
| Ctrl+Shift+R | show the frame's file in File Explorer |
| Alt+Up / Alt+Down | newer / older version |
| W, X | A/B compare mode, swap A and B |
| N / E / Z | NaN-Inf-negative check / false color / zebra |
| H | scopes |
| Ctrl+I | metadata panel |
| Ctrl+O / Ctrl+Shift+O | open file / folder |
| Ctrl+E | export movie |
| Ctrl+B | batch convert |
| click in viewer (Cryptomatte on) | add / remove the object from the mask |

## Command line

```
SequencePlayer.exe [--fps 24] [--play] [--proxy 2|4] [--config C:\path\config.ocio | ocio://studio-config-latest]
                   [--display "sRGB - Display"] [--view "ACES 2.0 - SDR 100 nits (Rec.709)"] [file or folder]
SequencePlayer.exe shot.1001.exr --export shot.mov [--codec h264|h265|prores-proxy|prores-lt|prores|prores-hq|prores-4444] [--nvenc] [--alpha [--premultiplied]]
                   exports without interaction, then exits (exit code 0 = ok)
SequencePlayer.exe shot.1001.exr --export shot.gif [--codec gif|apng|webp] [--anim "loops=3,colors=128,palette=frame,dither=bayer:2,alpha=keep,background=#202020,fps=12,scale=50,maxwidth=480,lossless=1,quality=80,effort=4,threshold=128"]
                   animated formats: the codec can also come from the file extension (.gif, .png/.apng, .webp); --anim is optional
SequencePlayer.exe project.lbsp --run-deliveries [--stop-on-error] [--deliveries-report report.txt]
                   runs the delivery queue saved in the project, then exits (exit code 0 = ok, 1 = a delivery failed or no project, 2 = cancelled)
SequencePlayer.exe --batch D:\renders [--out-dir D:\movies] [--codec h264] [--nvenc] [--overwrite]
Export and batch:  [--aspect 2.39:1|2:1|1.85:1|16:9|4:3|1:1|4:5|9:16 [--bars]] [--burn-in name,frame,timecode,date] [--burn-text "Client review"]
                   converts every sequence in the folder and subfolders, then exits
                   [--denoise oidn|oidn-cpu|oidn-gpu|optix|optix-temporal]   denoised output (Open Image Denoise must have
                   been downloaded once from the Filters panel: the command line never downloads it)
                   [--motion-blur]   applies the motion blur with the saved settings to the export (with --export or --export-images)
EXR options:       [--layer diffuse] [--crypto-layer CryptoObject] [--matte ids|overlay|masked|matte] [--select ball,floor]
                   [--crypto-seq D:\render\cm\shot_cm_0000.exr]   mask from an external Cryptomatte sequence
Command-line options never change the saved settings.
SequencePlayer.exe --register      registers the formats (per user, no admin)
SequencePlayer.exe --unregister    removes the registration
```

Debug environment variables: `SP_LOG=1` writes `%TEMP%\SequencePlayer.log` with startup timings; `SP_DUMP=1` (or `=<ms>`) saves a frame of the window to `%TEMP%\SequencePlayer_dump.ppm`; `SP_TEST_OPEN=about|settings|batch|crypto|stack|replace|info|scopes|report|reportcheck` opens a dialog at startup (`SP_TEST_SCOPE=0|1|2` picks the scope); `SP_TEST_COMPARE=<file>` compares with another sequence (`SP_TEST_COMPARE_MODE=0..3`: wipe, side by side, difference, toggle); `SP_TEST_CHECK=1|2|3` turns on a pixel check; `SP_TEST_GUIDE=<1..8>` shows an aspect mask with all guides; `SP_TEST_VERSION=1|-1` opens the newer / older version; `SP_TEST_LUT=<file>` loads a LUT; `SP_TEST_DENOISE=oidn|optix|optix-temporal` turns the denoise on (`SP_TEST_OPEN=filters` opens its panel; `SP_TEST_MOTION=<file>|estimate|none` loads a motion vector AOV sequence or picks the temporal motion); `SP_TEST_STACK=diffuse,specular:add,D:\passes\spec.0001.exr,hidebase` builds an AOV stack at startup (layer names of the open file or pass sequences, optional `:normal|add|subtract|multiply|screen`; `hidebase` hides the bottom layer, `denoise` denoises the layer listed before it); `SP_UPDATE_URL=<url>` uses another update manifest.

## Building

Requirements: Visual Studio 2022/2026 with C++, Git. The installer needs Inno Setup 6 or 7.

```powershell
.\build.ps1                               # vcpkg dependencies + exe + portable zip + installer (dist\)
.\build.ps1 -SkipInstaller                # exe only (build\Release\SequencePlayer.exe)
.\build.ps1 -FFmpeg C:\path\ffmpeg.exe    # replace the bundled FFmpeg (third_party\ffmpeg)
.\build.ps1 -InstallerUrl <url>           # also write the winget manifests (dist\winget)
```

Dependencies (OpenColorIO, OpenEXR, libtiff, Dear ImGui, GLEW, stb) are built by vcpkg with the `x64-windows-static` triplet.
The OptiX denoiser needs NVIDIA's OptiX 8.0 SDK headers: they may not be republished, so `tools/get_optix.ps1` (run by `build.ps1`) downloads them into `third_party\optix` (not in git). Without them the build succeeds and OptiX is reported as unavailable. Neither the CUDA Toolkit nor Open Image Denoise is needed to build: both are loaded at run time.
vcpkg and the project must use the same MSVC toolset: `build.ps1` uses the newest Visual Studio installed.

The display name is *Layerbase Sequence Player*; the exe (`SequencePlayer.exe`), ProgIDs and registry keys keep their original identifiers so that updates replace version 1.1 in place.

### Finishing pipeline and verification

The order is decode / denoise / Bloom → AOV composite → OCIO (including exposure, gamma and LUT) → sharpen → debanding → vignette → grain → channel display / alpha compositing → output quantization. These four finishing effects work in display-referred **RGBA32F**, preserving alpha and values outside 0–1 internally; the current integer display/export targets still quantize and clip. With OCIO disabled, they operate on the supplied file/LUT values. Vignette is anchored to the **source frame**, before export crop/resize; roundness goes from **0 (rectangle) to 1 (ellipse)**, with rounded corners in between, following the frame's proportions. Radii and grain size use original source pixels, with grain attenuation for subpixel proxy sizes. Grain hashes the source frame number and user seed, independent of playback order. Export snapshots parameters and always processes full resolution. Creative finishing is bypassed in alpha, Cryptomatte ID/matte and raw bad-pixel views; raw A/B Difference remains a source-value comparison.

Shaders and two float buffers are allocated on first use and released when all finishing is disabled/bypassed. The buffers occupy about **63 MiB at 1080p / 253 MiB at 4K**, in addition to existing image/cache resources. No extra source reads or neighbour-frame analysis are needed for parameter changes. This version applies finishing globally; per-filter masks remain roadmap work. Project persistence and Undo/Redo are implemented. Reference backgrounds accept display-ready integer files and do not receive OCIO; straight reference alpha is composited over black.

Optional GPU and actual movie-export checks (Windows, OpenGL 4.1):

```powershell
cmake -S . -B build -DSP_BUILD_GPU_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\FinishingTests.exe --benchmark  # render + RGBA16 readback, HD / 4K
python tools/test_finishing_export.py build/Release/SequencePlayer.exe third_party/ffmpeg/ffmpeg.exe
```

Debug-only integration switches: `SP_TEST_FINISH=sharpen,deband,vignette,grain` enables the named effects; `SP_TEST_BACKGROUND=0..4` selects the verification background. They can be combined with `SP_TEST_OPEN=filters` and `SP_DUMP=500`.

## Releasing

Output in `dist\`:

| File | Content |
|---|---|
| `LayerbaseSequencePlayer-<ver>-Setup.exe` | installer (per user or all users), with FFmpeg |
| `LayerbaseSequencePlayer-<ver>-Portable.zip` | folder to extract; `portable.txt` keeps settings in `data\` |
| `winget\manifests\...` | winget manifests (with `-InstallerUrl`) |

1. Bump the version in `CMakeLists.txt`, `res/app.rc` and `installer/SequencePlayer.iss`, then run `.\build.ps1`. Build the Bloom&Glare plugin first in its private repo (`..\LayerbaseBloom`, or `-BloomDir`): `build.ps1` copies `LayerbaseBloom.dll` and `LICENSE_BLOOM.txt` into the installer and the portable zip, and warns if they are missing.
2. Publish a GitHub release `v<ver>` with the installer and the portable zip.
3. Update `installer/version.json` (`version`, `url`, `notes_en`, `notes_it`) and push it to `main`: installed copies will show the update banner.
4. winget: `.\tools\make_winget.ps1 -InstallerUrl https://github.com/polloviz/Layerbase-Sequence-Player/releases/download/v<ver>/LayerbaseSequencePlayer-<ver>-Setup.exe`, check with `winget validate` and `winget install --manifest`, then open a pull request on https://github.com/microsoft/winget-pkgs. Signing the installer changes its hash: regenerate the manifests afterwards.

- **FFmpeg** (`third_party/ffmpeg`): unmodified BtbN n8.1.3 GPL build, shipped with `FFMPEG_LICENSE.txt` and `FFMPEG_README.txt` (version, source code, source offer). `ffmpeg.exe` is not in the repository (165 MB, over GitHub's file limit): `build.ps1` downloads it with `tools/get_ffmpeg.ps1` (pinned version, verified hash). When updating FFmpeg, update `FFMPEG_README.txt` and the script.
## Source layout

| File | Role |
|---|---|
| `src/App.cpp` | Win32 window, OpenGL 4.1 context, main loop, playback, input |
| `src/UI.cpp` | interface (color bar, timeline, transport, settings) |
| `src/CommandUI.cpp`, `src/CommandSearch.h` | command palette, ranked search of actions, EXR layers and recent sequences |
| `src/ColorManager.cpp` | OCIO configs, color space/display/view/look lists, processors |
| `src/GLViewer.cpp` | OCIO-generated GLSL shader, LUT textures, image drawing, AOV stack compositing |
| `src/TextureUploader.cpp` | background texture uploads on a shared GL context |
| `src/StackUI.cpp` | AOV stack: layers, decode plan, panel |
| `src/CompareUI.cpp` | A/B compare: second sequence, menu |
| `src/QcUI.cpp` | pixel checks, guides, scopes, compare overlays |
| `src/InfoUI.cpp`, `src/Metadata.cpp` | metadata panel, EXR / TIFF header reading |
| `src/SequenceUI.cpp`, `src/DirWatcher.cpp` | live refresh (folder watcher), versions, frame report |
| `src/BurnIn.cpp` | export burn-in (GDI text) and black bars |
| `src/ColorAgx.cpp` | built-in AgX (native OCIO transforms), Blender config discovery |
| `src/Export.cpp`, `src/ExportUI.cpp` | movie export through FFmpeg (pipe), dialog and progress |
| `src/ExrLayers.cpp`, `src/CryptoUI.cpp` | multi-layer/multi-part EXR, Cryptomatte decoding, panel |
| `src/BatchUI.cpp` | batch conversion (recursive search, queue, status) |
| `src/AboutUI.cpp` | About dialog (credits, licenses) |
| `src/UpdateCheck.cpp`, `src/UpdateUI.cpp` | optional update check (WinHTTP) and banner |
| `src/FrameCache.cpp` | multi-threaded decoding with a memory-budgeted cache |
| `src/Denoise.cpp`, `src/DenoiseOptix.cpp`, `src/FilterUI.cpp` | denoise filter: Open Image Denoise (downloaded on first use) and OptiX backends, panel |
| `src/Motion.cpp`, `src/MotionFlow.cpp`, `src/MotionBlurUI.cpp` | motion source (vectors or estimated), CPU optical flow, motion blur panel |
| `src/Deflicker.cpp`, `src/DeflickerRun.cpp`, `src/DeflickerIO.cpp`, `src/DeflickerUI.cpp` | deflicker: measurement, correction, background analysis, project storage, panel |
| `src/SceneCuts.cpp`, `src/SceneCutsRun.cpp`, `src/SceneCutsIO.cpp`, `src/ShotsUI.cpp` | shot boundary detection, background analysis, project storage, Shots window |
| `src/Thumbnails.cpp`, `src/ThumbCore.h`, `src/TimelineThumbsUI.cpp` | timeline thumbnails (hover preview, filmstrip) |
| `src/GLDither.cpp`, `src/Dither.h` | output dither on the GPU |
| `src/AnimatedExport.cpp` | animated GIF, APNG and WebP export options and limits (encoded through FFmpeg) |
| `src/Deliveries.cpp`, `src/DeliveryIO.cpp`, `src/DeliveryUI.cpp`, `src/DeliveryQueue.h` | deliveries queue: jobs, templates, project storage, window |
| `src/DiskCache.cpp`, `src/FrameDiskCache.cpp`, `src/DiskCacheUI.cpp` | persistent disk cache for proxies, frames and filter results |
| `src/ImageExportResume.cpp` | resume of interrupted image sequence exports |
| `src/ImageIO.cpp` | EXR, DPX, TIFF and stb readers |
| `src/Sequence.cpp` | sequence detection from file names, rescans, versions |
| `src/Platform.cpp` | Windows registry ("Open with"), dialogs, HTTP, utilities |
| `src/I18n.h` | all EN/IT strings |
| `installer/SequencePlayer.iss` | Inno Setup installer (EN/IT) |
| `tools/make_icon.py`, `tools/make_notices.py` | icons from `res/*_icon.png`, third-party notices from vcpkg |
| `tools/make_portable.ps1`, `tools/make_winget.ps1`, `tools/get_ffmpeg.ps1` | portable zip, winget manifests, FFmpeg download |
| `tools/get_optix.ps1`, `third_party/cuda_shim/` | OptiX SDK headers (build only), the CUDA types they need |

## License

[MIT](LICENSE.txt) © 2026 Layerbase Luxury Vision. The optional Bloom&Glare plugin (`LayerbaseBloom.dll`, shipped with the binaries) is proprietary and is not part of this repository or of the MIT license: see `LICENSE_BLOOM.txt` next to the installed program. Third-party components keep their own licenses: see [res/THIRD_PARTY_NOTICES.txt](res/THIRD_PARTY_NOTICES.txt) and [third_party/ffmpeg/FFMPEG_README.txt](third_party/ffmpeg/FFMPEG_README.txt) (FFmpeg is GPLv3 and runs as a separate program).

- Undo/Redo: Ctrl+Z, Ctrl+Shift+Z (or Ctrl+Y); 100 parameter/stack edits, slider drags coalesced. History resets when opening a sequence and is suspended during export.

- Projects: `.lbsp` v1 (UTF-8 YAML), Ctrl+Alt+O to open, Ctrl+Shift+S to save as. Relative media/LUT/config paths, full filter/color/stack/viewer state and range. Missing dependencies block opening; no Windows file association. Test: `python tools/test_projects.py build/Release/SequencePlayer.exe`. Build also needs `yaml-cpp` (already a dependency of OCIO in vcpkg).

- Color grade: contrast/pivot, weighted shadows/highlights/blacks/whites in stops, saturation/vibrance, curves, mixer and color wheels, reset and bypass. Runs in the config's scene-linear working space before OCIO view, with working-space luminance weights; requires color management. Parameters are covered by Undo/Redo and .lbsp projects. White balance, sampled selective color and texture/clarity are included; details below.

## Image sequence export

**Export image sequence** (Ctrl+Shift+E) writes PNG/TIFF 16-bit or OpenEXR half/float at full source resolution, regardless of the viewer proxy. Choose the output folder, prefix, source-frame range, source/sequential numbering, padding and alpha. PNG always uses straight alpha; TIFF/EXR also offer premultiplied alpha. Omitting alpha composites over black.

Display output includes OCIO/LUT, grade and finishing. Linear EXR output uses the config's scene-linear working space, source filters/AOV composite, grade and exposure; it excludes **all LUTs, view, gamma and display finishing**. Linear export requires OCIO and a scene_linear role. Viewer backgrounds, inspection channels and filter diagnostic previews are excluded. Reframe supplies crop, rotation and output sizing; image export has no burn-in.

Native FLOAT EXR RGB/AOV/Y, TIFF float and HDR sources retain F32 precision through decoding, filtering and upload. EXR half rejects finite values outside its range; use EXR float for values above 65504. Subsampled Y/RY/BY EXRs keep the existing half-based OpenEXR color reconstruction. EXR alpha association is written and honored on reopen. Pipeline descriptions are embedded, but arbitrary OCIO views are not converted into ICC profiles; receiving applications must use the stated EXR working space.

Existing output files and source images are never overwritten. Each completed frame is published atomically; cancellation finishes the current file and retains completed frames.

**Resume an interrupted export** (checkbox in the dialog, `--image-resume` on the command line) keeps the finished files, skips them and renders only the missing frames, without overwriting anything. A description file `<prefix>.sp-export.txt` is written next to the frames, so a resume refuses a different look or different settings; folders exported by earlier versions have no such file and cannot be resumed (select the missing range manually). Progress shows written and skipped files separately.

Encoding runs on a worker; GPU float readback remains synchronous. Export allocates an RGBA32F capture buffer (about 32 MiB at HD / 127 MiB at 4K), CPU readback and encoder buffers only when needed. F32 source cache entries use 16 bytes/pixel; half sources remain 8 bytes/pixel.

```powershell
.\build\Release\SequencePlayer.exe shot.1001.exr --export-images C:\output\shot --image-format exr-float --linear --range-in 1001 --range-out 1100
.\build\Release\SequencePlayer.exe shot.1001.exr --export-images C:\output\review --image-format png16 --image-prefix review --start-number 1 --padding 5
python tools/test_image_exports.py build/Release/SequencePlayer.exe build/Release/ImageWriterTests.exe
```

Formats: `png16`, `tiff16`, `exr-half`, `exr-float`. Optional `--no-image-alpha` / `--image-premultiplied`. Numbering uses source numbers unless `--start-number` is supplied; missing source frames are skipped. CLI exits 0 on success, 1 on failure and 2 on cancellation. Building the writer uses the existing TIFF/OpenEXR dependencies plus an explicit ZLIB dependency.


- Grade curves: master and RGB, 2..9 control points with monotone cubic interpolation. Double-click to add, drag to move, right-click an interior point to remove; numeric coordinates and per-curve reset. Scene-linear log coordinates: 0 = black, 0.125 = 18% gray, 1 = 45.9. Endpoint slopes extend the signed log domain beyond the editor; extreme exponents are capped at 120 to avoid float overflow. Four parametric EV zones with movable boundaries. Included in Undo/Redo, projects and both image export domains; identity curves bypass exactly. No additional GPU buffers or source reads.


- Color Mixer: eight hue families with hue, saturation, luminance, half-width and softness; per-family/module reset. Runs after curves in working RGB. Circular hue selection, bounded additive overlapping bands, neutral protection and nonpositive-luminance bypass. Hue/saturation preserve working luminance; lightness uses EV gain. Out-of-gamut negative components remain float. Included in history, projects and display/linear exports without extra buffers or source reads.


- Color wheels: global, shadows, midtones and highlights, each with a draggable hue/strength disk, precise numeric controls, luminance EV and reset. Double-click clears tint. Positive tonal balance extends shadows; blending controls transition width. The three tonal weights sum to one, with the global correction added separately. Tints preserve working luminance and leave black unchanged; nonpositive-luminance pixels receive only EV gain. Order: tone/saturation, curves, mixer, wheels, exposure/LUT/view, finishing. Shared history/project/export pipeline; no added GPU pass or buffers. These are tint/luminance wheels, not lift/gamma/gain controls.


- White balance: relative working-RGB temperature/tint, fine RGB gains and alpha-weighted neutral area picker on A/the composite. No assumed photographic Kelvin metadata. Picker samples before grade/view/LUT/exposure, using the current frame/proxy and a source-pixel radius; invalid/transparent/nonpositive samples are rejected. Esc cancels. Included in projects/history; normal playback adds no buffers, while an explicit pick performs a float working-space readback.


- Selective color: one sampled color region with circular hue, saturation and luminance-EV ranges, feathering, H/S/EV correction and viewer-only coverage preview. Selection is evaluated on original working RGB before grade; correction is applied after the other grading controls. Nonpositive luminance is excluded. Shares area picker, history and project/export state; previews never enter deliveries.


- Texture/clarity: fine (1..8 source pixels) and broad (8..128) local luminance contrast, negative amounts for smoothing, bilateral/alpha edge protection and per-module reset. Run in scene-linear RGB before point grading; preserve alpha and nonpositive luminance. Two-ring, 16-neighbor kernel per active scale in the existing shader, no intermediate buffers; capped at +/-4 EV per scale. Spatial detail can differ on proxies, while delivery always runs full resolution. Included in history/projects; these spatial corrections cannot be represented by a color LUT.


- Common filter masks: independent coverage for point Grade, Texture, Clarity, Sharpen, Debanding, Vignette, Grain, Defirefly, Denoise and Bloom. Choose main-source/AOV alpha or raw Rec.709 luma, an external alpha/luma sequence, or internal/external Cryptomatte IDs. Levels, gamma, strength, invert, source-pixel feather and expansion/contraction; viewer-only preview. RGB input/result blending preserves beauty alpha. Grade and finishing apply to the final composite; CPU filter instances share the mask for their filter type.
- External masks match exact source frame numbers and stretch normalized coordinates for different sizes. Missing frames/files yield zero coverage even inverted; projects still open if only a mask dependency is missing. Mask paths are relative in projects; parameters participate in preferences and Undo/Redo. Active mask folders are watched for invalidation; Reload masks is also available. Coverage is cached separately from beauty and consumes CPU/GPU memory only while used. Masks do not reduce the neighborhood processing cost of Denoise/Bloom. Common Bloom coverage blends its result; the existing Bloom source mask controls which light sources generate halos.
- Mask verification: `python tools/test_common_masks.py build/Release/SequencePlayer.exe build/Release/ImageWriterTests.exe` plus the `filter_masks` and `finishing_gpu` CTests. Tests cover independent Cryptomatte/beauty alpha, full/partial/zero coverage, missing/inverted frames, exact numbering, CPU/GPU paths, proxy/export parity and project roundtrips. Runtime coverage of every Denoise backend and comprehensive cold-start benchmarks remain outstanding.

- Interactive Reframe: fixed crop frame with resize handles; drag inside to move the video and use the round handle to rotate the video beneath the frame. Aspect presets use the largest matching crop contained in the source: square to 9:16 keeps the full height and crops the sides. Content scale and numeric output resolution; transparent/black/extended borders. Output preview, captures and exports share the transform; source filters/masks precede framing. Bilinear premultiplied-alpha resampling preserves HDR; A/B and selection previews retain source framing. Saved in projects and Undo/Redo. Export limits: 16384 per axis, 64 megapixels.

- Dual screen: the top-bar button opens video in a movable, resizable window on the primary monitor and controls on the second. The video window initially fills the monitor work area, leaving the Windows taskbar visible. Its arrow menu selects monitors, swaps their roles and toggles clean video. Monitor choices persist; the mode starts only when explicitly activated. Filters remain visible beside metadata, stack or Cryptomatte, with a draggable divider; scopes and dialogs stay on the controls display. Video supports zoom/pan, pickers and Reframe handles; entering Reframe shows overlays. Tab toggles clean video. Press Esc in the video window, close it or toggle the button to restore the previous single-window placement and panels.
- Both windows share sequence/cache/GL resources and the selected OCIO view, without duplicate decoding or automatic monitor-specific color transforms. A disconnected monitor returns the app to single-window mode; incompatible GL window binding fails back safely. Tests: `python tools/test_dual_screen.py build/Release/SequencePlayer.exe` (lifecycle, state preservation, rendering and placement when two monitors exist), plus `test_reframe.py` (single/dual export parity). Physical unplugging and displays driven by different GPUs still require hardware validation.
