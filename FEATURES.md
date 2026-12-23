# Layerbase Sequence Player — Features and Benefits

**Free and open source (MIT) by [Layerbase Luxury Vision](https://layerbase.it)** · Windows 10/11 · English and Italian interface · [Download](https://github.com/polloviz/Layerbase-Sequence-Player/releases/latest) · [Source code](https://github.com/polloviz/Layerbase-Sequence-Player)

Layerbase Sequence Player is an image sequence player for 3D rendering, VFX and motion graphics artists.
It opens renders instantly (EXR, DPX, TIFF, PNG…) and shows them with correct color management (OCIO, ACES, AgX).
You can isolate objects with Cryptomatte and export client-ready movies, one at a time or in batch.
It is free and open source, including for commercial use.

---

## At a glance: why use it

| Task | Without Layerbase Sequence Player | With Layerbase Sequence Player |
|---|---|---|
| Review a render that just finished | Open a compositing or editing app, create a project, import the sequence | Double-click any frame: the whole sequence plays in under half a second |
| See the right colors (ACES, AgX) | Set up color management in your compositing app | ACES 2.0 config ready out of the box, built-in AgX, custom config.ocio in one click |
| Send a preview to a client | Render queue, codecs, export settings | Ctrl+E → H.264, H.265 or ProRes, with colors exactly as you see them |
| Convert dozens of shots | One export at a time | Batch-convert entire folders, subfolders included |
| Isolate an object (jewelry, product, character) | Compositing with Cryptomatte nodes | Click the object in the viewer → mask ready, exportable as ProRes 4444 alpha |
| Send a short animation to a chat or a web page | Export a movie, then convert it to GIF with another tool | Ctrl+E → GIF, APNG or WebP, with the palette and transparency options in the same dialog |
| Deliver several outputs of a shot | Re-export by hand with different settings | Add each output to the Deliveries queue and run them all, even from the command line |
| Find the cuts in a long render | Scrub the timeline looking for them | Shots analysis marks them on the timeline, PageUp / PageDown jump between them |
| Cost | Professional software licenses | Free, commercial work included |

---

## 1. Instant sequence opening

- **Double-click any frame** and the whole sequence in the folder loads, starting from that frame.
  Common naming schemes are recognized (`shot.1001.exr`, `render_0001.exr`, `render_1001_v02.exr`), and gaps in numbering are allowed.
- **Very fast startup**: the window appears in about 20 ms and the first EXR frame is on screen in about 0.3–0.4 seconds
  (measured on a workstation with 1080p renders). Decoding starts before the window is even ready.
- **Smart RAM cache**: upcoming frames are decoded in parallel on multiple cores while you watch;
  the timeline shows frames that are ready in blue. Memory use has a configurable limit.
- **No duplicate windows**: selecting several frames in File Explorer and pressing Enter opens a single window.
- **Drag and drop** files or folders onto the window.

- **Follows a render in progress**: new frames appear on the timeline as the renderer writes them, and re-rendered or
  unreadable frames are read again, while playback goes on.
- **Versions in one key**: when the name has a version (`shot_v002`, or a `v002` folder), Alt+Up / Alt+Down open the newer
  or older version on the same frame, with the same In/Out, colors, AOV stack and comparison.
- **Disk cache**: proxies, PNG/TIFF frames and the results of denoise, Bloom&Glare, defirefly and motion blur are kept on disk,
  so sequences and projects you have already viewed open and export faster. An entry is reused only when the source file and every
  setting that changes pixels are unchanged; a new render is always decoded again. Full-resolution EXR is not stored (reading it
  back is not faster than decoding it) and the grade is never stored. The size limit (10 GB by default, 0 turns it off) and the
  folder are set in Settings; the least recently used entries are deleted when the limit is reached, and nothing is scanned at
  launch. On a 4K test a 16-bit PNG took 990 ms to decode and 92 ms from the cache.

**Why it helps:** checking a render becomes as quick as opening a photo. No projects to create, nothing to import.

## 2. Supported formats

EXR (half/float, all compressions, multi-layer and multi-part), DPX (8/10/12/16-bit), TIFF (8/16-bit, half/float),
PNG (8/16-bit), JPEG, TGA, BMP, HDR, PSD.

## 3. Professional color management (OpenColorIO 2.5 on the GPU)

- **Finishing:** sharpen with threshold and halo protection, edge-aware debanding, adjustable vignette, and fixed or animated grain. Controls, reset, bypass and detail/difference previews are in **Filters → Finishing**. GPU float processing follows OCIO/LUT and applies to the image or final AOV composite, including captures and movie/batch export; alpha is preserved and grain is reproducible per source frame. Parameters are remembered, effects start disabled. Per-filter masks and project saving are separate roadmap work.
- **Alpha verification backgrounds:** black, white, custom color, adjustable checkerboard or a display-ready reference image, from the main menu. These backgrounds stay out of exports and captures; straight and premultiplied edges are composited after color management.
- **ACES 2.0** (default) and **ACES 1.3** built in, plus every config shipped with OpenColorIO.
- **Custom config.ocio files**: load your studio or project config and use its color spaces, displays, views,
  looks and file rules. Recent configs stay in the menu.
- **AgX**:
  - installed **Blender** configs are found automatically;
  - on top of that, every config offers built-in *AgX*, *AgX Punchy* and *AgX Golden* views, so renders look the same as in Blender.
- **Quick controls**: Input (searchable), Display, View, Look, exposure (EV) and gamma, always visible at the top.
- **Automatic input selection**: EXR/HDR as scene-linear, integer formats as sRGB. Your last choice is remembered per config.
- The whole color transform runs on the **GPU**, so playback stays smooth even with ACES.
- **LUTs**: load a `.cube`, `.3dl`, `.csp`, `.clf` or any other LUT OpenColorIO reads, after the view (creative LUTs for Rec.709/sRGB)
  or before it in the grading space (ACEScct in the ACES configs). The LUT is part of playback, frame captures, export and batch conversion.
- **Alpha straight or premultiplied**: for sequences with an alpha channel you choose how the color is stored
  (premultiplied by default, as renderers write it; TIFF files that declare straight alpha are recognized),
  so edges and transparent areas look right.

**Why it helps:** you see the render exactly as it will look in the final pipeline, without opening compositing software
and without color mistakes in your previews.

## 4. Playback and review

- **Command palette (Ctrl+P)**: find an action, EXR layer or recent sequence by typing its name. Italian and English keywords work in either interface language, including abbreviations and text without accents. Use Up/Down and Enter to run the result, or Esc to close. A new welcome screen gives direct access to opening files, folders and your latest sequences.
- Default frame rate **30 fps**, presets from 12 to 120 fps or a custom value; actual fps shown during playback.
- Loop, play once, ping-pong, reverse playback, frame-by-frame stepping.
- **In/Out points** with the buttons next to the playback controls (or I / O). Clear them by clicking the In/Out label or pressing U.
- Zoom around the cursor with the mouse wheel, pan, fit/100%, fullscreen, hideable interface (Tab).
- **Playback resolution** 1:1, 1:2 or 1:4: heavy 4K+ renders and AOV stacks use 4 or 16 times less memory and play smoothly,
  while export always uses full resolution.
- Frames are sent to the graphics card in the background while the previous one is on screen, so large renders stay smooth.
- R, G, B, A and luminance channels. The pixel inspector shows the actual float values under the cursor.
- **Current frame in one click**: copy it to the clipboard (Ctrl+C) or save it as PNG, JPEG or 16-bit TIFF (Ctrl+S),
  at full resolution and exactly as you see it (color, LUT, exposure, channel, mask, AOV stack).
  Another button shows the frame's file selected in File Explorer.
- **No lost work**: opening another sequence by mistake asks for confirmation first.

### Timeline thumbnails

- Two options in the main menu, both remembered: a **preview of the frame under the cursor** (on by default) and a **filmstrip**
  above the timeline (off by default). In the filmstrip, clicking or dragging scrubs, and the In/Out shading covers it.
- Thumbnails show the source image through the current input and display/view, without grade, filters, masks or the AOV stack,
  so they do not change when you move a slider.
- They are made in the background, only for the frames you can see, and pause during playback, export and batch conversion.
  Nothing is created while both options are off.
- Gray means not made yet, an amber crossed box a missing frame, a red crossed box an unreadable frame.

**Why it helps:** you find the moment you are looking for without stepping through the sequence.

### Shots: cut detection and navigation

- The **Shots** window (main menu or command palette) analyses the whole sequence, or In to Out, for **cuts, fades/dissolves and
  numbering gaps**. It runs only when you press Analyse, in the background, with progress and cancel, and never changes the
  sequence, the range or playback. *Sensitivity* sets how many candidates are proposed; analysing again with another sensitivity
  does not read the frames again.
- Flashes, fades, light changes, slow pans and fast motion are not taken for cuts. Detection is a proposal: confirm, reject or
  remove each boundary, confirm all cuts and gaps at once, or add a boundary at the current frame. Fades stay proposals until
  you confirm them one by one.
- Confirmed boundaries are solid cyan on the timeline and proposed ones dashed amber (also over the filmstrip).
  **PageUp / PageDown** jump to the previous / next boundary, and *Set In/Out to the current shot* sets the range.
- Boundaries are saved in the project with the analysis parameters, and edits can be undone. A warning appears if the sequence
  changed since the analysis.
- Confirmed boundaries are respected by the temporal filters: OptiX temporal denoise restarts its chain, deflicker does not
  smooth across them, and motion blur does not estimate across them.

**Why it helps:** you can move through a long render shot by shot, and the temporal filters do not mix frames of different shots.

### Compare versions (A/B)

- The **A/B** button compares the open sequence with another one or with one of its versions, frame by frame:
  **wipe** (drag the line), **side by side**, **difference** (black = identical, amplified to reveal small changes)
  or **toggle** between the two. W changes the mode, X swaps A and B.
- Both go through the same color pipeline, so only the render differs.

**Why it helps:** you see at once what changed between two versions, without a compositing app.

### Quality check (QC)

- **NaN, Inf and negative pixels** highlighted, with a count on the current frame: find broken pixels and fireflies before
  they reach the client.
- **False color** of the displayed brightness and **zebra** on clipped whites and crushed blacks.
- **Scopes**: waveform, histogram and vectorscope of the frame as you see it.
- **Guides**: aspect masks (2.39:1, 1.85:1, 16:9, 4:5, 1:1, 9:16 for social media), safe areas, rule of thirds, center cross.
- **Frame report**: missing frames (also marked on the timeline), empty or truncated files, frames that cannot be read;
  it can read every frame in the background, and the report can be copied for the render farm.
- **Metadata** (Ctrl+I): everything the renderer wrote in the file header (render settings, camera, Octane's JSON...).

Checks are shown only in the viewer, never in captures or exports.

**Why it helps:** technical checks that usually need a compositing app, one click away.

## 5. Multi-layer EXR

- The **Layer** menu lists every pass in the file (diffuse, specular, AOVs, Z, normals…) and the parts of multi-part EXRs.
- Switch layers with one click, for viewing or for export.
- The selected layer stays active when you open another shot that contains it.

**Why it helps:** you can check individual render passes without exporting them separately.

### AOV stack

- The **Stack** button opens a panel where you combine AOVs: passes of the open multi-layer EXR, or separate
  sequences with one pass each (select several at once, or drop them on the window while the panel is open).
- For each layer: visibility, input color space, **blend mode** (Normal, Add, Subtract, Multiply, Screen), opacity and exposure.
  Drag layers to change their order.
- Layers are blended in the scene-linear working space of the config, then the view (ACES, AgX…) is applied once:
  the result matches a compositing app, and it is what movie export writes.
- Passes stored in the same EXR are read in a single pass, and the stack costs nothing until you use it:
  opening a sequence stays just as fast.

**Why it helps:** you can rebuild the beauty from its passes, tweak each light or pass with its own exposure, and export
the result, without opening compositing software.

### Denoise

- The **Filters** button opens a panel with a **Denoise** filter for noisy renders: **Intel Open Image Denoise**
  (on the CPU, or on NVIDIA, AMD and Intel GPUs) or **NVIDIA OptiX** (NVIDIA GPUs).
- Each frame is denoised once and then plays from the cache: on a recent GPU a full HD frame takes a few milliseconds.
  Frame captures and movie exports use the denoised frames.
- When the EXR also holds the renderer's albedo and normal passes (Cycles *Denoising Albedo* / *Denoising Normal*
  and similar), they are used automatically as guides, which keeps textures and edges sharp.
- Open Image Denoise is downloaded only the first time it is used, after asking (57 MB, official release, verified);
  OptiX comes with the NVIDIA driver. Nothing is loaded until you turn the filter on: opening a sequence stays just as fast.
- **OptiX temporal** mode removes the flicker between frames: each frame is denoised together with the previous
  denoised one, which follows moving objects through the **motion vector AOV** (e.g. the Cycles *Vector* pass, in the
  EXR or in a sequence of its own). Without it the motion is estimated by the GPU's **NVIDIA Optical Flow** unit.
- **Reduce trails**: where the previous frame does not match (uncovered areas, missing or wrong motion), the result
  stays within the colors of the current frame, so moving objects leave no trails.
- A **Strength** slider mixes the denoised frame with the original, to keep some grain and fine detail.
- In the AOV stack each layer can be denoised on its own, and **batch conversion** can denoise every sequence
  (also from the command line with `--denoise`).
- With A/B compare, B is left as it is: open the same shot as B for a before/after.

**Why it helps:** you can judge a quick low-sample render, or send a clean preview, without a compositing pass.

### Motion blur

- A row in the **Filters** panel that adds blur along the movement, like a shutter left open.
- It uses the **motion vectors rendered with the sequence** when they exist (an EXR layer or a separate sequence). Otherwise it
  **estimates the motion from the neighbouring frames** with a built-in CPU optical flow, so no special GPU is needed.
- Controls: shutter angle (180 = half a frame of motion, 360 = a full frame), shutter position (centered on the frame, opens
  at it or closes at it), intensity, samples and maximum radius. The motion source is Auto, Estimate or a separate vector
  sequence, with Invert, Flip Y, vector scale and vectors span for other renderers' conventions; it is shared with the
  temporal denoise. Estimation quality is Fast, Balanced or High.
- Estimated motion is kept in the disk cache, so changing the shutter or intensity does not estimate again.
- It never blurs across a confirmed shot boundary, a numbering gap or the ends of the sequence: a frame with one usable
  neighbour is blurred on one side, and a frame with none stays sharp (the reason is logged), never replaced by a generic blur.
- Applied after denoise and defirefly and before Bloom&Glare. In the AOV stack each layer has its own switch, and the common
  filter mask applies. An export warns before starting when motion is not available. From the command line: `--motion-blur`
  with `--export` or `--export-images`.
- **Limits:** with estimated motion, the edges of fast objects can be ragged and small fast objects can be missed; vectors
  rendered with the sequence give cleaner results. NVIDIA hardware optical flow is not used by this filter yet.
  Measured on a 24-thread CPU: estimation takes about 0.05 to 0.6 s per frame depending on quality, the blur about 0.13 s at
  1080p and 0.6 to 0.9 s at 4K.

**Why it helps:** you can add the motion blur a render was missing, or check how a shutter setting will look, without a compositing pass.

### Deflicker

- A row in the **Filters** panel that evens out frame-to-frame exposure flicker (for example from unstable lighting in a render).
- **Press Analyse first**, for all frames or In/Out. Nothing is measured until then, and opening a project never analyses.
  The measurements are saved in the project.
- *Window* (how many frames the reference is averaged over), *Strength* and *Largest correction (stops)* change the result at
  once, with no new analysis. The correction can use luminance only or each channel, which also removes color flicker.
  A bypass shows before/after, and a plot compares measured and corrected values.
- The reference never crosses a confirmed shot boundary or a numbering gap, and slow fades and ramps are preserved.
- Frames that were not analysed, changed on disk since the analysis or cannot be measured get no correction: the row says how
  many, and an export warns before starting.
- It needs OCIO color management with a working space, and it applies to the composite when an AOV stack is active.
  Preview, seek, reverse playback and every export give the same result.
- The common filter mask limits where the correction is applied. Choosing which pixels are measured is not available yet.
- It is not applied in multi-sequence batch conversion, and a command-line export needs a project file that holds the measurements.

**Why it helps:** a render with unstable exposure becomes steady without a compositing pass or a manual keyframe curve.

### Bloom&Glare (optional paid plugin)

- **Lens bloom and star glare** on the scene-linear frame, before the OCIO view: the glow comes from the real HDR values of the render, not from the clipped display image.
- GPU convolution (Direct3D 11, any vendor): glow and rays each have their own amount, size and shape, and the rays can be kept to the brighter lights only. Four presets to start from, and a view of the selected lights to set the threshold.
- **Masks**: an AOV or EXR layer, a separate sequence, or Cryptomatte IDs, to limit the bloom, the glare or both (for example only to the materials that must sparkle).
- Ships with the player and can be tried at once: without a license the viewer shows a watermark and export is blocked. A **perpetual license** for up to 3 computers is sold on [Gumroad](https://paologiuliani.gumroad.com/l/bloomglare).
- The plugin is **not open source** (see `LICENSE_BLOOM.txt`); it is loaded only when Bloom&Glare is opened in the Filters panel, so it costs nothing at startup.

**Why it helps:** the glow and sparkle a client expects, straight from the render, with no compositing pass.

## 6. Cryptomatte

- Works with Cryptomatte from **Octane**, Arnold, Redshift, V-Ray, Blender and other renderers that follow the standard.
- **Five modes**:
  - **IDs**: a different color for each object or material;
  - **Overlay**: selected objects stay bright, everything else is dimmed;
  - **Masked**: only the selection stays visible;
  - **Matte**: the mask in black and white;
  - **Off**: the normal image.
- **One-click selection** of an object in the viewer, or from the searchable list of names.
- **Separate Cryptomatte sequence**: if your renderer saves Cryptomatte in files separate from the beauty (like Octane
  with a dedicated pass), open the beauty and choose the matte sequence with *Load Cryptomatte sequence…*.
  Frames are matched by number and the mask is applied to the beauty.
- The mask applies to playback and movie export.
- In **ProRes 4444** the mask can become the movie's **alpha channel**.

**Why it helps:** you can isolate a product, a piece of jewelry or a character in seconds and deliver a movie that is already cut out,
without going through compositing.

## 7. Movie export (Ctrl+E)

- **H.264** and **H.265** (MP4), including NVIDIA NVENC hardware encoding.
- **ProRes** 422 Proxy, LT, 422, HQ and **4444** with alpha (MOV), with straight color (what Premiere Pro and Final Cut expect)
  or premultiplied.
- Color is applied **exactly as you see it** on screen (config, view, look, LUT, exposure, gamma, layer, mask, AOV stack).
- H.265 and ProRes are encoded from 16-bit-per-channel data. Files are tagged with the correct primaries and transfer curve
  (sRGB, Rec.709, P3, Rec.2020, PQ), so players display them with the right colors.
- Full range or In/Out only, 100/50/25% scale, frame rate of your choice.
- **Framing**: crop to 2.39:1, 16:9, 4:5, 1:1, 9:16... (for example a vertical cut for social media) or keep the frame with black bars.
- **Burn-in**: shot name, frame number, timecode, date and your own text burned into the corners, for dailies and client reviews.

**Why it helps:** from render to client movie in a single step, with no color difference between the preview and the final file.

### Output dither

- Adds a little noise just before the picture is rounded to an 8, 10 or 16-bit output, so smooth gradients do not show bands.
  It is separate from film grain and from debanding, and it is in **Filters → Finishing**.
- It applies to movie export (at the codec's depth), 16-bit PNG/TIFF sequences and Save frame / copy. It is never added to
  EXR files, scene-linear output or alpha.
- Triangular noise or an 8x8 ordered pattern; intensity in output steps (1 is the usual value); the same pattern on every frame
  or one that changes with the source frame; a seed. Preview, seek, reverse playback and export give the same result.
- It can be limited with a filter mask, and it is saved in the project and in undo.
- *Simulate output depth* shows the viewer rounded to 8, 10 or 6 bit, with or without the dither. 6 bit is exaggerated on
  purpose, to make the effect easy to see; use 100% zoom.
- **Limits:** video codecs convert RGB to YUV after the dither, so triangular noise works best, and exporting below 100% scale
  weakens it (a notice is shown). When dither is on and the output is 8 bit, frames reach FFmpeg already at 8 bit, so FFmpeg's own
  dither is not added on top.

**Why it helps:** smooth skies and gradients stay smooth in the delivered file.

### Animated GIF, APNG and WebP

- Choose them in the movie export dialog next to H.264, H.265 and ProRes. Range, frame rate, size, framing, burn-in and color work
  as for movies, and they are also available in batch conversion.
- **GIF**: up to 256 colors and transparency that is only on or off (alpha threshold). Time is in 1/100 s, so 24 fps becomes
  25 fps (the dialog says so). One palette for the whole clip (two passes, stable colors) or one per frame; palette dither none,
  Bayer or error diffusion (Sierra, Floyd-Steinberg). It plays everywhere.
- **APNG**: lossless 8-bit with full alpha, large files. **WebP**: lossless or lossy (quality, effort), full alpha, small files.
- **Loop**: forever, once or a number of times. A **max width** field reduces the picture, never enlarges it.
- **Transparency is an explicit choice**: fill with black, white, a color or the viewer background, or keep it.
- A lower frame rate than the shot skips frames and keeps the duration; a higher one plays faster.
- The palette dither replaces the output dither for GIF, and output dither is not applied to lossy WebP. These files carry no
  color tag, so viewers assume sRGB; a note appears when the display is not sRGB-like.
- Format limits are reported with a clear message before the export starts (GIF: 2000 frames and 4 megapixels per frame;
  APNG: 10000 frames and 16 megapixels; WebP: 5000 frames and 16383 pixels per side). The file appears only when the export
  succeeds, and the completion message shows its size.
- From the command line: `--codec gif|apng|webp` (or the file extension) and an optional `--anim` string such as
  `"loops=3,colors=128,palette=frame,dither=bayer:2,fps=12,maxwidth=480"`.

**Why it helps:** a short loop for a chat, a presentation or a web page, straight from the render with the colors you see.

### Deliveries: a queue of outputs

- **Deliveries** (main menu or command palette) holds several outputs of the same work. *Add to queue* in the movie and image
  export dialogs stores the current look and output settings as a job, without rendering.
- A job's look is frozen when it is added: later edits to the shot do not change it. *Update look* or *Update all looks* takes
  the current look, and the window shows when a job's look differs from the current one.
- Name and folder templates with `{shot}`, `{version}`, `{job}`, `{codec}`, `{format}`, `{width}`, `{height}` and `{date}`;
  the resolved path is shown as you type.
- A job whose output would overwrite another job's output, an existing file or a source image is refused before rendering, with
  the reason. A movie job can be set to replace its file, and an image job can resume.
- Run all or run selected, one job at a time. States: prepared, running, done, cancelled, failed, skipped. Cancel a job or the
  queue, retry, duplicate, reorder, switch a job off with its checkbox, or stop at the first error. Your own look, range and
  export settings come back afterwards.
- The queue is saved in the project file and never runs by itself when a project opens.
- From the command line: `SequencePlayer project.lbsp --run-deliveries [--stop-on-error] [--deliveries-report file]`.
  Exit code 0 = all done, 1 = a job failed or no project, 2 = cancelled.

**Why it helps:** prepare the review movie, the master and the image sequence once, then run them together, for example overnight.

### Image sequence export and resume

- Besides movies, **Export image sequence** (Ctrl+Shift+E) writes PNG/TIFF 16-bit or OpenEXR half/float at full resolution.
- **Resume an interrupted export**: the finished files are kept and skipped, only the missing frames are rendered, and nothing is
  overwritten. A small description file next to the frames lets a resume refuse different settings or a different look; folders
  exported by earlier versions have no such file and cannot be resumed. Progress shows written and skipped files separately.
  Command line: `--image-resume`.

**Why it helps:** an export that was cut short continues where it stopped instead of starting again.

## 8. Batch conversion (Ctrl+B)

- Add several sequences, or an entire folder with all its subfolders: every sequence inside is found automatically.
- The same settings for all of them: format, quality, size, fps, layer, color management.
- Save next to each sequence or into a single folder, skipping movies that already exist.
- A table shows the status of each sequence, along with overall progress.
- Also available from the command line to automate your pipeline.

**Why it helps:** at the end of the day, you can convert every version of every shot in a single operation.

## 9. Windows integration

- The installer registers the supported formats: Layerbase Sequence Player appears in **"Open with"** and in **Default apps**.
  For extensions that have no associated program (often EXR and DPX) it becomes the default right away.
- Dedicated icons for the program and for associated files.
- Per-user installation without administrator rights; clean uninstall.
- **Portable version**: a zip to extract and run, with settings stored next to the program. Nothing is installed or written to the registry, ideal for studio machines where you cannot install software.

## 10. Lightweight and free

- Everything included: FFmpeg for movie export ships with the program, and no runtimes need to be installed.
- No account, no registration. The only network access is an optional daily update check that downloads a small version file:
  no personal data or usage statistics are sent, and you can turn it off in Settings.
  Activating the optional Bloom&Glare plugin contacts the license server once, then every few months, with the license key and a hash of the computer id.
- **Open source (MIT license)**: free for personal and commercial use; the source code is on GitHub.
- Built on industry-standard libraries: OpenColorIO and OpenEXR (Academy Software Foundation), FFmpeg for export.

---

## Main shortcuts

| Key | Action |
|---|---|
| Ctrl+P | search actions, EXR layers and recent sequences |
| Space | play / pause |
| J / K / L | reverse / stop / forward |
| ← / → | previous / next frame |
| I / O / U | set in / set out / clear |
| PageUp / PageDown | previous / next shot boundary |
| F, 1 | fit, 100% |
| R G B A Y, C | channels, back to RGB |
| Tab | hide interface |
| F11 / double-click | fullscreen |
| Ctrl+C / Ctrl+S | copy frame / save frame |
| Ctrl+Shift+R | show frame in File Explorer |
| Alt+↑ / Alt+↓ | newer / older version |
| W / X | compare mode / swap A and B |
| N / E / Z | NaN check / false color / zebra |
| H | scopes |
| Ctrl+I | metadata |
| Ctrl+E | export movie |
| Ctrl+B | batch convert |

---

*Layerbase Sequence Player — created by Layerbase Luxury Vision · https://layerbase.it*
