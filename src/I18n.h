#pragma once

enum class Lang { English = 0, Italian = 1 };

// X(id, english, italian)
#define STRING_TABLE(X) \
    X(DualScreen, "Dual screen", "Doppio schermo") \
    X(DualNeedMonitors, "Connect two monitors to enable dual screen.", "Collega due monitor per attivare il doppio schermo.") \
    X(DualFailed, "Cannot share the video renderer with this monitor. Single window retained.", "Impossibile condividere il renderer con questo monitor. Ripristinata la finestra unica.") \
    X(DualDisconnected, "Monitor disconnected: single window restored.", "Monitor scollegato: ripristinata la finestra unica.") \
    X(DualHint, "Video on the primary monitor, controls on the other. Use the arrow to choose monitors. Close video or press Esc there to return.", "Video sul monitor principale, controlli sull'altro. La freccia permette di scegliere i monitor. Chiudi il video o premi Esc sul video per tornare.") \
    X(DualControls, "Controls monitor", "Monitor controlli") \
    X(DualVideo, "Video monitor", "Monitor video") \
    X(DualSwap, "Swap screens", "Scambia schermi") \
    X(DualClean, "Image only (F11 on video)", "Solo immagine (F11 sul video)") \
    X(ReframeEnable, "Enable output framing", "Attiva inquadratura di uscita") \
    X(ReframeEdit, "Edit framing handles", "Modifica inquadratura con maniglie") \
    X(ReframeHint, "Drag inside to move the video; the round handle rotates the video inside a fixed frame. Edge handles resize the crop. Aspect presets fill the source and crop the excess. Escape cancels a drag. Wheel/middle drag navigate the viewer.", "Trascina dentro per spostare il video; il cerchio ruota il video dentro il riquadro fisso. Le maniglie ai bordi ridimensionano il crop. I preset riempiono il fotogramma tagliando l'eccesso. Esc annulla il trascinamento. Rotella/tasto centrale navigano il viewer.") \
    X(ReframeCompare, "A/B shows original framing; output framing remains active for export.", "Il confronto A/B mostra le inquadrature originali; il reframe resta attivo per export.") \
    X(ReframeFree, "Free aspect", "Rapporto libero") \
    X(ReframeCenterX, "Center X (source fraction)", "Centro X (frazione sorgente)") \
    X(ReframeCenterY, "Center Y (source fraction)", "Centro Y (frazione sorgente)") \
    X(ReframeWidth, "Crop width (source fraction)", "Larghezza crop (frazione sorgente)") \
    X(ReframeHeight, "Crop height (source fraction)", "Altezza crop (frazione sorgente)") \
    X(ReframeScale, "Content scale", "Scala contenuto") \
    X(ReframeRotation, "Rotation", "Rotazione") \
    X(ReframeEdges, "Outside source", "Oltre i bordi sorgente") \
    X(ReframeTransparent, "Transparent", "Trasparente") \
    X(ReframeBlack, "Black", "Nero") \
    X(ReframeExtend, "Extend edge", "Estendi bordo") \
    X(ReframeResolution, "Output width / height: 0 uses crop pixels. Explicit values may change the aspect ratio.", "Larghezza / altezza di uscita: 0 usa i pixel del crop. Valori espliciti possono cambiare il rapporto.") \
    X(ReframeTooLarge, "Output exceeds the 64 megapixel limit.", "Uscita oltre il limite di 64 megapixel.") \
    X(ReframePreview, "Output preview", "Anteprima di uscita") \
    X(ReframeOverlay, "REFRAME - fixed output frame", "REFRAME - riquadro di uscita fisso") \
    X(GradePanelHint, "Drag the left edge to resize. Ctrl+click a value to type.", "Trascina il bordo sinistro per ridimensionare. Ctrl+clic su un valore per scriverlo.") \
    X(DualPanelHint, "Drag the divider to resize. Ctrl+click a value to type.", "Trascina il divisore per ridimensionare. Ctrl+clic su un valore per scriverlo.") \
    X(CommonMasks, "Filter masks", "Maschere filtri") \
    X(FilterOnlyActive, "Only active", "Solo attivi") \
    X(FilterNoneActive, "No filter is on.", "Nessun filtro attivo.") \
    X(FilterMaskOutput, "Output mask", "Maschera risultato") \
    X(FilterMaskSources, "Light source mask", "Maschera sorgenti luminose") \
    X(CommonMasksHint, "One mask per filter, shared by its AOV instances. Grade masks point corrections; texture and clarity have their own masks. Luma uses raw Rec.709 RGB weights. External frames match source frame numbers exactly; gaps give zero coverage. Preview is viewer-only.", "Una maschera per filtro, condivisa tra le sue istanze AOV. Grade limita le correzioni puntuali; texture e clarity hanno maschere proprie. Luma usa pesi Rec.709 sui dati RGB grezzi. Frame esterni abbinati per numero; frame mancanti: copertura zero. Anteprima solo nel viewer.") \
    X(MaskGlobal, "Global (no mask)", "Globale (senza maschera)") \
    X(MaskOwnAlpha, "Source alpha / AOV", "Alpha sorgente / AOV") \
    X(MaskOwnLuma, "Source luma / AOV", "Luma sorgente / AOV") \
    X(MaskExternalAlpha, "External sequence alpha", "Alpha sequenza esterna") \
    X(MaskExternalLuma, "External sequence luma", "Luma sequenza esterna") \
    X(MaskBloomOutput, "This mask blends the Bloom result. The mask in the Bloom panel selects light sources.", "Questa maschera miscela il risultato Bloom. La maschera nel pannello Bloom seleziona le sorgenti luminose.") \
    X(MaskSameFile, "Main sequence", "Sequenza principale") \
    X(MaskChoose, "Choose mask sequence...", "Scegli sequenza maschera...") \
    X(MaskLayer, "Mask layer", "Layer maschera") \
    X(MaskDefault, "Default layer", "Layer predefinito") \
    X(MaskNoManifest, "No manifest: enter comma-separated hexadecimal IDs below.", "Manifest assente: inserisci sotto gli ID esadecimali separati da virgola.") \
    X(MaskBlack, "Mask black", "Nero maschera") \
    X(MaskWhite, "Mask white", "Bianco maschera") \
    X(MaskFeather, "Feather", "Sfumatura") \
    X(MaskExpand, "Expand / contract", "Espandi / contrai") \
    X(MaskInvert, "Invert mask", "Inverti maschera") \
    X(MaskMissing, "Missing or loading mask: zero coverage.", "Maschera assente o in caricamento: copertura zero.") \
    X(MaskReload, "Reload masks", "Ricarica maschere") \
    X(GradeDetail, "Texture and clarity", "Texture e clarity") \
    X(GradeDetailHint, "Fine and broad local luminance contrast before point grading, in linear working RGB. Negative amounts soften detail. Radii use source pixels; protection limits halos and excludes transparent neighbors.", "Contrasto locale fine e ampio della luminanza, in RGB lineare prima delle correzioni puntuali. Valori negativi ammorbidiscono il dettaglio. Raggi in pixel sorgenti; protezione da aloni e vicini trasparenti.") \
    X(GradeSelective, "Selective color", "Colore selettivo") \
    X(GradeSelectiveEnable, "Enable selective color", "Attiva colore selettivo") \
    X(GradeSelectiveHint, "Select original working RGB before grading, then correct the graded result. Soft hue/saturation/luminance ranges; luminance is relative to 18% gray. Preview is viewer-only.", "Seleziona RGB di lavoro prima del grade e correggi il risultato elaborato. Intervalli morbidi di tinta/saturazione/luminanza; luminanza relativa al grigio 18%. Anteprima solo nel viewer.") \
    X(GradePickColor, "Pick color", "Campiona colore") \
    X(GradeSelectPreview, "Preview selection", "Anteprima selezione") \
    X(GradeSelectRange, "Selection ranges", "Intervalli di selezione") \
    X(GradeSelectHue, "Selected hue", "Tinta selezionata") \
    X(GradeSelectSat, "Selected saturation", "Saturazione selezionata") \
    X(GradeSelectLight, "Selected luminance", "Luminanza selezionata") \
    X(GradeSatWidth, "Saturation half-width", "Semiampiezza saturazione") \
    X(GradeLightWidth, "Luminance half-width", "Semiampiezza luminanza") \
    X(GradeWhiteBalance, "White balance", "Bilanciamento del bianco") \
    X(GradeWhiteBalanceEnable, "Enable white balance", "Attiva bilanciamento") \
    X(GradeWhiteBalanceHint, "Relative warm/cool and green/magenta in working RGB, not photographic Kelvin. Pick a neutral patch on A to balance RGB before grading. Fine gains remain editable.", "Caldo/freddo e verde/magenta relativi nello spazio RGB di lavoro, senza scala Kelvin fotografica. Campiona un'area neutra su A prima del grade. Guadagni RGB regolabili.") \
    X(GradeTemperature, "Temperature (relative)", "Temperatura (relativa)") \
    X(GradeTint, "Tint (green / magenta)", "Tinta (verde / magenta)") \
    X(GradePickRadius, "Sample radius (source pixels)", "Raggio campione (pixel sorgente)") \
    X(GradePickNeutral, "Pick neutral patch", "Campiona area neutra") \
    X(GradePickHint, "Click the image on A. Esc cancels. Mask/ID inspection must be off.", "Clicca sull'immagine A. Esc annulla. Disattiva l'ispezione matte/ID.") \
    X(GradePickInvalid, "Choose a visible patch with finite, positive RGB values.", "Scegli un'area visibile con RGB positivi e finiti.") \
    X(GradeWheels, "Color wheels", "Ruote colore") \
    X(GradeWheelsEnable, "Enable wheels", "Attiva ruote") \
    X(GradeWheelsHint, "Global and tonal tints preserve working luminance; EV changes brightness. Drag the wheel or enter numeric values. Double-click to clear tint. Positive balance expands shadows; blend softens transitions. Black stays black.", "Tinte globali e tonali a luminanza costante; EV regola la luminosita. Trascina la ruota o usa valori numerici. Doppio clic azzera la tinta. Balance positivo estende le ombre; blending ammorbidisce i passaggi. Il nero resta nero.") \
    X(GradeGlobal, "Global", "Globale") \
    X(GradeMidtones, "Midtones", "Mezzitoni") \
    X(GradeWheelReset, "Reset this wheel", "Ripristina questa ruota") \
    X(GradeWheelBalance, "Tonal balance", "Balance tonale") \
    X(GradeWheelBlend, "Tonal blending", "Blending tonale") \
    X(GradeMixer, "Color Mixer", "Color Mixer") \
    X(GradeMixerEnable, "Enable mixer", "Attiva mixer") \
    X(GradeMixerHint, "Hue families of the working RGB space, with soft overlapping ranges. Hue/saturation preserve working luminance; luminance is an EV gain. Neutral and nonpositive-luminance pixels are protected.", "Famiglie di tinta nello spazio RGB di lavoro, con intervalli morbidi sovrapposti. Tinta/saturazione conservano la luminanza; il controllo luminanza agisce in EV. Neutri e luminanza non positiva sono protetti.") \
    X(GradeRed, "Reds", "Rossi") \
    X(GradeOrange, "Oranges", "Arancioni") \
    X(GradeYellow, "Yellows", "Gialli") \
    X(GradeGreen, "Greens", "Verdi") \
    X(GradeAqua, "Aquas", "Acquamarina") \
    X(GradeBlue, "Blues", "Blu") \
    X(GradePurple, "Purples", "Viola") \
    X(GradeMagenta, "Magentas", "Magenta") \
    X(GradeHue, "Hue", "Tinta") \
    X(GradeLuminance, "Luminance", "Luminanza") \
    X(GradeHueWidth, "Hue half-width", "Semiampiezza tinta") \
    X(GradeBandReset, "Reset this family", "Ripristina questa famiglia") \
    X(GradeCurves, "Curves", "Curve") \
    X(GradeCurvesEnable, "Enable curves", "Attiva curve") \
    X(GradeCurveHelp, "Double-click to add; drag to move; right-click to remove an interior point. Ctrl-click numeric sliders for precise values.", "Doppio clic per aggiungere; trascina per spostare; clic destro per eliminare un punto interno. Ctrl+clic sui cursori per valori precisi.") \
    X(GradeCurveDomain, "Log scale: 0 = black, 0.125 = 18% gray, 1 = 45.9 linear. Master then RGB; endpoint slopes extend negative/HDR values without clipping to 0..1.", "Scala log: 0 = nero, 0.125 = grigio 18%, 1 = 45.9 lineare. Master poi RGB; oltre gli estremi la pendenza prolunga i valori negativi/HDR senza taglio a 0..1.") \
    X(GradeMaster, "Master", "Master") \
    X(GradeCurveInput, "Input (log)", "Ingresso (log)") \
    X(GradeCurveOutput, "Output (log)", "Uscita (log)") \
    X(GradeCurveReset, "Reset this curve", "Ripristina questa curva") \
    X(GradeParametric, "Parametric tones", "Toni parametrici") \
    X(GradeSplitLow, "Dark / shadow boundary", "Confine neri / ombre") \
    X(GradeSplitMid, "Shadow / light boundary", "Confine ombre / luci") \
    X(GradeSplitHigh, "Light / highlight boundary", "Confine luci / bianchi") \
    X(ExportImages, "Export image sequence", "Esporta sequenza immagini") \
    X(ImageFolder, "Output folder", "Cartella di uscita") \
    X(ImageBrowse, "Choose folder...", "Scegli cartella...") \
    X(ImagePrefix, "Filename prefix", "Prefisso file") \
    X(ImageFormat, "Image format", "Formato immagini") \
    X(ImageLinear, "Scene-linear HDR", "HDR lineare") \
    X(ImageLinearHint, "EXR in the OCIO scene-linear working space: source filters, composite, grade and exposure. Excludes LUT, view, gamma and display finishing. Full resolution.", "EXR nello spazio lineare OCIO: filtri sorgente, composito, grade ed esposizione. Esclude LUT, vista, gamma e finitura display. Piena risoluzione.") \
    X(ImageDisplayHint, "Current display result including grade, OCIO/LUT and finishing. RGB, full resolution; viewer backgrounds and diagnostic previews excluded. Integer outputs clamp to 0..1.", "Risultato display con grade, OCIO/LUT e finitura. RGB, piena risoluzione; esclusi sfondi viewer e anteprime diagnostiche. I formati interi limitano i valori a 0..1.") \
    X(ImageAlpha, "Keep alpha", "Mantieni alpha") \
    X(ImagePremult, "Premultiplied RGB", "RGB premoltiplicato") \
    X(ImageFirst, "First source frame", "Primo frame sorgente") \
    X(ImageLast, "Last source frame", "Ultimo frame sorgente") \
    X(ImageSourceNumbers, "Keep source frame numbers", "Mantieni numeri frame sorgenti") \
    X(ImageStartNumber, "Output starts at", "Numerazione da") \
    X(ImagePadding, "Number of digits", "Numero di cifre") \
    X(ImageOverwriteHint, "Existing files and source images are never overwritten. Each completed frame is published atomically; completed files are kept after cancel or failure.", "File esistenti e immagini sorgenti non vengono sovrascritti. Ogni frame viene pubblicato completo; i file completati restano dopo annullamento o errore.") \
    X(ImagePartialHint, "Cancellation stops after the current file finishes. Completed files are kept; temporary files are cleaned up.", "L'annullamento termina dopo il file in corso. I file completati restano; i temporanei vengono eliminati.") \
    X(ImageFilesKept, "completed files kept", "file completati conservati") \
    X(ImageCancelled, "Image export cancelled", "Export immagini annullato") \
    X(GradeTitle, "Color grade", "Color grade") \
    X(GradeEnable, "Enable grade", "Attiva grade") \
    X(GradeControls, "Tone and color", "Tono e colore") \
    X(GradeBypass, "Bypass grade", "Bypass grade") \
    X(GradeDomain, "Scene-linear working space, before exposure/LUT/OCIO view. Global grade on A/final composite; B unchanged. Tone sliders are weighted exposure adjustments.", "Spazio di lavoro lineare, prima di esposizione/LUT/vista OCIO. Grade globale su A/composito finale; B invariato. I controlli tonali regolano l'esposizione delle rispettive zone.") \
    X(GradeUnavailable, "Requires color management and a scene_linear role; grade is bypassed.", "Richiede color management e ruolo scene_linear; grade in bypass.") \
    X(GradeContrast, "Contrast", "Contrasto") \
    X(GradePivot, "Contrast pivot", "Pivot contrasto") \
    X(GradeShadows, "Shadows", "Ombre") \
    X(GradeHighlights, "Highlights", "Alte luci") \
    X(GradeBlacks, "Blacks", "Neri") \
    X(GradeWhites, "Whites", "Bianchi") \
    X(GradeSaturation, "Saturation", "Saturazione") \
    X(GradeVibrance, "Vibrance", "Vividezza") \
    X(OpenProject, "Open project...", "Apri progetto...") \
    X(SaveProject, "Save project as...", "Salva progetto come...") \
    X(ProjectSaved, "Project saved", "Progetto salvato") \
    X(ProjectOpened, "Project opened", "Progetto aperto") \
    X(Undo, "Undo", "Annulla") \
    X(Redo, "Redo", "Ripeti") \
    X(DefireflyControls, "Defirefly controls", "Controlli Defirefly") \
    X(DefireflyHint, "Isolated bright pixels, before denoise/Bloom. HDR source values; integer files use linearized sRGB. Applies to A and stack layers, not B. Tiny legitimate highlights may also be reduced.", "Pixel luminosi isolati, prima di denoise/Bloom. Valori HDR sorgente; file interi in sRGB linearizzato. Agisce su A e sui layer dello stack, non su B. Anche piccoli riflessi reali possono essere attenuati.") \
    X(DefireflyPreview, "Affected pixels (viewer only)", "Pixel interessati (solo viewer)") \
    X(FinishEnable, "Enabled", "Attivo") \
    X(FinishTitle, "Finishing", "Finitura") \
    X(FinishDomain, "After OCIO/LUT, in display-referred float. Applies to the final composite; B stays unchanged.", "Dopo OCIO/LUT, in float riferito al display. Agisce sul composito finale; B resta invariato.") \
    X(FinishBypass, "Bypass finishing", "Bypass finitura") \
    X(FinishSharpen, "Sharpen", "Nitidezza") \
    X(FinishDeband, "Debanding", "Debanding") \
    X(FinishVignette, "Vignette", "Vignettatura") \
    X(FinishGrain, "Film grain", "Grana") \
    X(FinishAmount, "Amount", "Intensita") \
    X(FinishRadius, "Radius (source px)", "Raggio (px sorgente)") \
    X(FinishThreshold, "Threshold", "Soglia") \
    X(FinishProtect, "Edge / texture protection", "Protezione bordi / texture") \
    X(FinishPreview, "Preview (viewer only)", "Anteprima (solo viewer)") \
    X(FinishNormal, "Result", "Risultato") \
    X(FinishDetail, "Sharpen detail x4", "Dettaglio nitidezza x4") \
    X(FinishDifference, "Deband difference x4", "Differenza debanding x4") \
    X(FinishExposure, "Edge exposure (EV)", "Esposizione bordi (EV)") \
    X(FinishVRadius, "Inner radius", "Raggio interno") \
    X(FinishSoft, "Softness", "Morbidezza") \
    X(FinishRound, "Roundness", "Rotondita") \
    X(FinishRoundHint, "0: rectangle. 1: ellipse. Intermediate values round the corners.", "0: rettangolo. 1: ellisse. I valori intermedi arrotondano gli angoli.") \
    X(FinishCenterX, "Center X", "Centro X") \
    X(FinishCenterY, "Center Y", "Centro Y") \
    X(FinishAnchor, "Anchored to the source frame, before any export crop.", "Ancorata al frame sorgente, prima del crop di export.") \
    X(FinishSize, "Size (source px)", "Dimensione (px sorgente)") \
    X(FinishRough, "Roughness", "Rugosita") \
    X(FinishChroma, "Color grain", "Grana cromatica") \
    X(FinishShadows, "Shadows", "Ombre") \
    X(FinishHighlights, "Highlights", "Alte luci") \
    X(FinishAnimated, "Animated (source frame)", "Animata (frame sorgente)") \
    X(FinishSeed, "Seed", "Seed") \
    X(FinishReset, "Reset parameters", "Ripristina parametri") \
    X(FinishActive, "Finishing active", "Finitura attiva") \
    X(FinishError, "Finishing unavailable", "Finitura non disponibile") \
    X(BackgroundTitle, "Viewer background", "Sfondo del viewer") \
    X(BackgroundBlack, "Black", "Nero") \
    X(BackgroundWhite, "White", "Bianco") \
    X(BackgroundColor, "Custom color", "Colore personalizzato") \
    X(BackgroundChecker, "Checkerboard", "Scacchiera") \
    X(BackgroundImage, "Reference image", "Immagine di riferimento") \
    X(BackgroundLoad, "Load reference image...", "Carica immagine di riferimento...") \
    X(BackgroundReload, "Reload saved reference", "Ricarica riferimento salvato") \
    X(BackgroundClear, "Remove reference", "Rimuovi riferimento") \
    X(BackgroundHint, "Display colors. Viewer only; captures, scopes and exports exclude this background. Reference images are stretched to the frame.", "Colori del display. Solo viewer; catture, scopes ed export escludono questo sfondo. Il riferimento viene adattato al frame.") \
    X(BackgroundPending, "Reference not loaded; showing checkerboard.", "Riferimento non caricato; viene mostrata la scacchiera.") \
    X(BackgroundFormat, "Use a display-ready PNG, JPEG or TIFF for the reference.", "Usa un PNG, JPEG o TIFF gia preparato per il display come riferimento.") \
    X(BackgroundCell, "Checker size (screen px)", "Dimensione quadri (px schermo)") \
    X(BackgroundDark, "Dark squares", "Quadri scuri") \
    X(BackgroundLight, "Light squares", "Quadri chiari") \
    X(CommandPalette,    "Command palette",                      "Palette comandi") \
    X(CommandSearch,     "Search actions, EXR layers, recent sequences...", "Cerca azioni, layer EXR, sequenze recenti...") \
    X(CommandHint,       "Up / Down  navigate     Enter  run     Esc  close", "Su / Giu  scegli     Invio  esegui     Esc  chiudi") \
    X(CommandEmpty,      "No matches. Try export, color, layer or a file name.", "Nessun risultato. Prova export, colore, layer o un nome file.") \
    X(CommandNeedsSeq,   "Open a sequence first",                 "Apri prima una sequenza") \
    X(CommandNeedsFrame, "Wait for a readable frame",             "Attendi un frame leggibile") \
    X(CommandActions,    "Actions",                              "Azioni") \
    X(CommandCrypto,     "Cryptomatte",                          "Cryptomatte") \
    X(CommandLayers,     "EXR layers",                           "Layer EXR") \
    X(CommandRecent,     "Recent sequences",                     "Sequenze recenti") \
    X(CommandReset,      "Reset exposure and gamma",             "Azzera esposizione e gamma") \
    X(CommandFullscreen, "Toggle fullscreen",                    "Attiva / disattiva schermo intero") \
    X(CommandInterface,  "Show / hide interface",                 "Mostra / nascondi interfaccia") \
    X(Command100,        "View at 100%",                          "Vista al 100%") \
    X(WelcomeTitle,      "Your next frame starts here.",          "Il prossimo frame parte da qui.") \
    X(WelcomeSubtitle,   "Drop a render. Find your look. Press play.", "Trascina un render. Scegli il look. Premi play.") \
    X(WelcomeRecent,     "PICK UP WHERE YOU LEFT OFF",            "RIPRENDI DA DOVE ERI RIMASTO") \
    X(WelcomeTools,      "EXR / ACES / AgX / Cryptomatte",         "EXR / ACES / AgX / Cryptomatte") \
    X(Open,              "Open...",                               "Apri...") \
    X(OpenFolder,        "Open folder...",                        "Apri cartella...") \
    X(Recent,            "Recent",                                "Recenti") \
    X(NoRecent,          "No recent files",                       "Nessun file recente") \
    X(Settings,          "Settings",                              "Impostazioni") \
    X(About,             "About",                                 "Informazioni") \
    X(Exit,              "Exit",                                  "Esci") \
    X(DropHint,          "Drop an image sequence here",           "Trascina qui una sequenza di immagini") \
    X(DropHint2,         "or press Ctrl+O to open a file",        "oppure premi Ctrl+O per aprire un file") \
    X(Config,            "Config",                                "Config") \
    X(BuiltinConfigs,    "Built-in configs",                      "Config integrate") \
    X(LoadCustomConfig,  "Load custom config.ocio...",            "Carica config.ocio personalizzata...") \
    X(RecentConfigs,     "Recent custom configs",                 "Config personalizzate recenti") \
    X(EnvConfig,         "From $OCIO environment variable",       "Da variabile d'ambiente $OCIO") \
    X(Input,             "Input",                                 "Input") \
    X(Display,           "Display",                               "Display") \
    X(View,              "View",                                  "Vista") \
    X(Look,              "Look",                                  "Look") \
    X(NoLook,            "None",                                  "Nessuno") \
    X(Exposure,          "Exposure",                              "Esposizione") \
    X(Gamma,             "Gamma",                                 "Gamma") \
    X(ColorManaged,      "Color management",                      "Gestione colore") \
    X(Search,            "Search...",                             "Cerca...") \
    X(AutoDetect,        "Auto (from file type)",                 "Auto (da tipo file)") \
    X(Fps,               "fps",                                   "fps") \
    X(FrameRate,         "Frame rate",                            "Frame rate") \
    X(Custom,            "Custom",                                "Personalizzato") \
    X(Loop,              "Loop",                                  "Loop") \
    X(Once,              "Play once",                             "Riproduci una volta") \
    X(PingPong,          "Ping-pong",                             "Ping-pong") \
    X(Play,              "Play",                                  "Riproduci") \
    X(Pause,             "Pause",                                 "Pausa") \
    X(PlayReverse,       "Play reverse",                          "Riproduci al contrario") \
    X(StepBack,          "Previous frame",                        "Frame precedente") \
    X(StepForward,       "Next frame",                            "Frame successivo") \
    X(FirstFrame,        "First frame",                           "Primo frame") \
    X(LastFrame,         "Last frame",                            "Ultimo frame") \
    X(Fit,               "Fit",                                   "Adatta") \
    X(Channels,          "Channels",                              "Canali") \
    X(Language,          "Language",                              "Lingua") \
    X(LangAuto,          "Automatic (system)",                    "Automatica (sistema)") \
    X(DefaultFps,        "Default frame rate",                    "Frame rate predefinito") \
    X(CacheMemory,       "Cache memory",                          "Memoria cache") \
    X(FileAssoc,         "File associations",                     "Associazioni file") \
    X(Register,          "Register file types",                   "Registra tipi di file") \
    X(Unregister,        "Remove registration",                   "Rimuovi registrazione") \
    X(DefaultApps,       "Set as default app...",                 "Imposta come app predefinita...") \
    X(Registered,        "Registered: Layerbase Sequence Player appears in \"Open with\".", "Registrato: Layerbase Sequence Player compare in \"Apri con\".") \
    X(NotRegistered,     "Not registered.",                       "Non registrato.") \
    X(Close,             "Close",                                 "Chiudi") \
    X(Frame,             "Frame",                                 "Frame") \
    X(Frames,            "frames",                                "frame") \
    X(Cached,            "cached",                                "in cache") \
    X(LoadError,         "Cannot load frame",                     "Impossibile caricare il frame") \
    X(ConfigError,       "OCIO error",                            "Errore OCIO") \
    X(Shortcuts,         "Shortcuts",                             "Scorciatoie") \
    X(ShortcutsText,     "Ctrl+P  command palette\nSpace  play/pause\nJ / K / L  reverse / stop / forward\nLeft / Right  step\nHome / End  first / last\nI / O  in / out point,  U  clear\nF  fit,  1  100%,  wheel  zoom,  middle drag  pan\nR G B A  channels,  C  RGB\n[ ] or - +  exposure,  Backspace  reset\nTab  hide UI,  F11 / double click  fullscreen\nCtrl+C  copy frame,  Ctrl+S  save frame,  Ctrl+Shift+R  show in Explorer\nCtrl+E  export movie,  Ctrl+B  batch convert\nAlt+Up / Alt+Down  newer / older version\nW  compare mode,  X  swap A/B\nN  NaN check,  E  false color,  Z  zebra,  H  scopes,  Ctrl+I  metadata", \
                                                                  "Ctrl+P  palette comandi\nSpazio  play/pausa\nJ / K / L  indietro / stop / avanti\nSinistra / Destra  frame singolo\nHome / Fine  primo / ultimo\nI / O  punto in / out,  U  azzera\nF  adatta,  1  100%,  rotella  zoom,  tasto centrale  sposta\nR G B A  canali,  C  RGB\n[ ] oppure - +  esposizione,  Backspace  reset\nTab  nascondi UI,  F11 / doppio clic  schermo intero\nCtrl+C  copia frame,  Ctrl+S  salva frame,  Ctrl+Shift+R  mostra in Esplora risorse\nCtrl+E  esporta filmato,  Ctrl+B  conversione batch\nAlt+Su / Alt+Giù  versione successiva / precedente\nW  modalità confronto,  X  scambia A/B\nN  controllo NaN,  E  falsi colori,  Z  zebra,  H  scope,  Ctrl+I  metadati") \
    X(AboutText,         "Fast image sequence player with OpenColorIO, ACES 1.3 and ACES 2.0 support.", \
                                                                  "Player veloce di sequenze di immagini con supporto OpenColorIO, ACES 1.3 e ACES 2.0.") \
    X(InOut,             "In/Out",                                "In/Out") \
    X(ClearInOut,        "Clear in/out",                          "Azzera in/out") \
    X(ResetExposure,     "Reset exposure and gamma",              "Reimposta esposizione e gamma") \
    X(Actual,            "actual",                                "effettivi") \
    X(BlenderConfigs,    "Blender (installed)",                   "Blender (installato)") \
    X(AboutTitle,        "About Layerbase Sequence Player",       "Informazioni su Layerbase Sequence Player") \
    X(CreatedBy,         "Created by",                            "Creato da") \
    X(FreewareText,      "Free and open source (MIT license), also for commercial use.", "Gratuito e open source (licenza MIT), anche per uso commerciale.") \
    X(License,           "License",                               "Licenza") \
    X(SourceCode,        "Source code (GitHub)",                  "Codice sorgente (GitHub)") \
    X(ThirdParty,        "Third-party licenses",                  "Licenze di terze parti") \
    X(Info,              "Info",                                  "Info") \
    X(Layer,             "Layer",                                 "Layer") \
    X(MatteOff,          "Off",                                   "Off") \
    X(MatteIds,          "IDs",                                   "ID") \
    X(MatteOverlay,      "Overlay",                               "Evidenzia") \
    X(MatteMasked,       "Masked",                                "Mascherato") \
    X(MatteMatte,        "Matte",                                 "Matte") \
    X(CryptoHint,        "Click objects in the viewer to add or remove them from the mask. Masked and Matte are applied to playback and export.", \
                                                                  "Clicca sugli oggetti nel viewer per aggiungerli o toglierli dalla maschera. Mascherato e Matte valgono per riproduzione ed export.") \
    X(LastPick,          "Last pick",                             "Ultimo click") \
    X(Selected,          "Selected",                              "Selezionati") \
    X(ClearSelection,    "Clear",                                 "Azzera") \
    X(Objects,           "Objects",                               "Oggetti") \
    X(NoManifest,        "No manifest in this file: select by clicking in the viewer.", "Nessun manifest nel file: seleziona cliccando nel viewer.") \
    X(LoadMatte,         "Load Cryptomatte sequence...",          "Carica sequenza Cryptomatte...") \
    X(RemoveMatte,       "Remove",                                "Rimuovi") \
    X(MatteSource,       "Matte from",                            "Matte da") \
    X(MatteOwn,          "this sequence",                         "questa sequenza") \
    X(MatteMissing,      "frames without matte",                  "frame senza matte") \
    X(NoCryptoHere,      "This sequence has no Cryptomatte. Load the Cryptomatte sequence rendered with it to mask it by object or material.", \
                                                                  "Questa sequenza non contiene Cryptomatte. Carica la sequenza Cryptomatte renderizzata insieme per mascherarla per oggetto o materiale.") \
    X(NoCryptoInFile,    "No Cryptomatte layers in",              "Nessun layer Cryptomatte in") \
    X(MatteLoaded,       "Cryptomatte loaded",                    "Cryptomatte caricato") \
    X(Updates,           "Updates",                               "Aggiornamenti") \
    X(CheckUpdates,      "Check for updates (once a day)",        "Controlla aggiornamenti (una volta al giorno)") \
    X(CheckNow,          "Check now",                             "Controlla ora") \
    X(UpdatePrivacy,     "Only a small version file is downloaded from GitHub: no personal data or usage statistics are sent.", \
                                                                  "Viene scaricato solo un piccolo file di versione da GitHub: nessun dato personale o statistica d'uso viene inviato.") \
    X(UpToDate,          "You have the latest version.",          "Hai già l'ultima versione.") \
    X(UpdateFailed,      "Could not check for updates.",          "Impossibile controllare gli aggiornamenti.") \
    X(UpdateAvailable,   "New version available",                 "Nuova versione disponibile") \
    X(InstalledVersion,  "Installed:",                            "Installata:") \
    X(Download,          "Download",                              "Scarica") \
    X(Later,             "Later",                                 "Più tardi") \
    X(SkipVersion,       "Skip this version",                     "Salta questa versione") \
    X(PortableMode,      "Portable mode: settings are saved in",  "Modalità portable: impostazioni salvate in") \
    X(SetIn,             "Set in point (I)",                      "Imposta punto in (I)") \
    X(SetOut,            "Set out point (O)",                     "Imposta punto out (O)") \
    X(ExportAlpha,       "Include alpha (mask / image alpha)",    "Includi alpha (maschera / alpha immagine)") \
    X(BatchMenu,         "Batch convert...",                      "Conversione batch...") \
    X(BatchTitle,        "Batch convert",                         "Conversione batch") \
    X(AddSequences,      "Add sequences...",                      "Aggiungi sequenze...") \
    X(AddFolder,         "Add folder...",                         "Aggiungi cartella...") \
    X(AddCurrent,        "Add current",                           "Aggiungi corrente") \
    X(IncludeSubfolders, "Include subfolders",                    "Includi sottocartelle") \
    X(RemoveUnchecked,   "Remove unchecked",                      "Rimuovi non selezionate") \
    X(ClearList,         "Clear list",                            "Svuota elenco") \
    X(BatchEmpty,        "Add sequences, a folder, or drop files and folders here.", "Aggiungi sequenze, una cartella, o trascina qui file e cartelle.") \
    X(Sequence,          "Sequence",                              "Sequenza") \
    X(Folder,            "Folder",                                "Cartella") \
    X(FramesHeader,      "Frames",                                "Frame") \
    X(Status,            "Status",                                "Stato") \
    X(Destination,       "Destination",                           "Destinazione") \
    X(NextToSequence,    "Next to each sequence",                 "Accanto a ogni sequenza") \
    X(ToFolder,          "Folder",                                "Cartella") \
    X(SkipExisting,      "Skip if the file already exists",       "Salta se il file esiste già") \
    X(InputColor,        "Input color space",                     "Spazio colore input") \
    X(InputAuto,         "Automatic per sequence",                "Automatico per sequenza") \
    X(InputCurrent,      "Current",                               "Attuale") \
    X(UseLayer,          "Use layer when present",                "Usa il layer se presente") \
    X(StartBatch,        "Convert",                               "Converti") \
    X(StatePending,      "waiting",                               "in attesa") \
    X(StateRunning,      "converting",                            "in conversione") \
    X(StateDone,         "done",                                  "completato") \
    X(StateFailed,       "failed",                                "non riuscito") \
    X(StateSkipped,      "skipped (exists)",                      "saltato (esiste)") \
    X(StateCancelled,    "cancelled",                             "annullato") \
    X(BatchFinished,     "Batch finished",                        "Batch completato") \
    X(ExportMovie,       "Export movie...",                       "Esporta filmato...") \
    X(ExportTitle,       "Export movie",                          "Esporta filmato") \
    X(Format,            "Format",                                "Formato") \
    X(Encoder,           "Encoder",                               "Encoder") \
    X(EncoderSoftware,   "Software (best quality)",               "Software (qualità migliore)") \
    X(EncoderNvenc,      "NVIDIA NVENC (fast)",                   "NVIDIA NVENC (veloce)") \
    X(Quality,           "Quality",                               "Qualità") \
    X(QualityHigh,       "High",                                  "Alta") \
    X(QualityMedium,     "Medium",                                "Media") \
    X(QualityLow,        "Low (small file)",                      "Bassa (file piccolo)") \
    X(QualityProRes,     "set by the ProRes profile",             "definita dal profilo ProRes") \
    X(Size,              "Size",                                  "Dimensione") \
    X(Range,             "Range",                                 "Intervallo") \
    X(AllFrames,         "All frames",                            "Tutti i frame") \
    X(ColorBaked,        "Color",                                 "Colore") \
    X(ColorAsViewed,     "baked in as viewed",                    "applicato come visualizzato") \
    X(ColorOff,          "no color management (OCIO off)",        "nessuna gestione colore (OCIO disattivato)") \
    X(OutputFile,        "File",                                  "File") \
    X(Browse,            "Browse...",                             "Sfoglia...") \
    X(FFmpegMissing,     "FFmpeg not found: install it (e.g. winget install ffmpeg) or locate ffmpeg.exe.", \
                                                                  "FFmpeg non trovato: installalo (es. winget install ffmpeg) o indica ffmpeg.exe.") \
    X(LocateFFmpeg,      "Locate ffmpeg.exe...",                  "Indica ffmpeg.exe...") \
    X(Export,            "Export",                                "Esporta") \
    X(Cancel,            "Cancel",                                "Annulla") \
    X(Exporting,         "Exporting",                             "Esportazione") \
    X(Exported,          "Exported",                              "Esportato") \
    X(ExportFailed,      "Export failed",                         "Esportazione non riuscita") \
    X(Remaining,         "remaining",                             "rimanenti") \
    X(ShowInFolder,      "Show in folder",                        "Mostra nella cartella") \
    X(Stack,             "Stack",                                 "Stack") \
    X(StackTitle,        "AOV stack",                             "Stack AOV") \
    X(StackIntro,        "Composite AOVs of this sequence or of other sequences (one per pass): add layers, then set their order and how they blend.", \
                                                                  "Componi gli AOV di questa sequenza o di altre sequenze (una per pass): aggiungi i layer, poi scegli ordine e fusione.") \
    X(StackHint,         "Drag layers to reorder them. Upper layers blend over lower ones in the scene-linear working space; the view is applied once, to the result. Sequences dropped on the window while this panel is open become layers.", \
                                                                  "Trascina i layer per riordinarli. I layer in alto si fondono su quelli sotto nello spazio di lavoro lineare; la vista si applica una volta sola, al risultato. Le sequenze trascinate sulla finestra con questo pannello aperto diventano layer.") \
    X(AddLayer,          "Add layer",                             "Aggiungi layer") \
    X(AddPassSequences,  "Sequences with one pass each...",       "Sequenze con un pass ciascuna...") \
    X(Blend,             "Blend",                                 "Fusione") \
    X(BlendNormal,       "Normal",                                "Normale") \
    X(BlendAdd,          "Add",                                   "Somma") \
    X(BlendSubtract,     "Subtract",                              "Sottrai") \
    X(BlendMultiply,     "Multiply",                              "Moltiplica") \
    X(BlendScreen,       "Screen",                                "Scolora") \
    X(ScreenHint,        "Screen expects values between 0 and 1: with HDR values above 1 the result is not correct.", \
                                                                  "Scolora presuppone valori tra 0 e 1: con valori HDR sopra 1 il risultato non è corretto.") \
    X(Opacity,           "Opacity",                               "Opacità") \
    X(Source,            "Source",                                "Origine") \
    X(Visible,           "Visible",                               "Visibile") \
    X(MoveUp,            "Move up",                               "Sposta su") \
    X(MoveDown,          "Move down",                             "Sposta giù") \
    X(RemoveLayer,       "Remove",                                "Rimuovi") \
    X(CloseStack,        "Close stack",                           "Chiudi stack") \
    X(FramesMissing,     "frames missing",                        "frame mancanti") \
    X(NotASequence,      "Not an image sequence:",                "Non è una sequenza di immagini:") \
    X(StackNoCrypto,     "Not available with the AOV stack",      "Non disponibile con lo stack AOV") \
    X(Resolution,        "Playback resolution: lower uses less memory and reaches the GPU faster. Export always reads full resolution.", \
                                                                  "Risoluzione di riproduzione: più bassa usa meno memoria e arriva prima alla GPU. L'export legge sempre a risoluzione piena.") \
    X(ResFull,           "full",                                  "piena") \
    X(ResHalf,           "half",                                  "metà") \
    X(ResQuarter,        "quarter",                               "un quarto") \
    X(AgxTooltip,        "AgX view transform (Blender formulation), works with any config. SDR: sRGB, Rec.1886 or Display P3 from the selected display.", \
                                                                  "Vista AgX (formulazione Blender), funziona con qualsiasi config. SDR: sRGB, Rec.1886 o Display P3 in base al display scelto.") \
    X(CopyFrame,         "Copy frame to clipboard",               "Copia frame negli appunti") \
    X(SaveFrame,         "Save frame as...",                      "Salva frame con nome...") \
    X(FrameCopied,       "Frame copied to the clipboard",         "Frame copiato negli appunti") \
    X(FrameSaved,        "Frame saved",                           "Frame salvato") \
    X(FrameGrabFailed,   "Cannot capture the frame",              "Impossibile catturare il frame") \
    X(FrameGrabHint,     "Full resolution, with the color, LUT, exposure, channel and mask shown in the viewer.", \
                                                                  "Risoluzione piena, con colore, LUT, esposizione, canale e maschera visibili nel viewer.") \
    X(RevealFrame,       "Show frame in Explorer",                "Mostra frame in Esplora risorse") \
    X(Lut,               "LUT",                                   "LUT") \
    X(LoadLut,           "Load LUT...",                           "Carica LUT...") \
    X(RemoveLut,         "Remove LUT",                            "Rimuovi LUT") \
    X(RecentLuts,        "Recent LUTs",                           "LUT recenti") \
    X(NoLut,             "No LUT loaded. A LUT applies to playback, frame captures, export and batch conversion.", \
                                                                  "Nessuna LUT caricata. La LUT si applica a riproduzione, catture dei frame, export e conversione batch.") \
    X(LutError,          "Cannot read the LUT",                   "Impossibile leggere la LUT") \
    X(LutPosition,       "Apply",                                 "Applica") \
    X(LutDisplay,        "After the view (display)",              "Dopo la vista (display)") \
    X(LutGrading,        "Before the view (grading space)",       "Prima della vista (spazio di grading)") \
    X(LutDisplayHint,    "On the display output: for creative LUTs made for Rec.709 / sRGB.", \
                                                                  "Sull'uscita del display: per LUT creative fatte per Rec.709 / sRGB.") \
    X(LutGradingHint,    "In the config's grading space (color_timing role, ACEScct in ACES configs), before the view transform.", \
                                                                  "Nello spazio di grading della config (ruolo color_timing, ACEScct nelle config ACES), prima della vista.") \
    X(LutNoGrading,      "This config has no color_timing role.", "Questa config non ha il ruolo color_timing.") \
    X(LutRawHint,        "Color management is off: the LUT is applied to the file values.", \
                                                                  "La gestione colore è disattivata: la LUT si applica ai valori del file.") \
    X(Alpha,             "Alpha",                                 "Alpha") \
    X(AlphaStraight,     "Straight",                              "Straight") \
    X(AlphaPremult,      "Premultiplied",                         "Premoltiplicato") \
    X(AlphaHint,         "How the color of this sequence is stored with its alpha. Renders are usually premultiplied (in Cinema 4D, straight only with \"Straight Alpha\" on). Straight images are shown and exported over black.", \
                                                                  "Come è salvato il colore di questa sequenza rispetto all'alpha. I render di solito sono premoltiplicati (in Cinema 4D straight solo con \"Straight Alpha\" attivo). Le immagini straight sono mostrate ed esportate su nero.") \
    X(ExportAlphaKind,   "Alpha color",                           "Colore alpha") \
    X(ExportAlphaHint,   "Straight: what Premiere Pro, Final Cut and most editors expect. Premultiplied: color multiplied by alpha (over black).", \
                                                                  "Straight: quello che si aspettano Premiere Pro, Final Cut e la maggior parte degli editor. Premoltiplicato: colore moltiplicato per l'alpha (su nero).") \
    X(AlphaDetected,     "automatic: premultiplied unless the file declares straight alpha (TIFF)", "automatico: premoltiplicato, salvo file che dichiarano alpha straight (TIFF)") \
    X(ReplaceTitle,      "Open another sequence?",                "Aprire un'altra sequenza?") \
    X(ReplaceText,       "The open sequence will be closed.",     "La sequenza aperta verrà chiusa.") \
    X(ReplaceLoses,      "This work will be lost:",               "Questo lavoro andrà perso:") \
    X(ReplaceStack,      "AOV stack",                             "Stack AOV") \
    X(ReplaceInOut,      "In/Out points",                         "Punti In/Out") \
    X(ReplaceCrypto,     "Cryptomatte selection",                 "Selezione Cryptomatte") \
    X(ReplaceMatte,      "External Cryptomatte sequence",         "Sequenza Cryptomatte esterna") \
    X(ReplaceAlpha,      "Alpha interpretation",                  "Interpretazione alpha") \
    X(DontAskAgain,      "Don't ask again (can be changed in Settings)", "Non chiedere più (modificabile in Impostazioni)") \
    X(ConfirmReplace,    "Ask before replacing the open sequence", "Chiedi prima di sostituire la sequenza aperta") \
    X(Confirmations,     "Confirmations",                         "Conferme") \
    X(OpenAnyway,        "Open",                                  "Apri") \
    X(ReplaceCompare,   "A/B compare", "Confronto A/B") \
    X(LiveRefresh,      "Update the open sequence while it renders", "Aggiorna la sequenza aperta mentre viene renderizzata") \
    X(LiveRefreshHint,  "New and re-rendered frames appear by themselves; frames that could not be read are read again.", "I frame nuovi e quelli renderizzati di nuovo compaiono da soli; i frame illeggibili vengono riletti.") \
    X(FramesAdded,      "new frames", "nuovi frame") \
    X(FramesUpdated,    "frames updated", "frame aggiornati") \
    X(Opening,          "Opening (waiting for the cloud or network drive)", "Apertura (in attesa del disco cloud o di rete)") \
    X(Version,          "Version", "Versione") \
    X(VersionHint,      "Versions of this render next to it (Alt+Up / Alt+Down). Frame, In/Out, color, stack and compare are kept.", "Versioni di questo render accanto a esso (Alt+Su / Alt+Giù). Frame, In/Out, colore, stack e confronto restano.") \
    X(NoNewerVersion,   "No newer version", "Nessuna versione più recente") \
    X(NoOlderVersion,   "No older version", "Nessuna versione precedente") \
    X(NoVersions,       "No other versions found next to this sequence.", "Nessun'altra versione trovata accanto a questa sequenza.") \
    X(CompareTitle,     "Compare A/B", "Confronto A/B") \
    X(CompareWith,      "Compare with sequence...", "Confronta con una sequenza...") \
    X(CompareVersion,   "Compare with version", "Confronta con la versione") \
    X(CompareChange,    "Change B...", "Cambia B...") \
    X(CompareRemove,    "Stop comparing", "Termina confronto") \
    X(CompareWipe,      "Wipe", "Tendina") \
    X(CompareSide,      "Side by side", "Affiancate") \
    X(CompareDiff,      "Difference", "Differenza") \
    X(CompareToggle,    "Toggle A / B", "Alterna A / B") \
    X(CompareSwap,      "Swap A and B", "Scambia A e B") \
    X(CompareGain,      "Gain", "Guadagno") \
    X(CompareHint,      "B frames are matched by frame number. W changes the mode, X swaps A and B; drag the line to move the wipe. Captures and exports use A.", "I frame di B sono abbinati per numero. W cambia modalità, X scambia A e B; trascina la linea per spostare la tendina. Catture ed export usano A.") \
    X(CompareDiffHint,  "Absolute difference of the file values, amplified by the gain: black = identical.", "Differenza assoluta dei valori del file, amplificata dal guadagno: nero = identico.") \
    X(Comparing,        "Comparing with", "Confronto con") \
    X(QcTitle,          "Quality check: pixels, scopes, guides, frame report", "Controllo qualità: pixel, scope, guide, report dei frame") \
    X(Pixels,           "Pixels", "Pixel") \
    X(CheckOff,         "Normal", "Normale") \
    X(CheckBad,         "NaN, Inf and negative values", "Valori NaN, Inf e negativi") \
    X(CheckFalse,       "False color (display exposure)", "Falsi colori (esposizione a display)") \
    X(CheckZebra,       "Zebra (clipped whites, crushed blacks)", "Zebra (bianchi bruciati, neri chiusi)") \
    X(CheckHint,        "Viewer only: never in captures or exports.", "Solo nel viewer: mai nelle catture o negli export.") \
    X(BadNone,          "No NaN, Inf or negative values", "Nessun valore NaN, Inf o negativo") \
    X(BadNeg,           "negative", "negativi") \
    X(Scopes,           "Scopes", "Scope") \
    X(Histogram,        "Histogram", "Istogramma") \
    X(Waveform,         "Waveform", "Forma d'onda") \
    X(Vectorscope,      "Vectorscope", "Vettorscopio") \
    X(ScopesHint,       "Display values of the frame as viewed (color, LUT, exposure, stack).", "Valori di display del frame come visualizzato (colore, LUT, esposizione, stack).") \
    X(Guides,           "Guides", "Guide") \
    X(GuideAspect,      "Aspect mask", "Maschera formato") \
    X(GuideNone,        "None", "Nessuna") \
    X(GuideSafe,        "Safe areas (action 93%, title 90%)", "Aree di sicurezza (azione 93%, titoli 90%)") \
    X(GuideCenter,      "Center cross", "Croce centrale") \
    X(GuideThirds,      "Rule of thirds", "Regola dei terzi") \
    X(FrameReport,      "Frame report...", "Report dei frame...") \
    X(Metadata,         "Metadata", "Metadati") \
    X(MetaHint,         "Header of the current frame's file.", "Intestazione del file del frame corrente.") \
    X(CopyAll,          "Copy all", "Copia tutto") \
    X(CopiedText,       "Copied to the clipboard", "Copiato negli appunti") \
    X(ReportTitle,      "Frame report", "Report dei frame") \
    X(ReportMissing,    "Missing frames", "Frame mancanti") \
    X(ReportNoMissing,  "No missing frames", "Nessun frame mancante") \
    X(ReportSmall,      "Suspicious files (empty or much smaller than the others)", "File sospetti (vuoti o molto più piccoli degli altri)") \
    X(ReportErrors,     "Frames that cannot be read", "Frame illeggibili") \
    X(ReportCheckAll,   "Read every frame", "Leggi tutti i frame") \
    X(ReportChecking,   "Reading frames", "Lettura dei frame") \
    X(ReportCheckHint,  "Decodes every frame in the background to find damaged files. Otherwise only the frames already decoded are known.", "Decodifica tutti i frame in background per trovare i file danneggiati. Altrimenti si conoscono solo i frame già decodificati.") \
    X(ReportAllOk,      "Every frame can be read", "Tutti i frame sono leggibili") \
    X(ReportNoErrors,   "No errors in the decoded frames", "Nessun errore nei frame decodificati") \
    X(CopyReport,       "Copy report", "Copia report") \
    X(Expected,         "expected", "attesi") \
    X(EmptyFile,        "empty file", "file vuoto") \
    X(SmallFile,        "much smaller than usual", "molto più piccolo del solito") \
    X(GapBefore,        "missing before this frame", "mancanti prima di questo frame") \
    X(Framing,          "Framing", "Inquadratura") \
    X(FullFrame,        "Full frame", "Fotogramma intero") \
    X(AspectCrop,       "Crop", "Ritaglia") \
    X(AspectBars,       "Black bars", "Bande nere") \
    X(BurnIn,           "Burn-in", "Sovrimpressione") \
    X(BurnInOn,         "Burn text into the frames", "Imprimi testo nei frame") \
    X(BurnName,         "Shot", "Shot") \
    X(BurnFrame,        "Frame", "Frame") \
    X(BurnTimecode,     "Timecode", "Timecode") \
    X(BurnDate,         "Date", "Data") \
    X(BurnText,         "Custom text", "Testo libero") \
    X(Filters,          "Filters", "Filtri") \
    X(Denoise,          "Denoise", "Riduzione rumore") \
    X(DenoiseHint,      "Removes the render noise of the viewed sequence. Each frame is denoised once, then plays from the cache; exports use the denoised frames.", "Rimuove il rumore di render della sequenza visualizzata. Ogni frame viene ripulito una volta e poi riprodotto dalla cache; gli export usano i frame ripuliti.") \
    X(DenoiseEngine,    "Engine", "Motore") \
    X(EngineOidn,       "Open Image Denoise (Intel) \xC2\xB7 CPU or GPU", "Open Image Denoise (Intel) \xC2\xB7 CPU o GPU") \
    X(EngineOptix,      "OptiX (NVIDIA) \xC2\xB7 GPU", "OptiX (NVIDIA) \xC2\xB7 GPU") \
    X(DenoiseDevice,    "Device", "Dispositivo") \
    X(DeviceAuto,       "Automatic (fastest)", "Automatico (il più veloce)") \
    X(DeviceCpu,        "CPU", "CPU") \
    X(DeviceGpu,        "GPU", "GPU") \
    X(DnQualityHigh,    "High (final frames)", "Alta (frame finali)") \
    X(DnQualityBalanced, "Balanced", "Bilanciata") \
    X(DnQualityFast,    "Fast (preview)", "Veloce (anteprima)") \
    X(DenoiseGuides,    "Guides (EXR layers)", "Guide (layer EXR)") \
    X(GuideAlbedo,      "Albedo", "Albedo") \
    X(GuideNormal,      "Normal", "Normali") \
    X(GuideAuto,        "Automatic", "Automatico") \
    X(GuideOff,         "None", "Nessuna") \
    X(GuidesHint,       "Albedo and normal passes of the same EXR (e.g. Denoising Albedo / Denoising Normal) keep textures and edges sharp. A normal guide needs an albedo guide.", "I pass albedo e normali dello stesso EXR (es. Denoising Albedo / Denoising Normal) mantengono nitidi texture e bordi. La guida normali richiede quella albedo.") \
    X(GuidesNoLayers,   "Only multilayer EXR files have guide layers.", "Solo gli EXR multilayer hanno layer guida.") \
    X(OidnNotInstalled, "Open Image Denoise is not installed yet: the first use needs a one-time download.", "Open Image Denoise non è ancora installato: il primo utilizzo richiede un download (una sola volta).") \
    X(OidnDownloadInfo, "Downloads Intel Open Image Denoise %s (%d MB) from github.com/RenderKit/oidn, checks it and keeps the libraries (%d MB) in:", "Scarica Intel Open Image Denoise %s (%d MB) da github.com/RenderKit/oidn, lo verifica e salva le librerie (%d MB) in:") \
    X(OidnDownloadInfo2, "They are loaded only while the denoiser is in use: opening the program stays as fast as before. License: Apache 2.0.", "Vengono caricate solo mentre il denoiser è in uso: l'apertura del programma resta veloce come prima. Licenza: Apache 2.0.") \
    X(DownloadRequired, "Download required", "Download necessario") \
    X(DownloadAndEnable, "Download and enable", "Scarica e attiva") \
    X(DownloadOidn,     "Download Open Image Denoise...", "Scarica Open Image Denoise...") \
    X(Downloading,      "Downloading", "Download in corso") \
    X(Verifying,        "Verifying the download...", "Verifica del download...") \
    X(Extracting,       "Extracting...", "Estrazione...") \
    X(OidnInstalled,    "Open Image Denoise installed", "Open Image Denoise installato") \
    X(DownloadFailed,   "Download failed", "Download non riuscito") \
    X(Retry,            "Retry", "Riprova") \
    X(InstalledIn,      "Installed in", "Installato in") \
    X(RemoveLibraries,  "Remove", "Rimuovi") \
    X(RemoveLibrariesHint, "Deletes the downloaded libraries. They are downloaded again on the next use.", "Elimina le librerie scaricate. Verranno scaricate di nuovo al prossimo utilizzo.") \
    X(OptixInfo,        "Part of the NVIDIA driver: nothing to download. Needs an NVIDIA GPU with driver R535 or later.", "Fa parte del driver NVIDIA: niente da scaricare. Richiede una GPU NVIDIA con driver R535 o successivo.") \
    X(OptixNoDriver,    "No NVIDIA driver found on this computer.", "Nessun driver NVIDIA trovato su questo computer.") \
    X(OptixNotBuilt,    "This build does not include OptiX.", "Questa build non include OptiX.") \
    X(MsPerFrame,       "ms per frame", "ms per frame") \
    X(DenoiseBusy,      "denoising...", "denoise in corso...") \
    X(DenoiseNoStack,   "Not applied to the AOV stack: it works on the single view.", "Non si applica allo stack AOV: lavora sulla vista singola.") \
    X(DenoiseFlicker,   "Frames are denoised one at a time: slight flicker between frames is possible; guides reduce it.", "I frame vengono ripuliti uno alla volta: è possibile un leggero sfarfallio tra i frame; le guide lo riducono.") \
    X(DenoiseStackHint, "In the AOV stack the denoise is turned on per layer (Stack panel); the engine and the guides set here apply to every layer.", "Nello stack AOV il denoise si attiva per singolo layer (pannello Stack); motore e guide impostati qui valgono per tutti i layer.") \
    X(DenoiseLayerHint, "Engine and guides: Filters panel", "Motore e guide: pannello Filtri") \
    X(OptixTemporal,    "Temporal (no flicker between frames)", "Temporale (niente sfarfallio tra i frame)") \
    X(OptixTemporalHint, "Frames are denoised in order, each one together with the previous denoised frame. A jump in the timeline starts a new chain.", "I frame vengono ripuliti in ordine, ognuno insieme al frame precedente già ripulito. Un salto nella timeline fa ripartire la catena.") \
    X(GuideMotion,      "Motion", "Movimento") \
    X(FlowInvert,       "Invert", "Inverti") \
    X(FlowFlipY,        "Flip Y", "Inverti Y") \
    X(GuidesTemporalHint, "The temporal model uses no normal guide.", "Il modello temporale non usa la guida normali.") \
    X(MotionAov,        "Motion vector AOV", "AOV motion vector") \
    X(MotionEstimate,   "Estimated from the frames", "Stimato dai frame") \
    X(MotionAovHint,    "Lets the previous frame follow moving objects (e.g. the Cycles Vector pass, in this EXR or in a sequence of its own). Without it the motion is estimated by the Optical Flow unit of the GPU (GeForce RTX 20 / GTX 16 or later). If objects trail more with the AOV, try Invert or Flip Y.", "Fa seguire al frame precedente gli oggetti in movimento (es. il pass Vector di Cycles, in questo EXR o in una sequenza a parte). Senza, il movimento viene stimato dall'unità Optical Flow della GPU (GeForce RTX 20 / GTX 16 o successive). Se con l'AOV le scie aumentano, prova Inverti o Inverti Y.") \
    X(LoadMotionAov,    "Load motion vector AOV sequence...", "Carica sequenza AOV motion vector...") \
    X(MotionAovLoaded,  "Motion vector AOV loaded", "AOV motion vector caricata") \
    X(RemoveMotionAov,  "Remove", "Rimuovi") \
    X(MotionAovMissing, "frames without motion vectors", "frame senza motion vector") \
    X(NotMotionAov,     "Not a motion vector AOV (EXR with 2 or more channels):", "Non è una AOV motion vector (EXR con almeno 2 canali):") \
    X(AntiGhost,        "Reduce trails", "Riduci le scie") \
    X(AntiGhostHint,    "Where the previous frame does not match this one (uncovered areas, missing or wrong motion) the result stays within the colors of this frame: no trails.", "Dove il frame precedente non corrisponde a questo (zone scoperte, movimento assente o sbagliato) il risultato resta entro i colori di questo frame: niente scie.") \
    X(MotionByAov,      "motion vector AOV", "AOV motion vector") \
    X(MotionByEstimate, "estimated (NVIDIA Optical Flow)", "stimato (NVIDIA Optical Flow)") \
    X(MotionByNone,     "none: image assumed still", "nessuno: immagine considerata ferma") \
    X(DenoiseStrength,  "Strength", "Intensità") \
    X(DenoiseStrengthHint, "Mix with the original frame: below 100% some grain and fine detail come back.", "Miscela con il frame originale: sotto il 100% tornano un po' di grana e di dettaglio fine.") \
    X(ReplaceMotionAov, "Motion vector AOV sequence", "Sequenza AOV motion vector") \
    X(BatchDenoise,     "Denoise every sequence", "Ripulisci ogni sequenza") \
    X(BatchDenoiseHint, "With the engine and guides of the Filters panel.", "Con motore e guide del pannello Filtri.") \
    X(Bloom,            "Layerbase Bloom&Glare", "Layerbase Bloom&Glare") \
    X(BloomHint,        "Bloom and star glare from the bright parts of the image, in scene-linear light. While a slider moves the current frame updates at once (at reduced size); on release every frame is processed at full resolution, then plays from the cache. Exports include it. Ctrl+click a slider to type a value beyond its range.", "Bloom e glare a stella dalle parti luminose dell'immagine, in luce lineare di scena. Mentre muovi un cursore il frame corrente si aggiorna subito (a dimensione ridotta); al rilascio ogni frame viene elaborato a piena risoluzione e poi riprodotto dalla cache. Gli export lo includono. Ctrl+clic su un cursore per scrivere un valore oltre il suo intervallo.") \
    X(BloomIntensityHint, "How much of the light above the threshold is spread back onto the image.", "Quanta della luce sopra la soglia viene diffusa di nuovo sull'immagine.") \
    X(BloomSoftKneeHint, "Fades the threshold in: 0 = hard cut, 1 = a soft start as wide as the threshold.", "Ammorbidisce la soglia: 0 = taglio netto, 1 = ingresso graduale ampio quanto la soglia.") \
    X(BloomSizeHint,    "Spread of glow and rays, relative to the long side of the image: the look does not change with the resolution.", "Estensione di alone e raggi, relativa al lato lungo dell'immagine: l'aspetto non cambia con la risoluzione.") \
    X(BloomCoreHint,    "Tight glow right around the highlights.", "Alone stretto attorno alle alte luci.") \
    X(BloomHaloHint,    "Wide, soft glow.", "Alone ampio e morbido.") \
    X(BloomGlareHint,   "A star of diffraction rays, as from the aperture blades of a lens.", "Una stella di raggi di diffrazione, come quelli delle lamelle del diaframma di un obiettivo.") \
    X(BloomGlareOwn,    "Own threshold", "Soglia propria") \
    X(BloomGlareOwnHint, "Rays only from the strongest sources, while everything above the bloom threshold still glows: diffraction spikes show on very bright points. Costs a second convolution.", "Raggi solo dalle sorgenti più forti, mentre tutto ciò che supera la soglia del bloom continua ad avere l'alone: le stelle di diffrazione si vedono sui punti molto luminosi. Richiede una seconda convoluzione.") \
    X(BloomSharpnessHint, "Higher values make thinner rays.", "Valori più alti rendono i raggi più sottili.") \
    X(BloomTaperHint,   "Positive: the rays narrow outward. Negative: they widen.", "Positivo: i raggi si assottigliano verso l'esterno. Negativo: si allargano.") \
    X(BloomShort,       "Bloom&Glare", "Bloom&Glare") \
    X(BloomStackHint,   "In the stack each layer has its own Bloom&Glare switch, in the Layers panel; the settings here are shared. The live preview of the sliders works on a single sequence.", "Nello stack ogni layer ha il suo interruttore Bloom&Glare, nel pannello Layer; le impostazioni qui sono condivise. L'anteprima dal vivo dei cursori funziona su una sequenza singola.") \
    X(BloomMask,        "Mask", "Maschera") \
    X(BloomMaskHint,    "Limits where the light makes bloom and / or rays: white lets it through, black stops it. It scales the light before the threshold. A frame without its mask lets nothing through where the mask applies.", "Limita dove la luce produce bloom e / o raggi: il bianco la lascia passare, il nero la ferma. Scala la luce prima della soglia. Un frame senza la sua maschera non lascia passare nulla dove la maschera si applica.") \
    X(BloomMaskSource,  "Source", "Sorgente") \
    X(BloomMaskNone,    "None", "Nessuna") \
    X(BloomMaskLayer,   "Layer", "Layer") \
    X(BloomMaskSequence, "Sequence", "Sequenza") \
    X(BloomMaskCrypto,  "Cryptomatte selection", "Selezione Cryptomatte") \
    X(BloomMaskPickLayer, "Choose a layer", "Scegli un layer") \
    X(BloomMaskLoad,    "Load mask sequence...", "Carica sequenza maschera...") \
    X(BloomMaskLoaded,  "Mask sequence loaded", "Sequenza maschera caricata") \
    X(BloomMaskRemove,  "Remove", "Rimuovi") \
    X(BloomMaskMissing, "frames without a mask", "frame senza maschera") \
    X(BloomMaskNoCrypto, "Select objects in the Cryptomatte panel: until then nothing passes.", "Seleziona gli oggetti nel pannello Cryptomatte: fino ad allora non passa nulla.") \
    X(BloomMaskChannel, "Channel", "Canale") \
    X(BloomChLuminance, "Luminance", "Luminanza") \
    X(BloomChAlpha,     "Alpha", "Alfa") \
    X(BloomChRed,       "Red", "Rosso") \
    X(BloomChGreen,     "Green", "Verde") \
    X(BloomChBlue,      "Blue", "Blu") \
    X(BloomMaskInvert,  "Invert", "Inverti") \
    X(BloomMaskTarget,  "Limits", "Limita") \
    X(BloomTargetBoth,  "Bloom and glare", "Bloom e glare") \
    X(BloomTargetBloom, "Bloom only", "Solo bloom") \
    X(BloomTargetGlare, "Glare only", "Solo glare") \
    X(BloomMaskTargetHint, "Limiting only one of the two costs a second convolution.", "Limitarne solo uno dei due richiede una seconda convoluzione.") \
    X(ReplaceBloomMask, "Bloom mask sequence", "Sequenza maschera del bloom") \
    X(LicTitle,         "License", "Licenza") \
    X(LicHint,          "A license covers up to 3 computers: release one here to move it to another. The license is checked offline; the plugin renews it by itself every few months, and keeps working for 30 days without a connection after that.", "Una licenza vale per un massimo di 3 computer: da qui puoi liberarne uno per spostarla su un altro. La licenza è verificata offline; il plugin la rinnova da solo ogni qualche mese e, dopo, continua a funzionare per 30 giorni senza connessione.") \
    X(LicMachine,       "Computer ID (for support):", "ID del computer (per l'assistenza):") \
    X(LicDemo,          "Demo: the frames carry a watermark and exports are disabled.", "Demo: i frame hanno un watermark e gli export sono disattivati.") \
    X(LicExpired,       "The license has not been renewed for a long time: connect to the internet and activate it again.", "La licenza non viene rinnovata da molto tempo: collegati a internet e attivala di nuovo.") \
    X(LicLicensedTo,    "Licensed to %s", "Licenza di %s") \
    X(LicGrace,         "Offline: the license renews itself once the network is back.", "Offline: la licenza si rinnova da sola quando torna la rete.") \
    X(LicKey,           "Key", "Chiave") \
    X(LicActivate,      "Activate", "Attiva") \
    X(LicWorking,       "Please wait...", "Attendere...") \
    X(LicBuy,           "Buy a license...", "Acquista una licenza...") \
    X(LicDeactivate,    "Release this computer", "Libera questo computer") \
    X(LicDeactivateHint, "Frees this computer's seat, so the license can be activated on another one. Here the plugin goes back to demo mode.", "Libera il posto di questo computer, così la licenza può essere attivata su un altro. Qui il plugin torna in modalità demo.") \
    X(LicOk,            "Done.", "Fatto.") \
    X(LicActivated,     "License activated. Thank you!", "Licenza attivata. Grazie!") \
    X(LicReleased,      "This computer's seat was released: the license can now be activated on another computer.", "Il posto di questo computer è stato liberato: ora la licenza può essere attivata su un altro computer.") \
    X(LicEmptyKey,      "Enter the license key from your Gumroad receipt.", "Inserisci la chiave di licenza della ricevuta Gumroad.") \
    X(LicInvalidKey,    "This license key was not recognised: check it against your Gumroad receipt.", "Chiave di licenza non riconosciuta: controllala sulla ricevuta Gumroad.") \
    X(LicRefunded,      "This purchase was refunded: the license is no longer valid.", "L'acquisto è stato rimborsato: la licenza non è più valida.") \
    X(LicSeatLimit,     "This license is already active on the maximum number of computers. Release it on a computer you no longer use.", "Questa licenza è già attiva sul numero massimo di computer. Liberala su un computer che non usi più.") \
    X(LicSubscriptionEnded, "The subscription for this license has ended.", "L'abbonamento di questa licenza è terminato.") \
    X(LicPaymentFailed, "The last payment for this license did not go through.", "L'ultimo pagamento di questa licenza non è andato a buon fine.") \
    X(LicStoreUnavailable, "The store could not be reached to check the key: try again in a few minutes.", "Il negozio non è raggiungibile per verificare la chiave: riprova tra qualche minuto.") \
    X(LicNetwork,       "The activation server could not be reached: check the internet connection and try again.", "Il server di attivazione non è raggiungibile: controlla la connessione a internet e riprova.") \
    X(LicRejected,      "The license was rejected by this version of the plugin.", "La licenza è stata rifiutata da questa versione del plugin.") \
    X(LicDisk,          "The license could not be saved on this computer.", "Non è stato possibile salvare la licenza su questo computer.") \
    X(LicNoLicense,     "There is no license on this computer to release.", "Su questo computer non c'è nessuna licenza da liberare.") \
    X(LicOther,         "Activation failed", "Attivazione non riuscita") \
    X(LicExportBlocked, "Layerbase Bloom&Glare is in demo mode: activate a license (Filters, Bloom tab) or switch the filter off to export.", "Layerbase Bloom&Glare è in modalità demo: attiva una licenza (Filtri, scheda Bloom) oppure spegni il filtro per esportare.") \
    X(BloomNotInstalled, "The Layerbase Bloom&Glare plugin is not installed.", "Il plugin Layerbase Bloom&Glare non è installato.") \
    X(BloomGet,         "Get Layerbase Bloom&Glare...", "Ottieni Layerbase Bloom&Glare...") \
    X(BloomIntensity,   "Intensity", "Intensità") \
    X(BloomThreshold,   "Threshold", "Soglia") \
    X(BloomThresholdHint, "Brightness (scene-linear) where the bloom starts. Values above 1 are the highlights of an HDR render.", "Luminosità (lineare di scena) da cui parte il bloom. I valori sopra 1 sono le alte luci di un render HDR.") \
    X(BloomSoftKnee,    "Soft knee", "Morbidezza") \
    X(BloomSize,        "Size", "Dimensione") \
    X(BloomCore,        "Core", "Nucleo") \
    X(BloomHalo,        "Halo", "Alone") \
    X(BloomGlare,       "Glare (star)", "Glare (stella)") \
    X(BloomRays,        "Rays", "Raggi") \
    X(BloomGlareStrength, "Strength", "Forza") \
    X(BloomSharpness,   "Sharpness", "Nitidezza") \
    X(BloomTaper,       "Taper", "Rastremazione") \
    X(BloomRotation,    "Rotation", "Rotazione") \
    X(BloomGrid,        "Grid", "Griglia") \
    X(BloomGridHint,    "Resolution of the convolution: 2048 keeps the rays sharp on 4K frames; 4096 needs much more GPU memory.", "Risoluzione della convoluzione: 2048 mantiene netti i raggi sui frame 4K; 4096 richiede molta più memoria GPU.") \
    X(BloomPadding,     "Edge margin", "Margine bordi") \
    X(BloomPaddingHint, "Room around the image for the light: without it, light leaving one edge comes back on the opposite one.", "Spazio intorno all'immagine per la luce: senza, la luce che esce da un bordo rientra da quello opposto.") \
    X(BloomOutput,      "Output", "Uscita") \
    X(BloomOutputImage, "Image + bloom", "Immagine + bloom") \
    X(BloomOutputOnly,  "Bloom only", "Solo bloom") \
    X(DiskCache,          "Disk cache", "Cache su disco") \
    X(DiskCacheHint,      "Keeps proxies, PNG / TIFF frames and the results of denoise, Bloom&Glare and defirefly on disk, so sequences and projects already viewed open faster. The grade is never stored.", "Conserva su disco i proxy, i frame PNG / TIFF e i risultati di denoise, Bloom&Glare e defirefly, così sequenze e progetti già visti si riaprono più in fretta. Il grade non viene mai salvato.") \
    X(DiskCacheLimit,     "up to %d GB", "fino a %d GB") \
    X(DiskCacheLimitHint, "Space the cache may use. When it is full the entries used least recently are deleted. 0 = off.", "Spazio che la cache può occupare. Quando è piena vengono eliminate le voci usate meno di recente. 0 = spenta.") \
    X(DiskCacheChoose,    "Choose folder...", "Scegli cartella...") \
    X(DiskCacheDefault,   "Default folder", "Cartella predefinita") \
    X(DiskCacheMeasure,   "Show size", "Mostra dimensione") \
    X(DiskCacheClear,     "Clear cache", "Svuota cache") \
    X(DiskCacheMeasuring, "Measuring...", "Misurazione in corso...") \
    X(DiskCacheUsage,     "%.2f GB in %llu files", "%.2f GB in %llu file") \
    X(DiskCacheStats,     "This session: %llu found, %llu missing, %.0f MB read, %.0f MB written", "In questa sessione: %llu trovate, %llu mancanti, %.0f MB letti, %.0f MB scritti") \
    X(DiskCacheUnwritable, "The cache folder cannot be written: the cache stays off until the folder or the settings change.", "Impossibile scrivere nella cartella della cache: la cache resta spenta finché non cambi la cartella o le impostazioni.") \
    X(ThumbMenu,        "Timeline thumbnails", "Miniature sulla timeline") \
    X(ThumbHover,       "Preview under the cursor", "Anteprima sotto il cursore") \
    X(ThumbStrip,       "Filmstrip above the timeline", "Striscia di miniature sopra la timeline") \
    X(ThumbHint,        "Thumbnails show the source image through the current input and display/view transform, without grade, filters, masks or the AOV stack (the default view of the opened sequence). They are made in the background for the visible frames only, never during export, and during playback only from cached frames.", "Le miniature mostrano l'immagine sorgente con l'input e la vista correnti, senza grade, filtri, maschere né stack AOV (la vista predefinita della sequenza aperta). Si creano in background solo per i fotogrammi visibili, mai durante l'export, e durante la riproduzione solo dai fotogrammi in cache.") \
    X(ThumbMissingFrame, "Missing frame", "Fotogramma mancante") \
    X(ThumbUnreadable,  "Unreadable frame", "Fotogramma illeggibile") \
    X(ShotsMenu,        "Shots...", "Stacchi...") \
    X(ShotsTitle,       "Shot boundaries", "Stacchi tra i shot") \
    X(ShotsHint,        "Finds where the picture changes from one shot to the next, for navigation and for temporal filters. It only runs when you press Analyse, in the background, and never changes the sequence, the In/Out range or the playback.", "Trova dove l'immagine passa da uno shot al successivo, per spostarsi sulla timeline e per i filtri temporali. Parte solo quando premi Analizza, in background, e non cambia mai la sequenza, l'intervallo In/Out né la riproduzione.") \
    X(ShotsRange,       "Range", "Intervallo") \
    X(ShotsRangeAll,    "Whole sequence", "Intera sequenza") \
    X(ShotsRangeInOut,  "In to Out", "Da In a Out") \
    X(ShotsSensitivity, "Sensitivity", "Sensibilità") \
    X(ShotsSensitivityHint, "Higher finds more candidates, including doubtful ones; lower keeps only the clear cuts. Flashes, fades, light changes and fast camera moves are not taken for cuts.", "Più alta trova più candidati, anche dubbi; più bassa tiene solo i tagli netti. Flash, dissolvenze, cambi di luce e movimenti veloci di camera non vengono scambiati per tagli.") \
    X(ShotsAnalyse,     "Analyse", "Analizza") \
    X(ShotsAnalysing,   "Analysing", "Analisi in corso") \
    X(ShotsAnalyseHint, "Reads the frames of the range once, in the background, at low priority. Frames already in the cache are reused. The signatures are kept, so changing the sensitivity and analysing again does not read the files again.", "Legge una volta i frame dell'intervallo, in background e a bassa priorità. I frame già in cache vengono riusati. Le firme restano in memoria: cambiando la sensibilità e rianalizzando i file non vengono riletti.") \
    X(ShotsCancelled,   "Analysis cancelled", "Analisi annullata") \
    X(ShotsFound,       "candidates", "candidati") \
    X(ShotsEmpty,       "No boundaries yet. Analyse the sequence, or add one at the current frame.", "Ancora nessuno stacco. Analizza la sequenza oppure aggiungine uno sul frame corrente.") \
    X(ShotsKindCut,     "Cut", "Taglio") \
    X(ShotsKindGradual, "Fade / dissolve", "Dissolvenza") \
    X(ShotsKindGap,     "Numbering gap", "Salto di numerazione") \
    X(ShotsProposed,    "Proposed", "Proposto") \
    X(ShotsConfirmed,   "Confirmed", "Confermato") \
    X(ShotsRejected,    "Rejected", "Rifiutato") \
    X(ShotsAuto,        "Auto", "Auto") \
    X(ShotsManual,      "Manual", "Manuale") \
    X(ShotsConfirm,     "Confirm", "Conferma") \
    X(ShotsReject,      "Reject", "Rifiuta") \
    X(ShotsRemove,      "Remove", "Rimuovi") \
    X(ShotsConfirmAll,  "Confirm all", "Conferma tutti") \
    X(ShotsConfirmAllHint, "Confirms the proposed cuts and numbering gaps. Fades and dissolves stay proposals until you confirm them one by one.", "Conferma i tagli proposti e i salti di numerazione. Le dissolvenze restano proposte finché non le confermi una per una.") \
    X(ShotsAddHere,     "Add boundary at this frame", "Aggiungi stacco su questo frame") \
    X(ShotsRemoveHere,  "Remove boundary at this frame", "Rimuovi stacco da questo frame") \
    X(ShotsPrev,        "Previous shot boundary", "Stacco precedente") \
    X(ShotsNext,        "Next shot boundary", "Stacco successivo") \
    X(ShotsSetInOut,    "Set In/Out to the current shot", "Imposta In/Out sullo shot corrente") \
    X(ShotsNoMore,      "No more boundaries in that direction", "Nessun altro stacco in quella direzione") \
    X(ShotsNoneHere,    "No boundary at this frame", "Nessuno stacco su questo frame") \
    X(ShotsConfidence,  "Confidence", "Affidabilità") \
    X(ShotsStale,       "The sequence has changed since these boundaries were made (new render or other files). They are kept by frame number and may be out of date: check them.", "La sequenza è cambiata da quando sono stati fatti questi stacchi (nuovo render o altri file). Restano ancorati al numero di frame e potrebbero non essere più giusti: controllali.") \
    X(ShotsStaleKeep,   "Keep as they are", "Mantieni così") \
    X(ShotsCurrentShot, "Current shot", "Shot corrente") \
    X(ShotsTemporalNote, "Confirmed boundaries restart the temporal denoise chain.", "Gli stacchi confermati fanno ripartire la catena del denoise temporale.") \
    X(ShotsLost,        "Shot boundaries", "Stacchi tra i shot") \
    X(ShotsNeedRange,   "The range has fewer than two frames", "L'intervallo ha meno di due frame") \
    X(BloomReset,       "Reset", "Ripristina") \
    X(DitherTitle, "Output dither", "Dither di uscita") \
    X(DitherHint, "Noise added just before the picture is rounded to the whole numbers of the output (8, 10 or 16 bit), so smooth gradients do not show bands. It is not the film grain, and it is never added to EXR files or to alpha.", "Rumore aggiunto subito prima che l'immagine venga arrotondata ai numeri interi dell'uscita (8, 10 o 16 bit), così i gradienti morbidi non mostrano scalini. Non è la grana e non viene mai aggiunto ai file EXR né all'alpha.") \
    X(DitherMethod, "Method", "Metodo") \
    X(DitherTriangular, "Triangular noise", "Rumore triangolare") \
    X(DitherOrdered, "Ordered (Bayer 8x8)", "Ordinato (Bayer 8x8)") \
    X(DitherIntensity, "Intensity (LSB)", "Intensità (LSB)") \
    X(DitherAnimated, "Changes every frame", "Cambia a ogni frame") \
    X(DitherSimulate, "Simulate output depth", "Simula profondità di uscita") \
    X(DitherSimOff, "Off", "Spento") \
    X(DitherSim8, "8 bit", "8 bit") \
    X(DitherSim10, "10 bit", "10 bit") \
    X(DitherSim6, "6 bit (exaggerated)", "6 bit (esagerato)") \
    X(DitherSimHint, "Shows the viewer rounded to that depth, with the dither if it is on. A screen is usually 8 bit, so 10 bit looks like the original; 6 bit makes the effect easy to see. Pixel pattern and mask follow the screen, so use 100% zoom; the mask is ignored while comparing.", "Mostra il visore arrotondato a quella profondità, con il dither se è attivo. Uno schermo di solito è a 8 bit, quindi 10 bit sembra identico all'originale; 6 bit rende l'effetto ben visibile. Il disegno dei pixel e la maschera seguono lo schermo, quindi usa lo zoom 100%; la maschera è ignorata durante il confronto.") \
    X(DitherScaleWarn, "Dither is applied before FFmpeg scales the picture, so scaling below 100% averages it out. Use 100% for the full effect.", "Il dither viene applicato prima che FFmpeg riduca l'immagine, quindi una scala sotto il 100% lo attenua. Usa il 100% per l'effetto pieno.") \
    X(ImageResume, "Resume an interrupted export", "Riprendi un export interrotto") \
    X(ImageResumeHint, "Files already in the folder are kept and skipped; only the missing frames are rendered. The settings must be the same as in the previous export. Nothing is overwritten.", "I file già presenti nella cartella restano dove sono e vengono saltati; si creano solo i frame mancanti. Le impostazioni devono essere uguali a quelle dell'export precedente. Nulla viene sovrascritto.") \
    X(ImageWrittenWord, "written", "scritti") \
    X(ImageSkippedWord, "skipped", "saltati") \
    X(ImageResumeEmpty, "An existing output file is empty, so it cannot be kept. Delete it to export that frame: ", "Un file di uscita esistente è vuoto, quindi non può essere tenuto. Eliminalo per esportare quel frame: ") \
    X(ImageResumeNoDescription, "Cannot resume: this folder has no description of the previous export (it was made before resume existed, or the file was removed). Export the missing range by hand.", "Impossibile riprendere: questa cartella non contiene la descrizione dell'export precedente (è stato fatto prima che la ripresa esistesse, oppure il file è stato rimosso). Esporta a mano l'intervallo mancante.") \
    X(MotionBlur, "Motion blur", "Motion blur") \
    X(MotionBlurHint, "Smears each frame along its motion, like a camera shutter left open. The motion comes from the renderer's motion vector pass or is estimated from the previous and next frames. Applied to the source frames after the denoise and before the bloom.", "Allunga ogni frame lungo il suo movimento, come un otturatore rimasto aperto. Il movimento arriva dal pass dei motion vector del renderer oppure viene stimato dai frame precedente e successivo. Si applica ai frame sorgente dopo il denoise e prima del bloom.") \
    X(MotionBlurStackHint, "In the AOV stack the motion blur is turned on per layer (Layers panel); the settings here are shared.", "Nello stack AOV il motion blur si attiva per singolo layer (pannello Layer); le impostazioni qui sono comuni.") \
    X(MotionBlurReset, "Reset the motion blur settings", "Ripristina le impostazioni del motion blur") \
    X(MbShutter, "Shutter angle", "Angolo otturatore") \
    X(MbShutterHint, "Part of the frame interval the shutter stays open: 180° is half a frame, 360° a whole frame. Ctrl+click to type up to 720°.", "Parte dell'intervallo tra due frame in cui l'otturatore resta aperto: 180° è mezzo frame, 360° un frame intero. Ctrl+clic per scrivere fino a 720°.") \
    X(MbPhase, "Shutter position", "Posizione otturatore") \
    X(MbPhaseCentered, "Centered on the frame", "Centrato sul frame") \
    X(MbPhaseStart, "Opens at the frame", "Si apre sul frame") \
    X(MbPhaseEnd, "Closes at the frame", "Si chiude sul frame") \
    X(MbIntensity, "Intensity", "Intensità") \
    X(MbSamples, "Samples", "Campioni") \
    X(MbSamplesHint, "Samples along each streak: draft takes one every two pixels, normal one per pixel, high two per pixel. More samples give smoother streaks and take longer.", "Campioni lungo ogni scia: bozza ne prende uno ogni due pixel, normale uno per pixel, alta due per pixel. Più campioni danno scie più morbide e richiedono più tempo.") \
    X(MbDraft, "Draft", "Bozza") \
    X(MbNormal, "Normal", "Normale") \
    X(MbHigh, "High", "Alta") \
    X(MbRadius, "Maximum radius", "Raggio massimo") \
    X(MbRadiusHint, "Farthest a pixel is smeared from its place, in pixels of the full-resolution frame; proxies scale it, so they match the full-resolution result.", "Distanza massima a cui un pixel viene allungato, in pixel del frame a piena risoluzione; i proxy la riducono in proporzione, così il risultato corrisponde.") \
    X(MbSource, "Motion source", "Sorgente del movimento") \
    X(MbSourceHint, "Shared with the temporal denoise. Automatic uses the motion vector layer of the file or of the loaded sequence and otherwise estimates the motion from the frames. Off leaves the frames sharp. Vectors are read as data, without color transforms.", "In comune con il denoise temporale. Automatico usa il layer dei motion vector del file o della sequenza caricata, altrimenti stima il movimento dai frame. Spento lascia i frame nitidi. I vettori sono letti come dati, senza trasformazioni di colore.") \
    X(MbVectorScale, "Vector scale", "Scala vettori") \
    X(MbVectorShutter, "Vectors span", "I vettori coprono") \
    X(MbVectorShutterHint, "Time the stored vectors cover, in degrees of a frame: 360° when they move a point to where it is in the next frame. For a renderer that writes the motion over its own shutter, enter that shutter angle.", "Tempo coperto dai vettori salvati, in gradi di un frame: 360° se portano un punto dove si trova nel frame successivo. Per un renderer che scrive il movimento sul proprio otturatore, inserisci quell'angolo.") \
    X(MbFlowQuality, "Estimation quality", "Qualità della stima") \
    X(MbFlowQualityHint, "Size of the analysis image: 640, 1024 or 1920 pixels on the long side. Higher follows finer motion and takes longer. Estimated motion is kept in the disk cache, so changing only the blur settings does not estimate again.", "Dimensione dell'immagine di analisi: 640, 1024 o 1920 pixel sul lato lungo. Più alta segue movimenti più fini e richiede più tempo. Il movimento stimato resta nella cache su disco, quindi cambiare solo le impostazioni del blur non ripete la stima.") \
    X(MbFast, "Fast", "Veloce") \
    X(MbBalanced, "Balanced", "Bilanciata") \
    X(MbEngineCpu, "Engine: CPU, %d threads", "Motore: CPU, %d thread") \
    X(MbLastFrame, "%.0f ms per frame, of which motion estimation %.0f ms", "%.0f ms per frame, di cui stima del movimento %.0f ms") \
    X(MbFlowStats, "Motion fields: %d estimated, %d from memory, %d from disk", "Campi di movimento: %d stimati, %d dalla memoria, %d dal disco") \
    X(MbShownFrame, "Shown frame", "Frame mostrato") \
    X(MbUsedAov, "motion vectors (AOV)", "motion vector (AOV)") \
    X(MbUsedBoth, "estimated from the previous and next frames", "stimato dai frame precedente e successivo") \
    X(MbUsedPrevious, "estimated from the previous frame only", "stimato solo dal frame precedente") \
    X(MbUsedNext, "estimated from the next frame only", "stimato solo dal frame successivo") \
    X(MbUsedNone, "motion not available: the frame is not blurred", "movimento non disponibile: il frame resta nitido") \
    X(MbUsedUnknown, "read from the cache", "letto dalla cache") \
    X(MbPreviousIs, "previous frame", "frame precedente") \
    X(MbNextIs, "next frame", "frame successivo") \
    X(MbWhyFirst, "start of the sequence", "inizio della sequenza") \
    X(MbWhyLast, "end of the sequence", "fine della sequenza") \
    X(MbWhyGap, "gap in the numbering", "salto nella numerazione") \
    X(MbWhyBoundary, "shot boundary", "stacco di shot") \
    X(MbWhyNoFile, "no file", "file assente") \
    X(MbWhyUnreadable, "unreadable or of another size", "illeggibile o di altra dimensione") \
    X(MbWhySourceOff, "motion source off", "sorgente del movimento spenta") \
    X(MbWhyNoVectorFile, "no motion vector file for this frame", "nessun file di motion vector per questo frame") \
    X(MbWhyVectorLayer, "motion vector layer missing or unreadable", "layer dei motion vector assente o illeggibile") \
    X(MbWhyIntegerVectors, "motion vectors in an 8/16-bit image cannot be used", "i motion vector in un'immagine a 8/16 bit non sono utilizzabili") \
    X(MbEstimating, "Estimating motion…", "Stima del movimento…") \
    X(MbBlurring, "Applying motion blur…", "Applicazione del motion blur…") \
    X(MbExportWarning, "Motion blur is on but no motion is available, so the frames stay sharp: ", "Il motion blur è attivo ma il movimento non è disponibile, quindi i frame restano nitidi: ") \
    X(MbWarnSingle, "a single image has no neighbours to estimate from", "un'immagine singola non ha frame vicini da cui stimare") \
    X(ImageResumeMismatch, "Cannot resume: the settings differ from the previous export in this folder. Different: ", "Impossibile riprendere: le impostazioni sono diverse dall'export precedente in questa cartella. Diverso: ")

enum class S {
#define X(id, en, it) id,
    STRING_TABLE(X)
#undef X
    Count
};

void SetLanguage(Lang lang);
Lang GetLanguage();
const char* tr(S id);
