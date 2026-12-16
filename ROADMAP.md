# Layerbase Sequence Player roadmap di sviluppo

Aggiornata il 9 ottobre 2026. Completati due blocchi di cinque interventi, descritti sotto, con una prima implementazione utilizzabile per ciascuno. Completati anche i moduli cromatici/spaziali del grade e la prima versione delle maschere comuni; restano gli affinamenti di interazione descritti sotto. Le nuove proposte richiedono una scelta successiva. Denoise, Bloom&Glare, OCIO, LUT, AOV stack, confronto A/B e strumenti QC costituiscono la base esistente.

La priorità è aggiungere strumenti di finitura e un color grade con profondità di controllo paragonabile ad Adobe Camera Raw, mantenendo rapida l'apertura dell'app e delle sequenze. Il riferimento riguarda la qualità e l'ampiezza dei controlli, adattati a immagini e sequenze HDR; non implica identità con gli algoritmi Adobe o introduzione dello sviluppo di file RAW fotografici.

## Decisioni approvate

- [x] Color Grade avanzato - prima versione dei moduli: bilanciamento, tono, curve, mixer, ruote, colore selettivo, texture e clarity. Affinamenti di interazione ancora aperti.
- [x] Sharpen controllato — prima versione globale GPU.
- [x] Defirefly — CPU, prima di proxy/denoise/Bloom.
- [x] Vignettatura — GPU, ancorata al frame sorgente.
- [x] Grana animata — GPU, seed e numero del frame sorgente.
- [x] Debanding — prima versione globale GPU.
- [x] Dithering di uscita - prima versione: rumore triangolare o pattern ordinato 8x8, nel pannello Finitura, con anteprima della profondita di uscita. Non si applica a EXR, output lineare e alpha; nei codec video, sotto il 100% di scala l'effetto si attenua.
- [x] Maschere comuni a tutti i filtri - prima versione con Cryptomatte, alpha, luma/AOV e sequenze esterne; maschera per tipo di filtro, condivisa tra le sue istanze AOV.
- [x] Export di sequenze immagini — PNG/TIFF 16 bit, EXR half/float; ripresa automatica aggiunta: i file finiti si saltano e si rendono solo i frame mancanti. Le cartelle esportate da versioni precedenti non hanno il file di descrizione e non si possono riprendere.
- [x] Export di GIF, APNG e WebP animati - prima versione nella finestra di export filmati e nella conversione batch, con opzioni da riga di comando. GIF a 256 colori con trasparenza solo on/off e tempi in 1/100 s; APNG e WebP con alpha completo. Nessuna stima del peso del file prima della codifica.
- [x] Undo/Redo — parametri colore, filtri, maschere e stack; 100 azioni.
- [x] Deflicker - prima versione: analisi su richiesta, finestra, intensita e limite in stop, luminanza o per canale, bypass. Maschera di misura non ancora disponibile (la misura usa i mezzitoni di tutto il frame); non applicato nella conversione batch di piu sequenze.
- [x] Salvataggio e apertura di progetti in un formato dedicato (.lbsp v1).
- [x] Coda di consegne multiple - prima versione: job con aspetto congelato, template di nome e cartella, rifiuto delle collisioni, esecuzione da finestra e da riga di comando (--run-deliveries). I job girano uno alla volta, senza concorrenza.
- [x] Cache persistente su disco - prima versione: proxy, frame PNG/TIFF e risultati di denoise, Bloom&Glare, defirefly e motion blur, piu il movimento stimato. Limite di spazio, cartella e pulizia nelle impostazioni. L'EXR a piena risoluzione non viene salvato; denoise OptiX temporale e frame demo di Bloom non sono in cache.
- [x] Selettore di sfondo per verifica dell'alpha — nero, bianco, colore, checkerboard e riferimento.
- [x] Reframe interattivo - crop, scala, offset, rotazione e risoluzione di uscita; prima versione manuale.
- [x] Doppio schermo - video sul principale, controlli sul secondo, monitor selezionabili e ritorno alla finestra singola.
- [x] Motion blur da motion vector oppure da movimento stimato tra i frame, anche senza pass dedicato - prima versione. Stima su CPU, NVIDIA Optical Flow non ancora usato; con il movimento stimato i bordi degli oggetti veloci possono essere frastagliati e gli oggetti piccoli e veloci possono sfuggire.
- [ ] Retime e slow motion, anche con interpolazione optical flow.
- [x] Rilevamento e navigazione degli stacchi - prima versione: tagli, dissolvenze e salti di numerazione, conferma manuale, marker sulla timeline, PageUp/PageDown. Miniature dei segmenti non fatte; i confini confermati sono rispettati da denoise temporale, deflicker e motion blur.
- [x] Miniature sulla timeline - prima versione: anteprima sotto il cursore e filmstrip sopra la timeline, create in background solo per i frame visibili. Mostrano la sorgente con la vista corrente, senza grade, filtri, maschere e stack AOV; restano solo in memoria (circa 32 MB).
- [ ] Visualizzazione degli AOV tecnici, con priorità secondaria.
- [ ] Export multiplo di matte e oggetti Cryptomatte, con priorità secondaria.
- [ ] Marker e annotazioni di review, con priorità secondaria.
- [ ] Valutazione e verifica delle prestazioni di apertura per ogni feature.

Depth Fog e Depth of Field sono rinviati su richiesta dell'utente e non rientrano nelle fasi di implementazione attuali.

## Correzioni successive — 8 ottobre 2026

- [x] **Rotondità della vignettatura corretta.** Il controllo precedente interpolava solo le proporzioni di un'ellisse ed era ininfluente sui frame quadrati. Ora modifica la forma: **0 = rettangolo, 1 = ellisse**, valori intermedi = angoli progressivamente arrotondati. La forma segue le proporzioni del frame; raggio, centro, morbidezza e alpha mantengono il proprio significato. Aggiunta una spiegazione sotto lo slider in italiano e inglese. I valori di rotondità già ricordati usano la nuova semantica.
- [x] **Checkbox di attivazione più piccole e centrate.** Applicate ai quattro filtri di finitura, al bypass, a denoise, Bloom/Glare e agli switch denoise/Bloom nello stack AOV. Dimensione proporzionata al font/DPI, distinta dall'altezza della riga; mantenuti checkbox nativi, etichette cliccabili, navigazione da tastiera e stato disabilitato.
- [x] **Verifica:** regressione riprodotta con un test GPU prima della correzione; dopo la modifica **126 controlli GPU superati**, inclusi estremi/interpolazione della rotondità, frame quadrati/orizzontali/verticali e alpha. Test end-to-end ProRes 4444 superato: piena risoluzione, ripetibilità, proxy e alpha. Build Release aggiornata e checkbox verificate visivamente con dump del viewer.

Non sono stati aggiunti passaggi GPU, letture dei media o buffer. La nuova distanza della vignettatura è valutata soltanto quando il filtro è attivo. Le misure di apertura riportate nell'incremento precedente restano storiche: questa correzione è stata verificata funzionalmente, senza ripetere il confronto prestazionale completo.

## Secondo blocco di cinque interventi implementato

Blocco approvato e implementato, con un commit per intervento: Defirefly, Undo/Redo, progetti, primo modulo del grade ed export immagini. Progetto ed export sono interventi più ampi dei primi filtri. Le priorità e le specifiche complete delle altre feature, compreso il reframe, restano valide; i limiti dei primi incrementi sono indicati nelle sezioni dedicate.

1. **Defirefly:** filtro sui valori HDR prima di denoise/Bloom, con soglia rispetto al vicinato, raggio, intensità e anteprima dei pixel interessati. Completa la pulizia dei render senza analisi temporali dell'intera sequenza.
2. **Undo/Redo:** stato dei parametri colore, filtri e stack; un trascinamento corrisponde a una sola azione. Condividere un modello di stato con il successivo salvataggio progetto, senza copie dei frame nella cronologia.
3. **Salva/Apri progetto:** formato versionato con sequenze, sorgenti esterne, color management, filtri, stack, viewer e range. Percorsi relativi dove possibile e segnalazione delle dipendenze mancanti; associazioni Windows fuori dal primo incremento finché l'estensione non è confermata.
4. **Primo modulo del Color Grade avanzato:** contrasto con pivot, alte luci/ombre, bianchi/neri, saturazione e vibrance, con reset e bypass. Dominio colore esplicito e inserimento prima della vista OCIO; curve, mixer e ruote restano moduli successivi, senza dichiarare completato l'intero grade.
5. **Export di sequenze immagini:** PNG/TIFF ad alta precisione ed EXR half/float, range e numerazione configurabili, alpha e piena risoluzione. Distinguere output lineare HDR da output display; prevedere annullamento, gestione dei parziali e protezione delle sorgenti.

## Incremento implementato — 8 ottobre 2026

Scelte le cinque feature più contenute che condividono la pipeline esistente, senza nuove librerie o motori CPU:

- **Sharpen:** intensità, raggio in pixel sorgente, soglia, protezione da overshoot/aloni, anteprima del dettaglio amplificata 4×.
- **Debanding:** intensità, raggio, soglia, protezione di bordi e texture, anteprima della differenza amplificata 4×. Kernel fisso a due corone con pesi per differenza di colore e alpha; nessuna normalizzazione indipendente per frame.
- **Vignettatura:** esposizione dei bordi in EV, raggio, morbidezza, rotondità, centro X/Y. Coordinate del frame sorgente, prima del crop/resize di consegna.
- **Grana:** intensità, dimensione, rugosità, componente cromatica, distribuzione ombre/alte luci, seed, modalità fissa/animata. Hash intero del frame sorgente; proxy con attenuazione della grana inferiore alla dimensione di un pixel.
- **Sfondo viewer:** nero, bianco, colore del display, checker con dimensione e due livelli, riferimento PNG/JPEG/TIFF intero adattato al frame. Caricamento esplicito; percorso e preferenze ricordati, comando di ricarica dopo un riavvio. Nessuna lettura del riferimento al lancio ordinario. Escluso da scopes, catture ed export.

I quattro filtri sono in **Filtri → Finitura**, con switch, reset per filtro, bypass comune e diagnostiche limitate al viewer. Lo sfondo è nel menu principale. I parametri sono persistenti, gli effetti iniziano disattivati come denoise/Bloom. Snapshot dei parametri durante l'export; controlli bloccati mentre una consegna è in corso. Il lato B del confronto resta senza finitura; Difference A/B continua a confrontare i valori sorgente.

Pipeline: decode/denoise/Bloom → composito AOV → OCIO/esposizione/gamma/LUT → sharpen → debanding → vignettatura → grana → canali/composizione alpha → quantizzazione. Dominio dei nuovi filtri: **display-referred float RGBA32F**; con OCIO spento sono usati i valori del file/LUT. Nessun clamp HDR intermedio, alpha non filtrato. Trasformazione colore su RGB straight, poi composizione sul fondo; anche la selezione Cryptomatte Masked usa la copertura dopo la vista. Le viste alpha, IDs, matte e il controllo raw NaN/Inf bypassano la finitura.

**Confini della prima versione:** filtri globali sul beauty/composito finale. Maschere comuni aggiunte il 9 ottobre; maschere distinte per ogni istanza AOV e grade/finishing sui singoli layer restano da implementare; Undo/Redo e salvataggio nel progetto dedicato sono stati aggiunti nel secondo blocco. Il background è di sola verifica; non è ancora disponibile un'opzione per includerlo nella consegna.

### Verifiche e costi osservati

- Build Release riuscita; **105 controlli GPU** su OpenGL reale: bypass, campi uniformi, grana riproducibile, HDR, alpha, OCIO applicato una sola volta, composito AOV, protezione bordi, gradiente a scalini, sfondi e confronto B.
- Test end-to-end ProRes 4444: tre frame, alpha invariato, grana animata, ripetizione identica con proxy ¼ e sfondo diverso; export a piena risoluzione. Interfaccia italiana e risultato dei quattro filtri verificati con dump del framebuffer.
- Shader e due buffer preparati solo all'attivazione e rilasciati con finitura interamente spenta/bypassata; circa **63 MiB in HD e 253 MiB in 4K**, oltre alla cache e alle texture già presenti. Cambiare parametri non rilegge i file.

Confronto locale su RTX 4090, driver 581.29, stessa config ACES 2.0, stessi file e preferenze, proxy 1:1. Tre avvii alternati per versione; metrica del log esistente `first frame presented`, quindi primo present dell'interfaccia/viewer, non certificazione del primo frame decodificato. Cache del filesystem/driver non svuotata: misure miste di primo avvio e avvii ripetuti, **non benchmark a cache fredda controllata**.

| Caso, filtri spenti | Prima, mediana ms | Dopo, mediana ms |
|---|---:|---:|
| App vuota | 246.58 | 214.24 |
| PNG 1920×1080 | 214.79 | 294.39 |
| JPEG 1920×1080 | 222.92 | 224.35 |
| EXR semplice 1920×1080 | 222.19 | 218.26 |
| PNG 3840×2160 | 216.41 | 219.82 |
| EXR semplice 3840×2160 | 225.56 | 235.10 |

La variabilità è rilevante: PNG HD va da 214 a 445 ms prima e da 222 a 447 ms dopo; nel campione con circa +80 ms il log attribuisce il ritardo al contesto GL (261 contro 181 ms circa), mentre il tratto successivo resta simile. Il primo avvio vuoto dopo la modifica costa 469 ms contro 271 ms prima, compatibile con preparazione della nuova variante shader/driver ma non isolato sperimentalmente. Non si dichiara assenza di regressioni misurabili su ogni macchina.

Su EXR HD con filtri richiesti al lancio tramite hook di test, primo present: sharpen 329 ms alla prima preparazione, debanding 235, vignettatura 224, grana 222, tutti 225 negli avvii successivi. L'app elabora il frame pronto prima del present: non introduce un present separato del frame originale. Sono misure di attivazione via test, non ripristino da un formato progetto non ancora implementato.

Microbenchmark GPU con passthrough, **render e lettura RGBA16 sincrona inclusi**, mediana di cinque render dopo il primo; esclude decodifica, OCIO complesso e encoder. Non equivale agli fps di playback.

| Filtro | HD, prima chiamata / regime ms | 4K, prima chiamata / regime ms |
|---|---:|---:|
| Spento | 10.53 / 5.75 | 35.96 / 22.32 |
| Sharpen | 9.29 / 5.73 | 44.31 / 23.19 |
| Debanding | 9.56 / 5.98 | 51.69 / 23.38 |
| Vignettatura | 9.99 / 6.01 | 51.61 / 23.24 |
| Grana | 9.95 / 5.99 | 48.42 / 23.54 |
| Tutti | 11.13 / 6.19 | 50.35 / 24.07 |

La prima chiamata di ciascuna modalità include preparazione delle risorse; la texture sorgente è già disponibile dopo il primo caso. Lo shader può beneficiare della cache del driver. Restano da estendere le misure a cache fredda controllata, EXR multilayer reali, sequenze lunghe, maschere esterne e unità di rete. Comandi ripetibili nel README; log e immagini locali in `build/roadmap-checks/` e `build/finishing-export-test/`.

## Vincolo sulle prestazioni di apertura

Per ogni feature valutare separatamente:

1. Avvio dell'app senza sequenza: processo avviato, finestra visibile, interfaccia utilizzabile.
2. Apertura di una sequenza senza filtri: file scelto, primo frame leggibile visualizzato.
3. Apertura di una sequenza con effetti ripristinati: primo frame leggibile e primo frame con tutti gli effetti corretti. I due tempi vanno riportati separatamente.
4. Prima attivazione del filtro: caricamento di librerie, compilazione shader, allocazioni, lettura di maschere e prima elaborazione.
5. Costo a regime: riproduzione, memoria, interazione con i controlli ed esportazione.

Le valutazioni seguenti sono qualitative e precedono l'implementazione. L'obiettivo a filtri disattivati è nessuna regressione misurabile; non viene assunto un costo nullo senza benchmark. Codice aggiuntivo, dimensione dell'eseguibile e controlli apparentemente innocui possono comunque influenzare il percorso di apertura.

Regole di progettazione:

- Nessuna inizializzazione dei nuovi motori, compilazione di shader, scansione di preset o analisi dell'intera sequenza durante l'avvio ordinario.
- Caricare risorse, maschere e canali aggiuntivi solo quando necessari a un effetto attivo.
- Dare priorità al frame richiesto, elaborando il resto in background entro il budget di cache.
- Se il frame originale appare prima di quello elaborato, mostrare chiaramente che gli effetti sono ancora in preparazione. Non esportare o catturare silenziosamente il frame privo degli effetti richiesti.
- Riusare i frame originali, le maschere e i risultati intermedi validi; non rileggere l'EXR per una modifica che riguarda soltanto il grade sulla GPU.
- Rilasciare risorse pesanti quando non più utilizzate. Nessun download automatico all'apertura.

Per il confronto prima/dopo usare stessi file, macchina, configurazione OCIO, proxy e budget di cache; distinguere avvii a cache fredda e calda e considerare la variabilità delle misure. Coprire almeno PNG/JPEG, EXR semplice e multilayer, HD e 4K, sequenze corte e lunghe, maschere esterne, stack AOV e unità di rete. Riportare le differenze osservate, senza trasferire a priori i vecchi benchmark del README alle nuove feature.

## Color Grade avanzato

Stato: prima versione dei moduli completata il 9 ottobre. Restano affinamenti di layout/interazione e analisi limitata alla selezione. Le specifiche seguenti restano il riferimento per gli affinamenti.

| Modulo | Controlli e comportamento richiesti | Apertura app | Apertura sequenza |
|---|---|---|---|
| Bilanciamento del bianco | Temperatura, tinta, contagocce su area neutra, regolazione fine. Il neutro iniziale deve rispettare lo spazio OCIO; una scala Kelvin richiede un riferimento definito, senza attribuire agli EXR metadati fotografici assenti. | Nessuna inizializzazione dedicata a filtro spento. | Nessuna analisi automatica; contagocce o eventuale Auto solo su richiesta. Con grade ripristinato, costo di preparazione del processore e del primo frame. |
| Tono | Esposizione, contrasto con pivot, alte luci, ombre, bianchi e neri; transizioni morbide e controlli che non taglino implicitamente i valori HDR. | Processori preparati al primo utilizzo. | Nessuna decodifica aggiuntiva a filtro spento; trasformazione aggiuntiva quando attivo. |
| Curve | Curva master e R/G/B a punti, curve parametriche con intervalli tonali regolabili, inserimento e rimozione punti, interpolazione senza oscillazioni indesiderate. | Editor e LUT delle curve creati quando servono. | LUT/processore da ricostruire solo se cambia la curva; nessuna scansione della sequenza. |
| Saturazione e vibrance | Saturazione globale e aumento selettivo dei colori meno saturi; controllo della luminanza e delle transizioni. | Nessun motore aggiuntivo da avviare. | Costo del grade attivo; evitare passaggi GPU separati quando aggregabili. |
| Color Mixer | Hue, saturation e luminance per famiglie cromatiche; larghezza e morbidezza degli intervalli, continuità sul cerchio delle tinte. | Risorse solo all'attivazione. | Nessun AOV aggiuntivo; costo della trasformazione cromatica attiva. |
| Colore selettivo | Campionare un colore nell'immagine e regolarlo con intervalli H/S/L controllabili e anteprima della selezione. | Strumenti caricati all'uso. | Campionamento del frame corrente su richiesta; maschera cromatica da calcolare quando il controllo è attivo. |
| Ruote colore | Ombre, mezzitoni e alte luci, più ruota globale; luminanza, blending e balance tra intervalli. | Nessuna preparazione anticipata. | Come gli altri controlli del grade; nessuna rilettura di file per modificare i parametri. |
| Texture e clarity | Dettaglio fine e contrasto locale su scale distinte, intensità e protezione da aloni. | Kernel e buffer allocati soltanto all'attivazione. | Costo spaziale più alto quando attivi; preview su proxy e risultato a piena risoluzione. |
| Lettura e interazione | Istogramma/scopes esistenti collegati al grade, clipping, valori numerici precisi, reset per modulo, bypass e confronto. Layout più ampio o pannello ridimensionabile per curve e ruote. | Nessun calcolo di scopes se pannello/strumento è inattivo. | Analisi del frame visualizzato quando richiesta; per dati solo della selezione, costo aggiuntivo della maschera. |

### Requisiti di qualità del grade

- Elaborazione in virgola mobile, coerente con gli spazi OCIO; comportamento definito per valori oltre 1, valori negativi, alpha straight e premultiplied.
- Definire esplicitamente il dominio di ogni controllo: scena lineare, spazio di grading oppure display. Il grade creativo va collocato correttamente rispetto ad ACES/AgX e alle LUT, evitando doppie trasformazioni di vista.
- Gli effetti spaziali richiedono stadi dedicati e non devono essere confusi con trasformazioni colore esportabili come LUT.
- I controlli uguali devono produrre risultati coerenti in playback, catture, export e batch; il proxy non deve cambiare sostanzialmente il look alla risoluzione finale.
- Per sequenze animate, parametri deterministici e nessuna normalizzazione automatica indipendente per frame che causi pulsazioni.
- Le regolazioni globali e mascherate devono condividere lo stesso motore e gli stessi controlli.
- Testare gradienti HDR, dettagli fini, tinte molto sature, bordi trasparenti e maschere con copertura parziale, insieme a render reali.

Riferimenti per l'ampiezza dei controlli: [controlli di tono e colore Camera Raw](https://helpx.adobe.com/camera-raw/desktop/using/make-color-tonal-adjustments-camera.html) e [trasformazioni di grading OpenColorIO](https://opencolorio.readthedocs.io/en/latest/api/grading_transforms.html). La documentazione Adobe descrive curve, Color Mixer, bilanciamento del bianco e grading; la specifica sopra adatta questi strumenti alla pipeline del player.

## Filtri di finitura approvati

| Feature | Controlli e criteri | Apertura app | Apertura sequenza |
|---|---|---|---|
| Sharpen | Intensità, raggio, soglia, protezione dei bordi e preview del dettaglio. Dopo il denoise; limitare rumore e aloni. Raggio coerente tra proxy e piena risoluzione. | Nessun kernel o buffer a filtro spento. | Nessun costo di elaborazione se spento. Se ripristinato attivo, convoluzione del primo frame; cache per i successivi. |
| Defirefly | Soglia rispetto al vicinato, raggio e intensità; mostrare i pixel interessati. Intervenire sui valori anomali isolati preservando per quanto possibile piccoli riflessi e luci legittime. Prima del bloom. | Nessuna analisi a filtro spento. | Quando attivo, analisi spaziale del frame; nessuna attesa obbligatoria di tutta la sequenza. |
| Vignettatura | Intensità, raggio, morbidezza, rotondità e centro. Definire l'aggancio al frame o al crop di uscita per un risultato prevedibile. | Shader preparato al primo utilizzo. | Costo GPU contenuto quando attiva, da misurare insieme al resto della pipeline. |
| Grana animata | Intensità, dimensione, rugosità, componente cromatica e distribuzione per luminanza; modalità fissa e animata, seed riproducibile. | Nessuna generazione di texture o shader anticipata. | Generazione solo se attiva; nessuna lettura di frame adiacenti. Il seed deve basarsi sul frame sorgente, così seek, playback ed export coincidono. |

Deflicker, Defirefly, denoise, bloom, grade, sharpen, debanding, grana e dithering richiedono un ordine documentato. Un eventuale riordino libero deve rispettare domini colore e dipendenze; non è parte automatica dell'approvazione dei singoli filtri.

## Debanding e dithering approvati

Stato: approvati. Debanding e dithering sono due operazioni distinte: il primo attenua scalini già presenti nei gradienti, il secondo limita il banding introdotto dalla quantizzazione di uscita.

| Feature | Controlli e requisiti | Apertura app | Apertura sequenza |
|---|---|---|---|
| Debanding | Intensità, raggio, soglia e protezione di bordi/texture; anteprima prima/dopo. Applicabile globalmente o attraverso Cryptomatte, alpha o luma. Elaborazione HDR float e risultato coerente tra proxy ed export, senza promettere recupero dell'informazione perduta. | Motore e buffer preparati soltanto all'attivazione. | A filtro spento nessuna analisi dedicata. Se ripristinato attivo, filtro spaziale del primo frame, con costo dipendente da raggio, risoluzione e algoritmo. |
| Dithering di uscita | Intensità e metodo, profondità di uscita esplicita e preview della quantizzazione. Applicabile anche tramite maschera; comportamento documentato nelle transizioni di copertura. Seed deterministico e modalità temporale controllata, distinta dalla grana creativa. | Nessun generatore o shader dedicato inizializzato al lancio ordinario. | Costo del primo frame solo se la simulazione dell'uscita è attiva; altrimenti elaborazione durante l'export. Una maschera esterna attiva può aggiungere letture. |

- Collocare il debanding in un dominio colore documentato e verificarlo su gradienti HDR, superfici uniformi e dettagli fini. Non uniformare automaticamente ogni frame con parametri derivati indipendentemente che possano introdurre pulsazioni.
- Applicare il dithering dopo ridimensionamento e trasformazione colore finali, immediatamente prima della quantizzazione prevista dal percorso di uscita. Evitare doppio dithering quando encoder/backend lo applicano già.
- Non applicare dithering ai pass dati o agli EXR float di consegna senza una scelta esplicita; l'alpha deve avere un comportamento separato e non ricevere rumore implicitamente.
- Salvare impostazioni e maschere nel progetto e nei job. Il seed e il riferimento temporale devono rendere seek, retime, playback ed export riproducibili; preview del dithering alla precisione effettiva della consegna.

[FFmpeg documenta debanding e dithering](https://ffmpeg.org/ffmpeg-filters.html): riferimento per confrontare metodi e costi, senza vincolare il player ai suoi algoritmi.

## Maschere comuni a tutti i filtri

Stato: prima versione implementata il 9 ottobre per Grade, Texture, Clarity, Sharpen, Debanding, Vignettatura, Grana, Defirefly, Denoise e Bloom. Una maschera per tipo di filtro, condivisa tra le sue istanze AOV; dettagli e limiti nell'incremento in fondo.

| Sorgente | Requisiti | Apertura app | Apertura sequenza |
|---|---|---|---|
| Cryptomatte | Oggetti/materiali/asset, anche da sequenza esterna; copertura antialias conservata. La maschera del filtro deve essere separata dall'alpha originale e dalla modalità che isola l'oggetto nel viewer. | Nessun parsing di manifest aggiuntivo all'avvio vuoto. | Canali/manifest aggiuntivi solo quando una maschera attiva li richiede; possibili letture e decodifiche extra al primo frame. |
| Alpha | Alpha dell'immagine o di un layer utilizzabile, oppure alpha di una sequenza esterna. Conservare l'alpha di uscita del beauty salvo un'operazione esplicita. | Nessuna lettura anticipata delle sorgenti. | Riutilizzo del canale già decodificato quando disponibile; una sorgente esterna richiede apertura e decodifica aggiuntive. |
| Luminanza | Sequenza esterna oppure layer utilizzabile come maschera luma; livelli nero/bianco, gamma e inversione. Interpretazione come dati della maschera, indipendente dal look del beauty; definire conversione e normalizzazione, anche per sorgenti HDR. | Nessun motore o file di maschera caricato prima dell'uso. | Lettura/conversione aggiuntiva solo per maschere attive; riutilizzo tra filtri della stessa sorgente. |

Comportamento comune:

- Controlli di intensità, inversione e anteprima della maschera; feather ed espansione/contrazione richiedono un'elaborazione spaziale aggiuntiva solo se utilizzati.
- Per correzioni locali ordinarie, miscelare input e risultato del filtro attraverso la copertura della maschera, senza ritagliare l'immagine o modificarne implicitamente l'alpha.
- Per bloom distinguere la maschera delle sorgenti luminose dalla maschera sul risultato: un oggetto selezionato può generare un alone anche fuori dai suoi contorni. Rendere questa scelta comprensibile nel pannello.
- Applicare una maschera a denoise/sharpen non implica automaticamente un'elaborazione più veloce: il filtro può dover calcolare anche il vicinato fuori dalla selezione.
- Abbinare sorgenti esterne per numero di frame; eventuali offset o abbinamenti per posizione devono essere espliciti. Definire gestione di In/Out, frame mancanti e risoluzioni diverse.
- Proposta per maschera mancante: copertura zero per quel frame, quindi nessun effetto locale, con segnalazione leggibile. Non estendere silenziosamente l'effetto a tutta l'immagine.
- Cache e invalidazione devono includere sorgente, versione dei file, canale, interpretazione, selezione e trasformazioni della maschera. Riutilizzare una decodifica tra filtri senza mescolare maschere con parametri diversi.
- Supportare filtro sul singolo AOV e sul composito finale, con dominio e risoluzione della maschera chiaramente definiti. L'ordine delle operazioni e l'applicazione del grade devono evitare conversioni ripetute.

## Export cronologia e Deflicker approvati

| Feature | Requisiti | Apertura app | Apertura sequenza |
|---|---|---|---|
| Export di sequenze immagini | EXR float/half, PNG/TIFF ad alta precisione con filtri, maschere, alpha e numerazione configurabile. Distinguere output HDR lineare e output display; esportare a piena risoluzione anche con proxy. Gestire range, cartella di destinazione, annullamento, file parziali e ripresa di export interrotti senza modificare le sorgenti. | Backend aggiuntivi preparati quando si esporta. | Nessun lavoro di export all'apertura ordinaria; il costo riguarda elaborazione e scrittura della consegna. |
| Undo/Redo | Cronologia di grade, curve, filtri, maschere e modifiche allo stack. Un trascinamento deve essere un'azione unica. Ripristinare parametri e invalidare solo i risultati dipendenti; non memorizzare copie complete dei frame. | Strutture iniziali contenute, da misurare; nessuna cronologia completa da caricare obbligatoriamente. | Nessuna lettura aggiuntiva prevista. Aprire un progetto ripristina lo stato salvato; la persistenza della cronologia completa non è richiesta nella prima versione. |
| Deflicker | Correggere variazioni indesiderate di esposizione su una sequenza, con intensità, limiti di correzione, intervallo temporale e confronto prima/dopo. Distinguere la maschera usata per misurare la luminanza da quella su cui applicare la correzione. Preservare per quanto possibile fade e cambi di luce intenzionali. | Nessun analizzatore avviato automaticamente. | È il nuovo filtro con maggiore rischio di ritardo: richiede frame vicini o un'analisi della sequenza. Analisi su richiesta, in background, con progresso e annullamento; distinguere il primo frame originale da quello corretto. |

Per Deflicker salvare impostazioni e, quando utile, i coefficienti di correzione già calcolati. Valutare validità e aggiornamento dei risultati dopo un nuovo render senza imporre lettura/hash di tutti i frame sul percorso critico di apertura. Playback, seek ed export devono usare la stessa correzione per ogni numero di frame, anche quando la riproduzione procede al contrario.

## Formato progetto dedicato

Stato: approvato. Salvare lo stato di lavoro in un file che il player possa riconoscere, aprire e ripristinare. Estensione proposta: `.lbsp`, da confermare prima dell'implementazione delle associazioni Windows. Prima versione proposta: documento UTF-8 con struttura JSON e versione dello schema, leggibile e migrabile.

### Contenuto da conservare

- Sequenza principale, pattern dei file e numerazione, frame corrente, fps, In/Out, modalità di riproduzione e risoluzione proxy.
- Interpretazione dell'alpha, canale visualizzato, zoom/pan/fit e impostazioni rilevanti del viewer.
- Layer EXR, stack AOV completo con sorgenti, blend, visibilità, opacità, esposizione e filtri per layer.
- Configurazione OCIO, input/display/view/look, esposizione e gamma già esistenti, LUT e loro posizione nella pipeline.
- Tutti i nuovi controlli del grade, filtri attivi/disattivi, parametri e ordine effettivo delle operazioni.
- Maschere di ogni filtro: sorgente, canale, selezione Cryptomatte per nomi e ID, livelli, inversione, intensità e abbinamento dei frame.
- Sorgenti esterne di Cryptomatte, alpha/luma, motion vector e sequenza B di confronto, con relativi parametri.
- Reframe effettivo di uscita, distinto da zoom/pan del viewer; sorgente del movimento, algoritmo di stima, qualità e shutter del motion blur. Conservare i parametri dell'analisi, con i dati pesanti nella cache separata.
- Mappa temporale del retime, fps sorgente/uscita, range, metodo di interpolazione e qualità; corrispondenza tra frame di uscita, tempo sorgente e maschere. Conservare gli originali e riferirsi separatamente ai frame sintetizzati.
- Parametri del rilevamento stacchi e segmenti confermati con numerazione sorgente; preferenze delle miniature timeline. Salvare descrizioni e riferimenti, con immagini e analisi pesanti nella cache separata.
- Impostazioni di export immagini e video, framing e burn-in; layout di lavoro e guide rilevanti. Separare queste preferenze da impostazioni della macchina, come device GPU e budget RAM.

La prima versione deve conservare gli elementi attualmente supportati insieme ai nuovi controlli man mano implementati. Non promettere il ripristino di feature che il player non è ancora in grado di applicare.

### Apertura salvataggio e portabilità

- File > Nuovo/Apri/Salva/Salva con nome, drag and drop, apertura dal sistema operativo e riga di comando. Definire scorciatoie senza sovrapposizioni involontarie con Ctrl+S, oggi usato per salvare un frame.
- Stato modificato visibile e gestione del lavoro non salvato quando si chiude o si sostituisce il progetto. Scrittura tramite file temporaneo e sostituzione dopo il completamento del salvataggio.
- Il progetto ordinario contiene riferimenti ai render, non tutti i frame né la cache decodificata. Non modificare i file originali.
- Percorsi relativi alla cartella del progetto quando possibile, con riferimenti assoluti utili come fallback. Una sorgente condivisa deve avere un'identità unica per evitare riferimenti duplicati incoerenti.
- Pannello delle dipendenze mancanti e ricollegamento manuale di sequenze, maschere, LUT/config OCIO e risorse necessarie. Segnalare filtri non disponibili e risultati incompleti.
- Versione dello schema e migrazioni; per versioni non supportate spiegare cosa manca invece di sovrascrivere lo stato sconosciuto durante un salvataggio ordinario.
- Ripristino prioritario del frame salvato. Preparare le altre sorgenti e le risorse pesanti in background, mantenendo visibile lo stato di avanzamento e degli effetti.

| Componente | Apertura app | Apertura progetto e sequenza |
|---|---|---|
| Lettura del formato | Nessun progetto da analizzare all'avvio vuoto; identificazione del tipo di file solo per la sorgente richiesta. | Lettura e parsing del documento, migrazione e costruzione dello stato: costo aggiuntivo da misurare rispetto all'apertura di una sequenza semplice. |
| Risoluzione delle sorgenti | Nessuna scansione di cartelle dei progetti recenti all'avvio. | Controllare prima le sorgenti necessarie al frame corrente; evitare scansioni ricorsive e verifiche complete di ogni frame prima di mostrarlo. |
| Ripristino di filtri e maschere | Motori inattivi non caricati. | Gli effetti attivi possono richiedere shader, plugin, decodifiche e analisi extra. Riportare separatamente tempo del primo frame leggibile e del primo frame elaborato correttamente. |
| Salvataggio | Nessuna scrittura periodica implicita nella prima versione. | Scrittura dei parametri su comando, senza rileggere tutte le immagini. Eventuali coefficienti Deflicker vanno mantenuti separati dai dati pesanti della cache. |

Preset e ricette riutilizzabili restano una proposta distinta: un progetto ripristina uno shot e le sue dipendenze; un preset trasferisce un insieme scelto di regolazioni tra shot diversi.

## Coda di consegne multiple approvata

Stato: approvata. Estendere export e batch esistenti per preparare più consegne dallo stesso progetto: sequenze EXR, master video, review con burn-in e versioni con diversi formati di uscita.

- Ogni job conserva lo stato di filtri/grade/maschere usato per la consegna e le proprie impostazioni: range, fps, codec/formato, risoluzione, crop/bars, alpha, color management, burn-in e destinazione.
- Le modifiche successive al progetto non devono cambiare silenziosamente un job già preparato. L'aggiornamento alle regolazioni correnti deve essere un'azione esplicita.
- Stato e progresso per job, gestione degli errori e possibilità di annullare o riprovare singole consegne. Distinguere job preparati, in esecuzione, completati, interrotti e falliti.
- Naming configurabile per shot, versione e tipo di consegna; identificare collisioni tra destinazioni. Salvare la descrizione della coda nel progetto senza far partire automaticamente gli export alla riapertura.
- Riusare decodifiche e risultati compatibili tra output mantenendo il budget di memoria. Valutare concorrenza controllata per non penalizzare il viewer o saturare CPU/GPU.

**Apertura app:** nessun encoder inizializzato e nessun job eseguito al lancio ordinario. **Apertura progetto/sequenza:** leggere soltanto le descrizioni dei job; i costi di elaborazione e scrittura iniziano quando si avvia la coda. Misurare anche la lettura di code grandi e l'interazione tra export attivo e playback.

## Export di GIF APNG e WebP animati approvato

Stato: approvato. Aggiungere consegne animate brevi per chat, presentazioni e web, integrate nella coda multipla e nel formato progetto.

- Formato, range, fps, durata, loop, risoluzione e qualità/peso; usare reframe, grade, filtri, maschere e retime effettivi del job.
- Mostrare capacità e limiti di ciascun formato per palette, precisione, alpha e timing. Opzioni di trasparenza o fondo esplicite; nessuna perdita di alpha silenziosa quando il formato scelto non ne rappresenta la stessa precisione.
- Verificare gli encoder distribuiti e le opzioni supportate. Palette e dithering devono essere coerenti nel tempo; una palette globale può richiedere analisi del range, con progresso e annullamento.
- Preview rappresentativa della quantizzazione/compressione e stima del peso quando disponibile, senza promettere il raggiungimento esatto di una dimensione prima della codifica.
- Snapshot delle impostazioni nella coda, naming e collisioni come per le altre consegne. I file di progetto salvano i job, senza avviarli alla riapertura.

**Apertura app:** nessun encoder o generatore di palette inizializzato al lancio ordinario. **Apertura progetto/sequenza:** leggere solo le descrizioni dei job; nessuna conversione o analisi della palette sul percorso del primo frame. Il costo di lettura, palette e compressione riguarda preview richiesta ed export, con contesa disco/CPU da verificare se il viewer è in uso.

[FFmpeg documenta palette e relativo dithering](https://ffmpeg.org/ffmpeg-filters.html#paletteuse): riferimento tecnico per la consegna GIF; verificare separatamente le capacità degli encoder APNG e WebP nella build distribuita.

## Cache persistente approvata

Stato: approvata. Estendere la cache RAM e i proxy esistenti con conservazione su disco di proxy e risultati elaborati costosi, per riaprire più rapidamente sequenze e progetti già utilizzati.

- Cartella configurabile, limite di spazio, pulizia e statistiche leggibili. Distinguere file cache dai render originali e dagli output di consegna.
- Chiavi che includano identità/versione delle sorgenti, layer/canali, risoluzione, parametri, maschere, motori e versione degli algoritmi. Evitare il riuso di risultati incompatibili dopo un nuovo render o una modifica delle regolazioni.
- Scritture in background con riconoscimento delle voci complete; un'elaborazione interrotta non deve produrre una voce considerata valida.
- Verifiche limitate alle voci necessarie; nessuna scansione dell'intera cartella o lettura/hash di tutta la sequenza sul percorso critico di apertura.
- Priorità al frame richiesto. Un cache miss o una cache non disponibile deve mantenere operativo il normale percorso di decodifica.
- Misurare separatamente cache di pixel originali/proxy, risultati dei filtri e dati delle analisi temporali. Il grade GPU non richiede automaticamente il salvataggio su disco di ogni combinazione di slider.

**Apertura app:** accesso ai metadati minimi quando necessario, senza ricostruzione completa dell'indice al lancio. **Apertura progetto/sequenza:** un hit valido può ridurre decodifica/elaborazione, ma verifica e lettura hanno un costo; misurare hit, miss, cache fredda/calda e contesa disco con render/export. La cache non deve ritardare il primo frame per generare quelli successivi.

## Selettore di sfondo approvato con priorità alta

Stato: approvato e prioritario. Selettore nel viewer per nero, bianco, colore personalizzato, checkerboard e immagine di riferimento dietro al render.

- Checkerboard con dimensione dei quadri e contrasto regolabili, utile per osservare i bordi dell'alpha. Preferenza persistente e stato nel progetto.
- Risultato coerente per alpha straight/premultiplied e con la pipeline OCIO. Definire i colori dello sfondo come colori del display e mantenere corrette le operazioni sui bordi del beauty.
- Il fondo di verifica riguarda la visualizzazione. Per includere un fondo nell'output di consegna occorre un'impostazione esplicita.
- La scelta del fondo non deve modificare i pixel sorgente, il grade o le maschere. Salvare il riferimento a un'immagine di sfondo come dipendenza del progetto quando utilizzata.

**Apertura app:** nessuna immagine di riferimento caricata al lancio ordinario. **Apertura progetto/sequenza:** checker/colore richiedono un costo viewer contenuto e la preparazione necessaria alla prima visualizzazione, da misurare; un'immagine attiva richiede un'ulteriore lettura. Evitare rilettura o rigenerazione della cache del beauty soltanto per cambiare sfondo.

## Reframe interattivo approvato con priorità alta

Stato: approvato e prioritario. Estendere il crop per aspect ratio esistente con un'inquadratura di uscita modificabile direttamente nel viewer.

- Maniglie per crop libero o vincolato a un rapporto, trascinamento del contenuto, scala, offset e rotazione. Campi numerici precisi, reset e guide; preview di consegne orizzontali, verticali e quadrate.
- Distinguere navigazione del viewer e trasformazione dell'immagine esportata. Mostrare chiaramente il perimetro di uscita, la risoluzione finale e le aree esterne; configurare il comportamento oltre i bordi sorgente.
- Salvare il framing nel progetto e nello stato Undo/Redo; ogni job conserva il proprio framing. Modificare il formato di una consegna non deve spostare silenziosamente le altre.
- Trasformare coerentemente beauty, alpha e coordinate delle maschere; definire l'ordine rispetto ai filtri e alla vignettatura. Ispezione dei pixel con coordinate sorgente/uscita distinguibili; ricampionamento corretto per HDR e alpha premultiplied.
- Durante il trascinamento riusare frame e texture disponibili. Limitare elaborazioni e invalidazioni della cache alle operazioni che dipendono dal framing, preservando qualità e corrispondenza dell'export.
- Keyframe e inseguimento automatico del soggetto restano proposte separate: l'approvazione attuale riguarda il reframe manuale interattivo.

**Apertura app:** nessuna preparazione di kernel di ricampionamento prima dell'uso; misurare comunque il costo del nuovo tool nell'interfaccia. **Apertura progetto/sequenza:** lettura dei parametri e, se il reframe è attivo, trasformazione del primo frame; nessuna lettura di frame vicini o scansione completa richiesta. Una rotazione o scala applicata all'output può aumentare il tempo del primo frame elaborato e della consegna.

## Motion blur con vettori forniti o stimati

Stato: approvato. Deve funzionare sia con motion vector sia senza pass dedicato, stimando il movimento dai frame adiacenti. Supportare le maschere comuni Cryptomatte/alpha/luma e conservare il controllo del risultato.

### Sorgente e controlli

- Sorgente del movimento selezionabile: AOV EXR, sequenza esterna, stima optical flow oppure Auto con una precedenza dichiarata. Rendere visibile la sorgente realmente utilizzata e gli eventuali problemi.
- Shutter angle o durata rispetto agli fps sorgente, posizione temporale dello shutter, intensità, numero di campioni/qualità e limite del raggio. Un pass renderer può avere una durata di riferimento diversa: conversione delle unità esplicita.
- Scala, direzione e convenzioni dei vettori, orientamento Y, compensazione del proxy e gestione di eventuali componenti avanti/indietro. I motion vector sono dati: non applicare LUT o trasformazioni di display ai loro valori.
- Optical flow e filtro di motion blur sono due stadi distinti: la libreria stima gli spostamenti, mentre il filtro integra il mosso sui pixel HDR in scena lineare. Non promettere che una libreria di flow realizzi da sola il filtro finale.

### Motori da valutare

- Candidato portabile: OpenCV DIS, confrontato con Farneback per qualità, costo CPU e comportamento su render reali. Valutare una build con i soli moduli necessari e caricamento differito, evitando una dipendenza monolitica inizializzata al lancio.
- Accelerazione opzionale: NVIDIA Optical Flow sulle GPU compatibili, con verifica delle capacità a runtime. Nel repository la stima è già presente in `src/DenoiseOptix.cpp`, ma è legata al denoise temporale e al suo contesto CUDA/OptiX: estrarla in un servizio riutilizzabile richiede lavoro e verifica delle convenzioni.
- Il percorso senza pass deve essere utilizzabile anche senza hardware NVIDIA compatibile. Scelta finale delle librerie dopo benchmark di qualità, latenza, memoria e valutazione delle dipendenze da distribuire; nessuna libreria aggiunta in questa fase di roadmap.

Riferimenti tecnici: [OpenCV DIS e preset qualità/velocità](https://docs.opencv.org/4.13.0/de/d4f/classcv_1_1DISOpticalFlow.html), [OpenCV Farneback](https://docs.opencv.org/4.13.0/dc/d6b/group__video__track.html) e [NVIDIA Optical Flow SDK e capacità hardware](https://docs.nvidia.com/video-technologies/optical-flow-sdk/nvofa-programming-guide/index.html). Per il filtro da pass, [VectorBlur di Nuke](https://learn.foundry.com/nuke/content/reference_guide/filter_nodes/vectorblur.html) è un riferimento per sorgenti e convenzioni, non una dipendenza proposta.

### Qualità temporale e prestazioni

- Stimare il movimento da immagini sorgente con una conversione di analisi HDR stabile e documentata, indipendente dal grade creativo e da grana/bloom. Non convertire l'immagine finale a 8 bit per applicare il blur: il formato di analisi è distinto dai pixel da elaborare.
- Valutare flussi nelle due direzioni e frame precedente/corrente/successivo secondo lo shutter; confidenza e occlusioni devono limitare scie e contaminazione dei bordi. Verificare trasparenze, riflessi, dettagli sottili, movimenti rapidi e cambi di illuminazione, senza promettere equivalenza con i vettori del renderer.
- Comportamento esplicito per inizio/fine sequenza, frame mancanti e stacchi di shot; non stimare un movimento attraverso un taglio. Da una sola immagine senza vettori non si può dedurre il movimento reale: indicare la stima non disponibile e lasciare il filtro senza contributo, senza sostituirlo silenziosamente con uno sfocato uniforme.
- Risultati riproducibili in seek, riproduzione inversa ed export: evitare che la qualità dipenda dall'ordine dei frame già visitati. Salvare/cacheare i flussi con sorgenti, frame, risoluzione, conversione di analisi, algoritmo e parametri come chiave, separandoli dal grade.
- Calcolare prima i flussi necessari al frame richiesto, senza analizzare obbligatoriamente tutta la sequenza all'apertura. Proxy per l'interazione e qualità finale controllata per l'export; limitare memoria e analisi in background.

**Apertura app:** caricare motori/DLL e creare le sessioni soltanto all'attivazione; nessun benchmark, modello o analisi al lancio vuoto. **Apertura progetto/sequenza:** a filtro spento non leggere i frame vicini o i pass per questa funzione. Con vettori forniti, costo del pass e dell'integrazione; con stima, lettura dei vicini, preparazione del motore e optical flow possono aumentare sensibilmente il tempo del primo frame elaborato, soprattutto CPU/4K. Cache valida e accelerazione possono ridurre il costo, da misurare senza garanzie di playback in tempo reale.

## Retime e slow motion approvati

Stato: approvati. Cambiare velocità e durata dello shot, con conversione degli fps e possibilità di generare frame intermedi mediante optical flow. Valutare il riuso del servizio di movimento e della cache del motion blur.

- Velocità costante, rallentamento/accelerazione, fermo immagine e curva di velocità con transizioni controllate. L'editor della mappa temporale fa parte di questa feature; l'animazione generale di tutti i filtri resta una proposta separata.
- Distinguere interpretazione degli fps sorgente, velocità, fps di uscita e durata risultante. Mostrare frame di uscita e tempo/frame sorgente; una modifica degli fps non deve alterare silenziosamente tutti gli altri parametri.
- Metodi selezionabili: frame più vicino/ripetizione, blending e optical flow, con anteprima del metodo e dei frame sintetizzati. Il blending può produrre immagini doppie: deve essere una scelta esplicita, non un ripiego invisibile dell'optical flow.
- Interpolare in un dominio colore definito, mantenendo precisione HDR e alpha corretto; verificare dettaglio, riflessi, trasparenze, occlusioni e movimento rapido. Non promettere di ricostruire dettagli mai visibili nei frame originali.
- Mappa temporale comune a beauty, AOV e maschere esterne. Per Cryptomatte non interpolare numericamente gli ID; valutare decodifica delle selezioni in copertura e relativo trasporto temporale. I motion vector devono essere coerenti con il retime: non riusare direttamente i vettori sorgente come se i tempi fossero invariati.
- Definire ordine e domini temporali di retime, denoise, Deflicker, motion blur e grana. I filtri temporali non devono prendere come adiacenti numeri di frame che appartengono a tempi sorgente diversi senza conversione; dichiarare quali elaborazioni precedono la sintesi dei frame.
- Gestire stacchi di shot, estremi del range e frame mancanti senza interpolare attraverso discontinuità non richieste. Se un metodo non è disponibile, segnalare lo stato incompleto; nessun downgrade silenzioso in export.
- Playback, seek, riproduzione inversa ed export devono usare la stessa mappa e produrre risultati indipendenti dall'ordine di visita. Salvare impostazioni e curva nel progetto e nello snapshot di ogni job.
- Cache di flussi e risultati con sorgenti, tempi frazionari, risoluzione, parametri, metodo e versione. Riusare flussi del motion blur soltanto se corrispondono realmente sorgenti, direzioni e convenzioni; nessun ricalcolo di tutta la sequenza obbligatorio all'apertura.

**Apertura app:** nessun motore di interpolazione o analizzatore inizializzato al lancio ordinario. **Apertura progetto/sequenza:** a retime disattivo non leggere frame aggiuntivi per questa feature. Se attivo, la semplice ripetizione ha costo contenuto; blending e optical flow richiedono vicini, preparazione e sintesi, potenzialmente costosi per il primo frame elaborato e in 4K. Misurare cold/warm cache, velocità variabile, seek casuale e qualità finale separatamente dai proxy.

## Rilevamento e navigazione degli stacchi approvati

Stato: approvati. Analizzare una sequenza e proporre segmenti/shot navigabili, riutilizzando i confini confermati per evitare elaborazioni temporali attraverso discontinuità.

- Analisi esplicita del range scelto, sensibilità, progresso, annullamento ed elenco dei candidati con salto al frame. Correzione manuale, aggiunta/rimozione di confini e distinzione tra proposta automatica e risultato confermato.
- Verificare flash, cambi di illuminazione, fade e movimenti rapidi; non assumere che una differenza ampia sia sempre un taglio. Il rilevamento non deve modificare automaticamente lo shot o la sua durata.
- Conservare confini e parametri nel progetto, ancorati al tempo/numero di frame sorgente. Con retime, convertire la posizione nel tempo di uscita; invalidare o segnalare risultati dopo cambi di sorgente/versione.
- Motion blur, retime, Deflicker e denoise temporale devono poter usare i confini compatibili. Non imporre analisi completa prima di attivare un filtro: le sue verifiche locali e lo stato di disponibilità restano necessari.
- Miniature dei segmenti caricate su richiesta e riutilizzate dalla cache; eventuale collegamento ai marker quando quella feature secondaria sarà disponibile.

**Apertura app:** nessun rilevatore o analisi automatica al lancio. **Apertura progetto/sequenza:** parsing dei segmenti già salvati; nuova analisi soltanto su comando, in background e con priorità al frame visualizzato. L'analisi di un range lungo può avere costo elevato di lettura/CPU e va misurata durante il playback.

## Miniature sulla timeline approvate

Stato: approvate. Filmstrip e anteprima durante navigazione/scrubbing, per riconoscere visivamente le parti dello shot.

- Mostrare miniature ai punti visibili della timeline e una preview vicino al cursore, con densità/qualità controllate e possibilità di disattivare la vista.
- Generare prima i punti effettivamente richiesti; evitare decodifica dell'intera sequenza per popolare la timeline. Riutilizzare frame/proxy disponibili e cache persistente, con limiti di memoria e I/O.
- Dare sempre priorità al frame principale e al playback. Aggiornamenti accorpati durante lo scrubbing e cancellazione delle richieste ormai fuori vista.
- Definire se la miniatura mostra la sorgente o il look corrente; indicare cache in aggiornamento ed evitare di ricostruire tutte le miniature a ogni trascinamento di un controllo.
- Numerazione coerente con retime e segmenti; riconoscere frame mancanti o non pronti. Salvare preferenze/layout nel progetto, mantenendo le immagini fuori dal documento ordinario.

**Apertura app:** nessuna miniatura dei media recenti decodificata al lancio vuoto. **Apertura progetto/sequenza:** mostrare prima il frame principale, poi generare in background le miniature visibili se il pannello è attivo. I/O, decodifica e upload aggiuntivi possono contendere risorse; verificare esplicitamente che non ritardino il primo frame o il playback.

## Visualizzazione degli AOV tecnici con priorità secondaria

Stato: approvata, con priorità secondaria. Estendere la visualizzazione RGB/grigia già disponibile per interpretare normali, profondità, motion vector e canali scalari.

- Normali signed rimappate per la lettura, profondità con range manuale e scala lineare/log dove valida, vettori con legenda di direzione e intensità; valori sorgente originali nell'inspector.
- Separare la mappatura di ispezione dai dati: non modificare il pass sorgente o applicargli implicitamente il grade del beauty. Gestire valori negativi, zero, infiniti e non validi in modo riconoscibile.
- Range automatico su richiesta, ricavabile dal frame scelto e poi mantenuto stabile; un'eventuale analisi di un range completo deve essere esplicita. Evitare riscalatura automatica diversa per ogni frame.
- Salvare nel progetto il pass e i parametri della visualizzazione. La lettura della profondità non introduce Depth Fog o Depth of Field, tuttora rinviati.

**Apertura app:** nessuna analisi dei pass o preparazione dei mapping prima dell'uso. **Apertura progetto/sequenza:** leggere soltanto il pass visualizzato quando necessario, preparare lo shader e applicare il mapping. Un range automatico richiesto aggiunge analisi, senza scansioni complete obbligatorie prima del primo frame.

## Export Cryptomatte approvato con priorità secondaria

Stato: approvato, con priorità secondaria rispetto a grade, maschere, progetto e consegne principali.

- Selezionare oggetti/materiali/asset o gruppi nominati e generare matte separate oppure beauty con alpha per ciascuna selezione.
- Supportare Cryptomatte interna o esterna, copertura antialias e scelta di alpha straight/premultiplied dove prevista dal formato.
- Naming configurabile con gestione di nomi file e collisioni; integrazione nella coda di consegne e nello stato salvato del progetto.
- Riusare beauty e canali crypto decodificati tra le selezioni, entro il budget di cache, evitando una decodifica completa indipendente per ogni oggetto.

**Apertura app:** nessun manifest letto al lancio vuoto. **Apertura progetto/sequenza:** leggere manifest/canali solo se necessari allo stato attivo; una lista di job preparati non deve decodificare automaticamente ogni selezione. Il costo delle molte estrazioni riguarda soprattutto l'esecuzione della consegna.

## Marker e annotazioni con priorità secondaria

Stato: approvati, da affrontare dopo i filtri, il grade e le funzioni principali di progetto/consegna.

- Marker su un frame o intervallo, testo e annotazioni grafiche, elenco navigabile e salto al frame.
- Salvare i dati nel progetto e mantenere l'ancoraggio ai numeri di frame quando si aggiorna o si cambia versione di una sequenza.
- Overlay di review e inclusione opzionale in immagini/filmati dedicati alla review. Gli export ordinari devono seguire una scelta esplicita di inclusione delle annotazioni.
- Nessuna generazione obbligatoria di miniature durante l'apertura.

**Apertura app:** nessun motore di anteprime dedicato al lancio ordinario. **Apertura progetto/sequenza:** piccolo costo di parsing dei marker e rendering degli overlay visibili; caricamento delle miniature solo quando richiesto dal pannello. Valutazioni da misurare anche con molti marker.

## Nuove proposte da valutare

Queste feature sono suggerimenti, non funzionalità già approvate. Le valutazioni di apertura assumono attivazione delle risorse solo quando necessarie.

| Feature | Utilità e limiti | Apertura app | Apertura sequenza |
|---|---|---|---|
| Defringe | Ridurre aloni cromatici verdi/viola sui contorni, utile per metalli e rifrazioni; colore bersaglio, tolleranza e protezione dei colori del prodotto. | Nessuna elaborazione se inattivo. | Analisi spaziale aggiuntiva se ripristinato attivo. |
| Blur gaussiano mascherato | Ammorbidire una zona o una maschera; raggio e intensità, gestione corretta dei bordi alpha. È uno sfocato uniforme, distinto dal Depth of Field rinviato. | Kernel e buffer solo all'uso. | Convoluzione del frame se attivo; costo crescente con raggio/risoluzione e algoritmo scelto. |
| Distorsione e aberrazione cromatica | Controlli ottici per match con riprese reali o finitura del look; definire crop e campionamento. | Shader e mappe soltanto quando attivi. | Ricampionamento aggiuntivo quando attivi; nessuna scansione della sequenza. |
| Maschere per luminanza e colore, gradienti | Selezioni locali senza pass dedicati, gradienti lineari/radiali e combinazione aggiungi/sottrai/interseca. Complemento alle sorgenti approvate. | Nessuna analisi anticipata. | Maschere procedurali leggere o selezioni da calcolare solo quando attive; feather e combinazioni aumentano il costo. |
| Preset e ricette riutilizzabili | Salvare e trasferire un sottoinsieme scelto di grade, filtri e maschere tra shot. Complemento al formato progetto approvato, senza sostituire accidentalmente le sorgenti dello shot destinazione. | Non scansionare intere librerie all'avvio. | Lettura del preset quando applicato; attivare effetti/maschere può aumentare il tempo del primo frame elaborato. |
| Snapshot di look e confronto | Memorizzare varianti di grade/filtri sullo stesso shot, confrontarle con wipe/toggle sfruttando il sistema A/B esistente. | Nessuna elaborazione di varianti inattive. | Una variante attiva può richiedere secondo processore/cache intermedia; caricarla solo quando richiesta. |
| Keyframe dei parametri | Animare intensità dei filtri, grade e maschere con interpolazione controllata; utile per transizioni. | Editor e strutture solo quando usati. | Piccolo costo di valutazione per frame; invalidazione della cache dipendente da tempo e parametri. |
| Export LUT e CDL del grade | Condividere correzioni con altre applicazioni, specificando dominio, spazi e trasformazioni incluse. Una LUT/CDL non rappresenta maschere, effetti spaziali, grana o l'intero grade in ogni caso. | Nessuna generazione al lancio. | Nessun lavoro durante l'apertura; campionamento o conversione solo all'export richiesto. |
| Pixel sampler persistenti | Punti di misura che seguono i frame per controllare bianchi, colore del prodotto e zone in ombra; lettura prima/dopo. Integrare l'inspector esistente. | Nessun campionamento senza punti attivi. | Poche letture sul frame corrente; eventuale readback GPU va evitato sul percorso critico di apertura. |
| Autosave e recupero sessione | Copie di recupero del progetto a intervalli e dopo modifiche significative; rotazione limitata e proposta di ripristino dopo un arresto inatteso. | Ricerca limitata ai metadati di recupero, se abilitata; non riaprire automaticamente tutti i media. | Nessuna nuova decodifica; serializzazione periodica e I/O in background possono contendere risorse e vanno misurati. |
| Ricollegamento assistito | Dopo lo spostamento di cartelle, trovare più dipendenze a partire da una nuova cartella radice e proporre corrispondenze da verificare. Estende il ricollegamento manuale del progetto. | Nessuna ricerca automatica delle sorgenti al lancio. | Ricerca su richiesta, in background; dischi di rete e cartelle grandi possono renderla lenta. |
| Raccolta delle dipendenze del progetto | Copiare in una cartella progetto e dipendenze necessarie: frame, maschere, LUT e config con le risorse referenziate. Mostrare spazio richiesto e possibilità di raccogliere soltanto un range. | Nessuna enumerazione o copia all'avvio. | Nessun costo nell'apertura normale; enumerazione, copia e verifiche solo quando richieste. |
| Tavole di contatto | Selezionare frame chiave e produrre una tavola con shot, frame e look per approvazione o documentazione. | Nessuna decodifica di miniature prima della richiesta. | Nessun costo nell'apertura ordinaria; letture/render aggiuntivi durante la generazione della tavola. |
| Audio di riferimento sincronizzato | Collegare un file audio al progetto con offset, volume e mute, sincronizzato a fps, frame e In/Out; utile per motion graphics e review a ritmo. Definire comportamento nei seek e nel playback inverso. | Dispositivo e decoder audio preparati solo quando la funzione è utilizzata. | Se audio attivo nel progetto, apertura/decodifica iniziale aggiuntiva; preparazione parallela al primo frame, con sync da verificare. |
| Controllo prima della consegna | Integrare report frame/QC esistenti con verifica delle dipendenze del progetto e riepilogo di frame mancanti, effetti non pronti e file illeggibili prima di esportare. | Nessuna verifica estesa al lancio. | Verifiche dei frame solo su richiesta o prima dell'export; nessuna scansione completa obbligatoria all'apertura dello shot. |
| Playlist di shot nel progetto | Organizzare più sequenze in una lista, passare allo shot successivo e riprodurre una selezione per review. Definire se grade/filtri sono per shot o condivisi esplicitamente. | Nessuna lettura anticipata di una libreria di shot. | Aprire prima lo shot attivo; prefetch degli altri solo opzionale e in background. Non scandire ogni sequenza prima del primo frame. |
| Proxy automatico durante il playback | In modalità opzionale, ridurre la risoluzione di preview se il playback non mantiene il target fps e tornare alla qualità selezionata in pausa; stato visibile e possibilità di bloccare la qualità. Export sempre a piena risoluzione. | Nessun benchmark della macchina al lancio. | Nessuna analisi preliminare obbligatoria: adattamento dalle misure durante l'uso. Ricambi di piano/cache possono creare ritardi e vanno limitati; verificare interazione con filtri temporali. |
| Ridimensionamento di qualità configurabile | Scelta del filtro di ricampionamento, dimensioni esatte e gestione degli highlight HDR e dei bordi alpha nelle consegne. Estendere il ridimensionamento già presente, evitando cambiamenti del look dipendenti dalla scala. | Nessuna inizializzazione dei kernel di export al lancio. | Nessun costo nell'apertura ordinaria; ricampionamento quando richiesto dalla preview o dalla consegna. Misurare costo e qualità per downscale e upscale. |
| Rimappatura dei canali | Assegnare R/G/B/A da canali o layer scelti, anche usando un canale scalare come alpha. Configurazione salvata nel progetto; mantenere distinto l'alpha di uscita dalle maschere dei filtri. | Nessuna enumerazione aggiuntiva prima dell'apertura di una sorgente richiesta. | Decodificare i canali necessari alla rimappatura attiva; nuovi layer o sorgenti esterne possono aggiungere letture. Il solo assegnamento dei canali già disponibili ha costo contenuto. |
| Sovrapposizione di frame di riferimento | Fissare un frame della stessa sequenza e sovrapporlo con opacità regolabile, per controllare movimento, allineamento e continuità. Strumento viewer di review, distinto dal confronto di versioni e dai filtri di export. | Nessun frame di riferimento decodificato al lancio vuoto. | Decodifica e texture del frame fissato quando richiesto o ripristinato; riusare la cache e dare priorità al frame corrente. |
| Export EXR multilayer e profili di compressione | Scegliere AOV/canali da conservare in un EXR multilayer o multipart, precisione e compressione; preservare i pass dati e Cryptomatte con opzioni senza perdita adatte. Definire quali layer sono elaborati e quali mantenuti come dati originali. Estensione dell'export immagini approvato. | Nessun writer preparato prima della consegna. | Nessuna decodifica aggiuntiva all'apertura soltanto per job preparati; lettura dei pass selezionati e compressione durante l'export. Gli EXR prodotti avranno tempi di lettura dipendenti dal profilo scelto. |
| Tracking per maschere e reframe | Selezionare una zona o un soggetto e seguire posizione/scala per mantenere un prodotto nel crop verticale o ancorare una correzione. Analisi esplicita di un range, correzioni manuali nei punti di perdita e stato salvato nel progetto; collegamento alla proposta keyframe. | Nessuna libreria di tracking inizializzata al lancio ordinario. | Curve già salvate hanno un costo di lettura/valutazione; nuova analisi solo su richiesta. Tracking e rilevamento delle perdite possono essere costosi, senza bloccare l'apertura per analizzare l'intero shot. |
| Lente e anteprima locale a piena risoluzione | Vista del dettaglio al 100% mentre il frame resta adattato alla finestra, confronto prima/dopo per denoise, sharpen e bordi alpha; opzionale preview dei filtri costosi su un'area. Elaborare anche il margine necessario al filtro, senza bordi artificiali. | Risorse della lente e buffer locali soltanto quando servono. | Riuso del frame completo se disponibile; con proxy attivo la lettura del dettaglio può richiedere la decodifica dell'intero frame se il formato/percorso non supporta ROI. Riduzione del costo dei filtri soltanto se implementati per area; filtri temporali richiedono vicini/margini. |
| Video di riferimento nel confronto A/B | Aprire un MP4/MOV per confrontare il render con montaggio, ripresa o consegna compressa, con offset e corrispondenza fps/timecode. Estendere i decoder/confronto esistenti con lettura video, controllando range colore e trasformazioni. | Decoder video di ingresso preparato solo quando serve; valutare il riuso dell'FFmpeg distribuito per export. | Il riferimento attivo aggiunge apertura, seek e decodifica; codec con dipendenze temporali possono richiedere frame prima del punto richiesto. Dare priorità al render e limitare cache/prefetch del video. |
| Match colore da riferimento | Usare un'immagine o frame di riferimento per proporre esposizione, bilanciamento e correzioni cromatiche modificabili del grade, eventualmente su aree selezionate. Applicare parametri fissi allo shot, evitando correzioni automatiche diverse per frame; illuminazioni/materiali differenti richiedono revisione manuale. | Nessun modello o motore di analisi all'avvio. | Lettura e analisi solo su comando; una volta accettati i parametri, costo del normale grade. Un riferimento solo per analisi non deve essere riletto a ogni apertura se il risultato è già salvato. |
| Export di progetti da riga di comando | Estendere l'apertura del progetto e il batch esistenti per eseguire job salvati senza interfaccia, con log/progresso e codici di uscita; utile per esportazioni notturne e automazione. Stesso risultato del viewer e dipendenze verificate. | Nessun servizio o processo aggiuntivo al lancio dell'interfaccia. | Nessuna analisi aggiuntiva nell'apertura normale; il comando di export carica progetto, media e motori necessari alla consegna, con gli stessi costi dei filtri attivi. |

Per il video di riferimento, la [documentazione FFmpeg sul seek](https://ffmpeg.org/ffmpeg.html#Main-options) descrive la possibile decodifica dal punto di seek precedente: motivo per misurare la latenza del frame richiesto, oltre al semplice tempo di apertura del file.

Per la raccolta delle dipendenze, un riferimento di workflow è [Project Manager di Premiere](https://helpx.adobe.com/uk/premiere/desktop/organize-media/create-projects/copy-project.html), che raccoglie i media utilizzati e crea un progetto collegato alle copie. La proposta per il player include anche maschere e dipendenze colore.

Per il ricampionamento, [OpenImageIO documenta filtri configurabili e compensazione degli highlight HDR](https://openimageio.readthedocs.io/en/latest/oiiotool.html#cmdoption-fit): riferimento tecnico per valutare qualità e aloni, senza vincolare il player a una nuova dipendenza.

Per i profili EXR, la [documentazione OpenEXR](https://openexr.com/en/latest/TechnicalIntroduction.html) distingue compressioni senza perdita e con perdita, con compromessi tra dimensione e costo di decodifica.

Texture e clarity sono già previste nel Color Grade. Dehaze può essere valutato come ulteriore modulo del grade, senza pass Z: nessuna analisi se spento, ma costo spaziale quando attivo. Non costituisce approvazione del Depth Fog rinviato.

## Altre proposte numerate da valutare

30 proposte ancora da valutare, con numerazione stabile per discuterle singolarmente. Le feature approvate sono nelle sezioni dedicate; mantenere i numeri delle altre senza rinumerarle. Le stime sono qualitative: il costo a funzione disattivata va comunque verificato, insieme a dimensione del programma e lavoro dell'interfaccia. I filtri di finitura devono usare le maschere comuni; le nuove sorgenti di maschera conservano il loro dominio dati, indipendente dal grade.

| Feature | Utilità e limiti | Apertura app | Apertura progetto o sequenza |
|---|---|---|---|
| 01 Halation | Alone caldo attorno alle alte luci per una finitura da pellicola, con colore, raggio e soglia. Estensione specifica rispetto al bloom/glare esistente, senza promettere una simulazione fisica completa. | Kernel solo all'attivazione. | Se attiva, convoluzioni del primo frame; riuso dei buffer del bloom soltanto se compatibili. |
| 04 Light wrap | Integrare un oggetto su un fondo reale portando parte della luce del fondo sui bordi. Dipendenza esplicita dal background di compositing e dall'alpha; non usare involontariamente il checker di verifica. | Motore e fondo caricati all'uso. | Se attivo, lettura del fondo e elaborazione dei bordi; una sequenza di fondo aggiunge I/O per frame. |
| 05 Edge extend RGB | Estendere colore valido sotto le aree trasparenti per ridurre bordi scuri nel ricampionamento/compositing. Alpha conservato; modalità coerenti con straight/premultiplied. | Buffer solo all'attivazione. | Elaborazione spaziale quando attiva; costo dipendente dal raggio e nessuna lettura di vicini temporali richiesta. |
| 06 Clone e ritocco locale | Eliminare un difetto del render con clone/patch da un'altra zona o frame. Area sorgente esplicita, feather e applicazione sul range; movimento da correggere manualmente o con tracking futuro. | Editor e motore caricati all'uso. | Se ripristinato attivo, lettura della patch ed elaborazione; una sorgente da altro frame richiede decodifica aggiuntiva. |
| 07 Corner pin e prospettiva | Trasformazione a quattro punti per allineare render, schermi o grafiche a una superficie. Estende le trasformazioni affini del reframe; non ricostruisce prospettive 3D nascoste. | Shader solo quando necessario. | Ricampionamento del frame attivo; nessuna analisi dell'intera sequenza. |
| 08 Displacement da mappa | Deformare l'immagine tramite canali scelti di una mappa o sequenza, con intensità e dominio definiti. Utile per rifrazioni grafiche o distorsioni controllate, con bordi e alpha gestiti. | Nessuna mappa caricata al lancio. | Lettura della mappa e ricampionamento quando attivo; cache separata e compensazione della risoluzione. |
| 09 Maschere disegnate | Forme Bézier e pennello per selezioni manuali senza AOV, con punti modificabili e feather. Animazione e tracking richiedono le rispettive feature ancora da valutare. | Editor/rasterizzatore solo all'uso. | Rasterizzazione delle forme attive; costo crescente con complessità, senza nuovi file per forme vettoriali. |
| 10 Maschere da profondità | Selezionare una fascia di Z per grade o filtri, con transizioni morbide e gestione di valori non validi. È una selezione tramite dati, senza introdurre Depth Fog o Depth of Field. | Nessun pass Z letto al lancio. | Decodifica del pass richiesto e calcolo della copertura quando la maschera è attiva. |
| 11 Maschere da orientamento delle normali | Correggere superfici rivolte verso una direzione, con tolleranza angolare. Specificare spazio world/camera e normalizzazione; non equivale a ricalcolare l'illuminazione fisica. | Nessuna analisi delle normali al lancio. | Lettura del pass e selezione per pixel quando attiva; riuso dei dati già presenti. |
| 12 Maschere condivise collegate | Nominare una maschera e collegarla a più filtri, aggiornandola una volta sola; distinguere collegamento da copia indipendente. Estende il riuso della cache con una relazione esplicita nell'interfaccia. | Nessuna sorgente da aprire anticipatamente. | Lettura dei collegamenti nel progetto; una sola elaborazione riutilizzabile, salvo parametri locali diversi. |
| 13 Stabilizzazione dello shot | Ridurre vibrazioni globali della camera con analisi del movimento e crop controllato. Distinta dal tracking di un singolo soggetto; parallax e deformazioni richiedono limiti dichiarati. | Motore caricato solo all'uso. | Analisi del range su richiesta; al ripristino usare le trasformazioni salvate, con ricampionamento del primo frame. |
| 14 QC dei frame duplicati o congelati | Segnalare frame visivamente ripetuti inattesi, confrontando i vicini e distinguendo hold intenzionali. Analisi degli originali, con tolleranza e report navigabile. | Nessun confronto al lancio. | Analisi su comando; non bloccare l'apertura per controllare l'intero range. |
| 15 Riparazione dei frame mancanti | Creare sostituti da vicini o optical flow per preview/consegna, identificandoli come sintetici. Originali conservati; vietata interpolazione automatica attraverso tagli senza scelta esplicita. | Nessun generatore avviato al lancio. | Se il frame richiesto manca e la riparazione è attiva, lettura dei vicini e sintesi possono essere costose. |
| 17 Confronto di tre o più versioni | Mosaico sincronizzato con zoom e frame comuni, utile per varianti di luce/materiale. Limite delle viste simultanee e qualità esplicita per non saturare memoria/GPU. | Nessuna versione precaricata. | Se ripristinato attivo, decodifiche e texture multiple; prioritizzare la vista principale. |
| 18 Color management indipendente in A/B | Interpretare correttamente un render lineare e un riferimento già display-referred, convergendo allo stesso display. Il confronto con pipeline comune resta disponibile. | Processori aggiuntivi solo quando servono. | Due processori se attivi; possibile preparazione extra, senza rilettura dei pixel già decodificati per soli cambi colore. |
| 19 Report delle differenze tra versioni | Elenco dei frame cambiati e metriche/tolleranze per regioni scelte, con salto al frame. Estensione quantitativa del difference viewer; richiede allineamento di tempi e spazi colore. | Nessun confronto globale al lancio. | Doppia lettura e analisi del range solo su comando; conservare risultati con chiavi valide. |
| 20 Verifica della ricostruzione beauty/AOV | Residuo tra beauty e composito dei pass per trovare layer mancanti o pesi sbagliati. Definire convenzioni del renderer e soglie; non assumere che ogni beauty sia una semplice somma. | Nessun pass aggiuntivo prima della richiesta. | Se attiva, leggere beauty/pass necessari e calcolare residuo; analisi dell'intero shot opzionale. |
| 21 Analisi dei metadati sullo shot | Grafici di tempo di render, sample count e altri campi disponibili, con individuazione di outlier. Estende il pannello del singolo header; supporto dipendente dai metadati effettivi del renderer. | Nessuna lettura dei metadati delle sequenze recenti. | Lettura degli header del range su richiesta; risultati cacheabili, senza decodificare necessariamente tutti i pixel. |
| 22 Viewer panoramico 360 | Esplorare una sequenza equirettangolare con orientamento e campo visivo, mantenendo accesso al frame sorgente. Proiezione soltanto di review nella prima versione proposta. | Shader panoramico solo all'uso. | Preparazione del mapping e campionamento del frame disponibile; nessun frame vicino necessario. |
| 23 Review stereoscopica | Coppia sinistra/destra sincronizzata, side by side o anaglifo per verificare render stereo. L'anaglifo altera la lettura dei colori: usarlo come controllo di profondità relativo. | Nessuna seconda sorgente aperta prima dell'uso. | Se attiva, seconda decodifica/texture e composito; allineamento di numerazione e risoluzione esplicito. |
| 24 Visualizzazione HDR nativa sul monitor | Output display HDR ad alta precisione con luminanza di riferimento e gestione monitor SDR/HDR. Richiede capacità reali della catena Windows/GPU/monitor e possibile revisione del backend di presentazione attuale. | In modalità HDR salvata, verifica display e inizializzazione possono aumentare l'avvio: eccezione da misurare, non promessa di costo nullo. | Preparazione della presentazione e dei processori può aggiungere latenza; nessuna analisi dell'intera sequenza necessaria. |
| 25 Soft proof e avviso fuori gamut | Simulare un target di consegna e indicare colori fuori dal gamut scelto, prima che vengano tagliati. Distinto da zebra/clipping; definire spazio e punto della pipeline, includendo eventuale compressione gamut. | Processore di proof soltanto all'uso. | Se attivo, processore/mapping e overlay del primo frame; nessuna scansione dello shot. |
| 27 Slate iniziale e finale | Cartelli dedicati con shot, versione, autore, note e logo nei filmati di review. Estende il burn-in con frame aggiunti, durata e timecode sorgente/uscita distinguibili. | Nessun logo o template letto anticipatamente. | Nessuna elaborazione solo per job preparati; costo di risorse e generazione alla preview/export. |
| 28 Verifica del file esportato | Riaprire il risultato per controllare conteggio/durata, alpha dove previsto, tag colore e differenza dalla renderizzazione di riferimento. Metriche tenendo conto della compressione; estende il controllo prima della consegna con un controllo successivo. | Nessun decoder di verifica avviato al lancio. | Nessuna analisi nell'apertura normale; decodifica/analisi dopo l'export su scelta esplicita. |
| 29 Metadati e tracciabilità della consegna | File sidecar con sorgenti, versione, impostazioni effettive, color management e frame sintetici. Hash degli output opzionali; separato dal progetto di lavoro e adatto ad accompagnare la consegna. | Nessuna lettura/hash dei media all'avvio. | Nessun costo per aprire una sequenza; serializzazione e hash eventuali alla consegna, senza riaprire tutti gli originali. |
| 30 Scambio editoriale OTIO EDL | Import/export di ordine degli shot, range e tempi con applicazioni di montaggio, collegando le sequenze. Estende la playlist proposta; supporto dipendente da formato/adattatore, senza equivalenza del grade o degli effetti tra app. | Modulo di scambio caricato solo sul comando. | Parsing della timeline importata e apertura dello shot attivo; non decodificare tutti gli shot per mostrare il primo. |
| 32 Scorciatoie personalizzabili | Rimappare comandi e salvare profili, con ricerca e gestione dei conflitti. Estensione della palette e delle scorciatoie già esistenti. | Piccolo parsing del profilo attivo e registrazione dei comandi, da misurare. | Nessuna nuova lettura delle immagini. |
| 33 Layout di lavoro salvabili | Preset di pannelli per grading, review, AOV ed export, con reset e adattamento alla risoluzione del monitor. Estende la conservazione del singolo layout nel progetto. | Parsing del layout attivo; nessun caricamento delle risorse di pannelli inattivi. | Aprire scopes o strumenti tramite un layout può attivare i loro costi: valutare il layout realmente ripristinato. |
| 34 Inspector delle prestazioni | Mostrare tempi di lettura, decodifica, filtri, upload GPU e stato della cache per capire il collo di bottiglia. Estende i benchmark di sviluppo con uno strumento utente, senza profiling pesante permanente. | Raccolta dettagliata solo quando abilitata. | Strumentazione attiva e readback delle misure possono incidere; misurare l'overhead e usare campionamento contenuto. |
| 35 Supporto a plugin OpenFX | Ospitare effetti di terzi, distinto dalla DLL Bloom proprietaria già integrata. Feature ampia: API, domini colore, tile, GPU, threading, licenze e compatibilità da progettare; non assumere che ogni plugin funzioni. | Inventario memorizzato, scansione esplicita e caricamento degli effetti solo all'uso; nessuna scansione/caricamento di tutti i plugin al lancio. | Un plugin attivo nel progetto può aggiungere inizializzazione, dipendenze ed elaborazione pesanti, con stato di disponibilità visibile. |

Per i filtri di compositing, [LightWrap](https://learn.foundry.com/nuke/content/reference_guide/draw_nodes/lightwrap.html) e [EdgeExtend](https://learn.foundry.com/nuke/13.0/content/reference_guide/filter_nodes/edgeextend.html) di Foundry descrivono rispettivamente luce del fondo sui bordi e propagazione del colore oltre il contorno. Sono riferimenti di comportamento per le proposte 04 e 05.

Per la stabilizzazione, [OpenCV offre un modulo dedicato](https://docs.opencv.org/4.13.0/d5/d50/group__videostab.html): candidato da valutare insieme al motore optical flow, senza assumerlo incluso nei moduli già necessari.

La proposta HDR richiede uno studio del backend: [Microsoft documenta capacità del display e presentazione ad alta precisione](https://learn.microsoft.com/en-us/windows/win32/direct3darticles/high-dynamic-range). Avere EXR float, trasformazioni PQ o video HDR non garantisce da solo output HDR nativo nella finestra del player.

[OpenTimelineIO](https://github.com/AcademySoftwareFoundation/OpenTimelineIO) rappresenta montaggio, tempi e riferimenti ai media; non contiene automaticamente i render né riproduce ogni effetto dell'app. [OpenFX](https://github.com/AcademySoftwareFoundation/openfx) definisce un'API per effetti: il supporto nel player richiede un host dedicato e una selezione verificata dei plugin.

## Ordine di lavoro proposto

1. Definire pipeline, domini colore, contratto delle maschere, coordinate del reframe, stato serializzabile del progetto e misure di apertura. Stabilire già il contratto del movimento e della cache; confrontare i motori optical flow su casi rappresentativi prima di scegliere la dipendenza.
2. Aggiungere presto selettore di sfondo e reframe interattivo, entrambi prioritari; impostare Undo/Redo e prima versione di Salva/Apri progetto sullo stato esistente, così i nuovi controlli entrano in entrambi i sistemi man mano implementati.
3. Implementare maschere comuni e nucleo del Color Grade: bilanciamento, tono, curve, saturazione, Color Mixer e ruote.
4. Aggiungere Sharpen, Defirefly e Debanding, verificando alpha, HDR e stabilità sulle sequenze.
5. Aggiungere Vignettatura e Grana; completare colore selettivo, texture/clarity e interazione del grade.
6. Fatto: cache persistente, export di sequenze immagini con ripresa, coda di consegne multiple, Deflicker, dithering finale, export GIF/APNG/WebP animati nelle consegne e miniature timeline, ciascuno in prima versione. Restano aperti la maschera di misura del Deflicker, la stima del peso dei file animati e le misure hit/miss sistematiche a ogni integrazione.
7. Fatto: rilevamento/navigazione degli stacchi con confini integrati nei filtri temporali, e motion blur con vettori forniti o stima del movimento senza pass. Restano retime e slow motion, da costruire sulle stesse maschere e sulla cache comune, con l'eventuale uso di NVIDIA Optical Flow per il motion blur e le miniature dei segmenti degli stacchi. Confrontare qualità/tempi dei motori, seek e playback inverso; lo stadio di benchmark della prima fase può procedere prima dei filtri completi.
8. Aggiungere visualizzazione degli AOV tecnici, export multiplo Cryptomatte, marker e annotazioni dopo le funzioni principali, rispettando la priorità secondaria assegnata.
9. Valutare autosave, preset riutilizzabili, snapshot e le altre nuove proposte in base ai benefici e alle misure di apertura. Tracking e le nuove estensioni non diventano approvati solo perché sfruttano il lavoro sul movimento.

Ogni incremento deve riportare le modifiche ai tempi di avvio e apertura, a filtri spenti e attivi, insieme a coerenza di playback/export e consumo di memoria.

## Undo/Redo implementato — 8 ottobre 2026

Cronologia di 100 azioni, Ctrl+Z e Ctrl+Shift+Z/Ctrl+Y, comandi nel menu. Un trascinamento produce una sola azione; nuove modifiche eliminano il ramo redo. Ripristina colore/LUT, filtri, guide/maschere e stack AOV, conservando soltanto parametri e riferimenti condivisi alle sorgenti. Nuova sequenza azzera la cronologia; export e apertura la sospendono. Test di coalescenza, limite, annullamento del trascinamento, invalidazione redo e stato filtri superati. Build Release e suite GPU/Defirefly superate. Hook `SP_TEST_HISTORY=1` verifica il ripristino effettivo di esposizione, filtri e stack nell'app. Nessuna copia di frame o inizializzazione di motori aggiuntivi all'avvio.

## Progetti implementati — 8 ottobre 2026

Formato `.lbsp` v1, YAML UTF-8, menu Apri progetto/Salva progetto come e scorciatoie Ctrl+Alt+O/Ctrl+Shift+S. Apribile anche da riga di comando e trascinamento. Salva sorgenti e riferimenti esterni, parametri e attivazione filtri, OCIO/LUT, Cryptomatte, stack, confronto B, viewer/sfondo, frame, fps e range. Percorsi relativi quando sullo stesso volume. Salvataggio temporaneo seguito da sostituzione atomica; nessuna associazione Windows installata.

Dipendenze, versione, parametri e spazi colore controllati prima di sostituire la sequenza; dipendenze mancanti bloccano l'apertura con un messaggio. Nessun download automatico. I frame vengono ritrovati dalla sequenza su disco: il progetto non incorpora i media o una copia congelata dell'elenco. Cronologia Undo/Redo azzerata alla riapertura. Test applicativo: roundtrip esatto di filtri/stack, trasferimento della cartella, versione/parametro non validi, dipendenza mancante, protezione da salvataggio sopra i media.

Nessun progetto o dipendenza viene letto durante un avvio ordinario. Aprire un progetto comporta parsing, scansione delle sequenze e lettura degli header delle dipendenze, quindi può richiedere tempo su rete/cloud; il preflight è sincrono in questa prima versione. Non è ancora disponibile un'interfaccia di relink. Nessun nuovo benchmark a cache fredda: build Release e test funzionali superati.

## Primo modulo grade implementato - 8 ottobre 2026

Contrasto con pivot, ombre/alte luci, neri/bianchi, saturazione e vibrance; attivazione, bypass e reset. Parametri nelle preferenze (inizialmente spento), nei progetti e in Undo/Redo. Opera sui valori RGB straight nello spazio scene_linear della config, prima di esposizione/LUT/vista OCIO, dopo il composito AOV. Richiede OCIO e ruolo scene_linear; altrimenti viene indicato il bypass. Alpha e B invariati. Le zone tonali sono moltiplicazioni di esposizione pesate in stop; non ricostruiscono valori gia tagliati nel file. Contrasto con potenza con segno, senza clamp HDR intermedio. Vibrance privilegia colori poco saturi; nessun riconoscimento specifico degli incarnati.

Pesi di luminanza derivati dalla conversione OCIO dello spazio di lavoro a Rec.2020 lineare; per config personalizzate prive di conversione/interchange si usano i coefficienti predefiniti della config. Nessuna assunzione Rec.709 per ACEScg. Test GPU su pivot, ordine conversione/grade/vista, saturazione, vibrance, zone HDR, alpha e primarie ACEScg; test ProRes sul risultato effettivo e indipendenza dal proxy, roundtrip nel progetto.

Uniformi aggiornate per i cursori, senza nuove decodifiche o buffer intermedi. Conversione/programma aggiuntivi preparati solo all'attivazione, nello shader della vista. Non eseguito un benchmark completo a cache fredda. Curve, mixer e ruote sono stati aggiunti negli incrementi descritti sotto. Bilanciamento del bianco, colore selettivo e texture/clarity sono stati aggiunti il 9 ottobre, come descritto sotto.

## Export immagini implementato - 8 ottobre 2026

Menu **Esporta sequenza immagini**, Ctrl+Shift+E: PNG e TIFF a 16 bit interi, OpenEXR half e float, cartella/prefisso, range dei numeri sorgenti, numerazione originale o progressiva e padding. I buchi della sequenza vengono rispettati. RGB a piena risoluzione indipendente dal proxy; alpha opzionale, straight oppure premoltiplicato (PNG sempre straight). Senza alpha, composizione su nero. Codifica di un frame alla volta in un worker, avanzamento e annullamento dopo il file in corso.

- **Output display:** grade, OCIO/LUT e finitura applicati. PNG/TIFF limitano i valori a 0..1; EXR mantiene i valori float. Sfondo viewer, canale di ispezione e diagnostiche dei filtri esclusi.
- **Output lineare, solo EXR:** conversione allo spazio scene_linear della config, filtri sorgente/composito AOV, grade ed esposizione. Esclusi LUT, vista, gamma e tutta la finitura display. Richiede OCIO e ruolo scene_linear.
- **Precisione:** lettura nativa F32 per EXR RGB/AOV/Y float, TIFF float e HDR; upload, proxy e filtri conservano il formato. I file half restano half. La ricostruzione dei vecchi EXR Y/RY/BY con crominanza mantiene il lettore OpenEXR half esistente. EXR float conserva valori negativi e superiori a 65504; export half rifiuta un overflow finito anziché convertirlo in infinito. Attributo EXR alphaAssociation riconosciuto anche alla riapertura.
- **File:** controllo preventivo su tutti i nomi, protezione di sorgenti e destinazioni esistenti, pubblicazione del singolo file completo senza sovrascrittura. Dopo errore/annullamento restano i frame completati, il temporaneo viene eliminato. Ripresa manuale selezionando il range mancante; riconoscimento automatico dei parziali ancora da implementare.

Metadati descrittivi della pipeline nei file; non viene incorporato un profilo ICC equivalente a una vista OCIO arbitraria. Il software che riceve gli EXR deve usare lo spazio di lavoro indicato. Questo incremento non applica crop, resize, burn-in o sfondo alla sequenza immagini. Nessun export multicanale/AOV separato.

**Verifiche:** build Release, quattro suite CTest (GPU, Defirefly, cronologia, writer) e test applicativi immagini, progetti e ProRes superati. Coperti precisione reale dei quattro formati, EXR FLOAT a 70000, luminanza Y con alpha, AOV misti half/float e overscan, alpha alla riapertura, grade, proxy, numerazione con buchi, annullamento, collisioni e protezione sorgenti. Dialogo italiano verificato visivamente.

**Costi:** nessun buffer di export allocato all'avvio. Durante la consegna, capture RGBA32F (circa 32 MiB HD / 127 MiB 4K), readback CPU e buffer temporanei dell'encoder; vengono rilasciati al termine. Il readback GPU resta sincrono, la codifica passa al worker. I sorgenti F32 richiedono 16 byte/pixel in cache contro gli 8 dei sorgenti half; il budget esistente continua a contare i byte effettivi. Nessun nuovo benchmark completo a cache fredda.


## Curve del grade implementate - 8 ottobre 2026

Curve master e R/G/B a punti (2..9), inserimento con doppio clic, trascinamento, rimozione dei punti interni con clic destro e coordinate numeriche. Interpolazione cubica Hermite monotona per tratto, senza overshoot; master prima dei canali. Scala log scene-linear con 18% a 0.125 e 45.9 a 1; pendenze degli estremi prolungate nel dominio log per negativi e HDR. Protezione estrema a esponente 120 per evitare overflow float; nessun clamp a 0..1. Curve neutre bypassate esattamente.

Quattro zone parametriche in EV con tre confini regolabili, transizioni morbide e nessuna analisi per frame. Attivazione/reset modulo e reset singola curva, pannello filtri ampliato. Condivisione del motore tra viewer ed export lineare/display, Undo/Redo e progetti; campi aggiuntivi opzionali nel formato v1. Punti disordinati e confini non validi rifiutati all'apertura del progetto. Coefficienti ricostruiti solo quando cambiano i punti, uniformi nello shader esistente: nessuna texture o nuova lettura dei media. Build Release, test GPU su interpolazione/HDR/alpha, cronologia e roundtrip progetto superati; nessun nuovo benchmark a cache fredda.

Color Mixer e ruote implementati nei moduli successivi. Bilanciamento del bianco, colore selettivo, texture/clarity e maschere comuni aggiunti negli incrementi del 9 ottobre.


## Color Mixer implementato - 8 ottobre 2026

Otto famiglie (rosso, arancione, giallo, verde, acquamarina, blu, viola, magenta), con tinta +/-60 gradi, saturazione +/-100%, luminanza +/-2 EV, semiampiezza e morbidezza. Selezione circolare continua al confine rosso/magenta; intervalli sovrapposti con contributi additivi, limitati complessivamente a +/-60 gradi, +/-100% e +/-2 EV. Le famiglie neutre non attenuano quelle modificate e attraversare lo zero non causa salti. La tinta segue le componenti dello spazio RGB di lavoro, non un profilo percettivo fotografico universale.

Tinta e saturazione preservano la luminanza OCIO mediante compensazione sul neutro; possono produrre componenti negative fuori gamut, mantenute in float. Guadagno luminoso in EV, protezione progressiva dei quasi neutri e bypass dei pixel con luminanza non positiva. Opera dopo le curve, prima della vista/LUT, sul composito finale. Attivazione/reset modulo e singola famiglia; stessi parametri per Undo/Redo, preferenze, progetti ed export. Nessun nuovo buffer, decodifica o analisi temporale. Test GPU su selezione, wrap, neutri, luminanza, alpha e HDR, con verifiche applicative su progetti/export. Nessun benchmark a cache fredda aggiuntivo.


## Ruote colore implementate - 8 ottobre 2026

Quattro ruote: globale, ombre, mezzitoni e alte luci. Selettore della ruota, disco trascinabile, tinta numerica in gradi, intensita cromatica e luminanza +/-2 EV; doppio clic per azzerare la tinta, reset per ruota e per modulo. Balance +/-4 EV sposta i pesi tonali, blending 0.25..4 EV regola le transizioni intorno a -2/+2 stop rispetto al grigio 18%. I tre pesi tonali sommano a uno; la ruota globale si aggiunge alle correzioni tonali.

Tinte proporzionali alla luminanza positiva, compensate con i coefficienti dello spazio OCIO per conservarla; guadagno luminoso separato in EV. Il nero resta nero, componenti fuori gamut negative/HDR restano float; con luminanza non positiva si applica solo il guadagno EV. Sono ruote di tinta/luminanza, non una simulazione di lift/gamma/gain o di sviluppo RAW. Ordine: tono/saturazione -> curve -> mixer -> ruote -> esposizione/LUT/vista OCIO -> finitura.

Nessun nuovo passaggio GPU, buffer o lettura di file; grafica del selettore solo a pannello aperto. Parametri e attivazioni in preferenze/progetti e Undo/Redo; il grade globale continua a partire spento fuori dai progetti. Build Release, suite GPU/cronologia e test applicativi progetti/export superati. Coperti neutro, wrap 0/360, pesi e balance, HDR/negativi, alpha, combinazione dei tre moduli, indipendenza dal proxy e output display/lineare. Pannelli italiani di curve, mixer e ruote verificati visivamente. Nessun benchmark completo a cache fredda aggiuntivo; non si dichiara completato tutto il Color Grade avanzato.


## Bilanciamento del bianco implementato - 9 ottobre 2026

Temperatura caldo/freddo e tinta verde/magenta relative allo spazio RGB scene-linear OCIO, guadagni RGB fini, attivazione/reset. Nessuna scala Kelvin inventata per render privi di metadati fotografici. Il contagocce campiona un'area di A/composito prima del grade, ponderata per alpha, con raggio in pixel sorgenti; esclude vista, LUT, gamma ed esposizione. Campioni non finiti, trasparenti, non positivi o con guadagni estremi sono rifiutati. La correzione neutralizza i tre canali conservando la luminanza del campione. Esc annulla; durante export non si campiona.

Parametri in preferenze, Undo/Redo e progetti. Moltiplicazione float prima del tono, senza clamp HDR/negativi e senza modificare alpha. Nessun buffer aggiuntivo durante il normale playback; solo il click sul contagocce richiede conversione e readback float del frame/proxy corrente (costo proporzionale alla risoluzione). Build Release, test GPU e test applicativo del contagocce/serializzazione superati. Nessun benchmark completo a cache fredda.


## Colore selettivo implementato - 9 ottobre 2026

Campionamento di un'area del frame A/composito e selezione indipendente con centro/intervallo di tinta, saturazione e luminanza (EV relativi al 18%), morbidezza, correzione H/S/EV e reset. La selezione legge RGB scene-linear originali prima del grade, mentre la correzione si applica al risultato del grade: cambiare una correzione non sposta il colore selezionato. Tinta circolare senza stacco sul rosso, grigi selezionabili tramite saturazione/luminanza. La luminanza non positiva non viene selezionata. Anteprima della copertura solo nel viewer, esclusa da scopes, catture ed export; alpha originale conservato.

Condivide contagocce, storia, progetti e shader delle altre correzioni. Nessun nuovo buffer o analisi temporale; readback solo al campionamento esplicito. Build Release, test GPU su selezione/esclusione, alpha e anteprima esclusa dall'export, roundtrip progetti superati. Prima versione: una selezione cromatica per grade, non una lista di nodi locali. Nessun benchmark completo a cache fredda.


## Texture e clarity implementate - 9 ottobre 2026

Due scale indipendenti di contrasto locale della luminanza scene-linear: texture 1..8 pixel sorgenti, clarity 8..128; intensita -1..2 (negativa per ammorbidire), protezione aloni e reset separati. Kernel a due corone, pesi bilaterali in log-luminanza e alpha; vicini trasparenti esclusi, luminosita non positiva conservata. A protezione massima il risultato resta entro gli estremi del vicinato; guadagni estremi limitati a +/-4 EV per scala. Il colore viene moltiplicato uniformemente, alpha invariato.

Operano prima delle correzioni puntuali, dopo la conversione scene-linear. La selezione cromatica resta ancorata al campione originale. Raggi indipendenti da zoom/proxy; export sempre a piena risoluzione, mentre una preview ridotta puo perdere dettaglio subpixel. Implementazione nello shader esistente: nessun buffer intermedio, ma 16 letture di vicinato/conversioni per scala attiva. Costo nullo di campionamento quando spenti; non sono LUT esportabili. Parametri in progetti e Undo/Redo. Build Release, test GPU su campi piatti, contrasto, aloni, ammorbidimento, negativi/alpha; roundtrip progetti e ProRes con proxy superati. Nessun benchmark completo a cache fredda.


## Maschere comuni implementate - 9 ottobre 2026

Pannello Maschere filtri con destinazione indipendente per Grade (correzioni puntuali), Texture, Clarity, Sharpen, Debanding, Vignettatura, Grana, Defirefly, Denoise e Bloom. Sorgenti: alpha/luma della sequenza principale o AOV scelto, alpha/luma di sequenza esterna, Cryptomatte interno/esterno con selezione da manifest o ID esadecimali. La selezione Cryptomatte del filtro non sostituisce l'alpha originale e resta indipendente dall'isolamento nel viewer.

Livelli nero/bianco, gamma, intensita, inversione, feather e dilatazione/erosione; anteprima della copertura solo nel viewer. Luma calcolata sui dati RGB grezzi con pesi Rec.709, senza OCIO/look; HDR normalizzato con i livelli impostati. Feather a box separabile e morfologia quadrata, raggi in pixel della sorgente maschera. Risoluzioni diverse ricampionate sulle coordinate normalizzate. Sequenze esterne abbinate esclusivamente per numero di frame: nessun offset o ripiego per posizione, anche per un file singolo numerato. Dati assenti/invalidi danno copertura zero anche con inversione, con avviso nel pannello.

Copertura applicata miscelando RGB prima/dopo ciascun filtro, conservando alpha. La maschera Grade riguarda le correzioni puntuali; Texture e Clarity hanno le proprie destinazioni. La maschera comune Bloom miscela il risultato; il pannello Bloom preesistente conserva la selezione delle sorgenti luminose. Corretto anche il suo caso di maschera assente e invertita. Con maschere CPU attive, feedback Bloom attraverso la normale cache invece del percorso rapido dedicato.

Parametri e sorgenti in preferenze, Undo/Redo e progetti; percorsi relativi nel progetto, riapertura consentita se manca solo una maschera (copertura zero). Cache dipendente da sorgente/selezione/controlli, con invalidazione al cambiamento dei file e pulsante Ricarica. I layer/gruppi EXR selezionati vengono verificati sui singoli frame: un gruppo assente resta a copertura zero; se manca il primo file configurato, i metadati vengono ricavati da un frame disponibile. Nessuna lettura o watcher per maschere non utilizzate; quelle attive richiedono decodifica/copertura CPU e texture GPU, con riuso delle selezioni identiche. Un thread di osservazione per cartella attiva, esclusa la modalita batch. Vignettatura e grana usano ora due passaggi separati per consentire maschere indipendenti. Denoise/Bloom calcolano il filtro anche fuori dalla selezione: una maschera non garantisce accelerazione.

Verifiche: build Release, cinque suite CTest (GPU, Defirefly, history, scrittura immagini, maschere CPU), test applicativi di progetti/contagocce, immagini PNG/TIFF/EXR e ProRes. Test dedicati alle maschere su copertura zero/parziale/completa, alpha, Cryptomatte interno/esterno, frame mancanti/inversione, numerazione, risoluzioni diverse, Defirefly, Bloom, preview esclusa dall'export, proxy e progetti con percorsi relativi. Pannello italiano controllato visivamente. Non eseguito un benchmark completo a cache fredda; l'integrazione delle maschere Denoise con tutti i backend non e stata verificata sul runtime dei singoli motori.

Limiti della prima versione: una maschera per tipo di filtro condivisa tra le sue istanze AOV, nessuna lista di correzioni locali, nessun offset delle sequenze maschera. I filtri di grade/finitura rimangono sul composito finale; il campionamento dei contagocce avviene sul frame/proxy corrente. Restano aperti layout/interazione avanzata, scopes della sola selezione e misure prestazionali sistematiche.


## Pannello grade ridimensionabile - 9 ottobre 2026

Bordo sinistro trascinabile, larghezza ricordata nelle preferenze e doppio clic per ripristinare 420 pixel logici. Schede Grade, Finitura, Maschere, Denoise e Bloom con contenuto scorrevole e barra delle schede sempre accessibile. Curve fino a 420 pixel e ruote fino a 300 pixel; campi numerici dedicati accanto agli slider dei moduli avanzati, con Ctrl+clic per digitare. Build Release e pannello italiano verificati con cattura del viewer. Nessuna modifica alla matematica del grade.


## Reframe interattivo - 9 ottobre 2026

Pulsante Reframe con editor della sorgente: otto maniglie per crop simmetrico rispetto al centro, trascinamento interno per spostare e maniglia circolare per ruotare. Guide dei terzi e oscuramento fuori crop; rapporto libero o preset 16:9, 9:16, 1:1, 4:3 e 2.39:1. Campi numerici per centro, dimensioni crop, scala contenuto e rotazione; risoluzione di uscita automatica o esplicita e bordi trasparenti, neri o estesi. Esc annulla il drag, tasto centrale/rotella navigano. Anteprima di uscita e geometria esportata distinte dallo zoom del viewer. Pixel inspector/contagocce riportano coordinate sorgente.

Trasformazione GPU dopo grade, filtri, maschere e vignettatura: tutti restano ancorati alla sorgente. Ricampionamento bilineare con pesatura RGB premoltiplicata per evitare colori nascosti ai bordi alpha; valori HDR/negativi conservati. Float intermedi solo quando il reframe viene usato. Catture, immagini display/lineari e filmati usano la stessa matrice, a piena risoluzione durante export. Parametri in Undo/Redo e progetto; reset su nuova sequenza ordinaria, mantenuti nelle conversioni batch. Limite di uscita: 16384 pixel per asse e 64 megapixel.

Prima versione: il confronto A/B e le anteprime di selezione restano nelle coordinate originali; il reframe continua ad applicarsi alla consegna. Nessun keyframe/tracking; riduzione con bilineare, senza kernel antialias multiscala dedicato. Build Release, cinque suite CTest, test applicativi di progetti e test_reframe.py: crop/rotazione, bordi, HDR/alpha, interpolazione senza contaminazione RGB, EXR lineare/display e ProRes 4444, indipendenza dal proxy. Pannello e maniglie verificati visivamente.


## Doppio schermo - 9 ottobre 2026

Pulsante nella barra superiore: video a schermo intero sul monitor principale, controlli sul secondo come richiesto. Menu adiacente per scegliere i monitor, scambiarli e mostrare solo l'immagine. Scelte dei dispositivi ricordate nelle preferenze; attivazione sempre esplicita. Filtri e grade affiancati a metadati, stack o Cryptomatte, con divisore trascinabile e doppio clic per tornare a meta larghezza. Timeline, scopes e finestre di controllo restano sul monitor dei controlli; zoom, pan, contagocce e maniglie Reframe operano sul video. Tab mostra/nasconde gli overlay; aprire Reframe li riattiva.

Finestra Win32 dedicata con contesto ImGui indipendente per input e DPI, ma un solo contesto OpenGL, viewer, sequenza e cache: nessuna doppia decodifica o copia aggiuntiva dei frame per il secondo monitor. Stessa vista OCIO scelta dall'utente, senza trasformazioni colore automatiche per monitor. Export indipendente dalle finestre. Chiudere il video, premere Esc al suo interno o disattivare il pulsante ripristina posizione, pannelli e navigazione della finestra singola. Gestito il ritorno alla finestra singola su perdita di un monitor e il fallimento di inizializzazione GL.

Verifiche: build Release, cinque suite CTest; test applicativo di apertura/chiusura/riapertura, conservazione di grade/reframe/progetto e collocazione sui due monitor disponibili. Controllo visivo di video e pannelli italiani. EXR lineare/display e ProRes confrontati tra finestra singola e doppia con proxy diversi. Restano da verificare fisicamente scollegamento del cavo e configurazioni con monitor su GPU differenti; nessun benchmark prestazionale sistematico aggiuntivo.

### Correzione crash senza sequenza - 9 ottobre 2026

Riprodotto il crash segnalato attivando il doppio schermo senza media: il pannello metadati accedeva alla sequenza assente. Il dump della riproduzione coincide con l'indirizzo di errore dei crash segnalati. Ora il monitor dei controlli mostra la schermata di apertura finche non esiste una sequenza, il monitor video resta vuoto e il pannello metadati verifica sequenza e indice prima di accedere ai frame.

Regressione verificata sulla vecchia build (access violation), poi superata sulla build corretta. Test estesi a viewer vuoto, attivazione dopo i primi frame tramite la stessa coda usata dal pulsante, chiusura/riapertura e apertura di media dopo l'attivazione; incluse prove sui due monitor disponibili. Build Release e cinque suite CTest superate. I precedenti test del doppio schermo usavano sempre una sequenza aperta e non coprivano questo caso.


### Reframe: preset pieni e rotazione del video - 9 ottobre 2026

I preset scelgono ora il rettangolo massimo del rapporto richiesto contenuto nella sorgente: da quadrato a 9:16 si conserva tutta l'altezza e si tagliano i lati, senza estendere il crop sopra e sotto. Il riquadro e le guide restano allineati agli assi; la maniglia circolare ruota il video al loro interno. Il trascinamento interno sposta il video, tenendo conto di rotazione e scala. Le maniglie laterali modificano il crop indipendentemente dalla scala del contenuto. Margine nell'adattamento del viewer per mantenere accessibile la maniglia superiore.

L'editor visualizza la stessa trasformazione della consegna su una superficie delle dimensioni sorgenti, mantenendo visibile il materiale esterno al crop. Scopes, catture ed export conservano le dimensioni di uscita. Coordinate dell'inspector e contagocce rimappate alla sorgente anche durante la modifica. La matrice e i valori salvati nei progetti restano compatibili; il campo rotazione mostra l'angolo del video anziche quello inverso di campionamento.

Verifiche: cinque suite CTest, casi GPU quadrato/verticale/orizzontale e 9:16 senza fasce trasparenti; confronto di pixel fra riquadro fisso dell'editor ed export con rotazione, scala e traslazione. Test applicativi EXR lineare/display, ProRes, proxy e doppio schermo superati. Editor controllato visivamente su una griglia ruotata.


### Finestra video nel doppio schermo - 9 ottobre 2026

Il video si apre in una finestra Windows con barra del titolo e comandi per ridurre, ingrandire e chiudere. Occupa inizialmente l'area di lavoro del monitor selezionato, lasciando libera la barra delle applicazioni; si puo spostare e ridimensionare. Anche il riposizionamento dopo un cambio di configurazione usa l'area di lavoro. Gestito il rettangolo suggerito da Windows al cambio DPI.

Build Release e test del doppio schermo superati, inclusa la verifica sui monitor disponibili che la finestra abbia i normali bordi e rimanga dentro l'area di lavoro. Conservati i test di apertura a viewer vuoto, caricamento successivo, chiusura/riapertura e stato del progetto.


### Blocco di nove funzioni: stacchi, miniature, motion blur, deflicker, dither, formati animati, consegne, cache su disco, ripresa export - 17 dicembre 2026

Nove funzioni in prima versione, tutte nel ramo dev-1.9.

- **Miniature sulla timeline:** anteprima sotto il cursore (attiva) e filmstrip sopra la timeline (spenta). Creazione in background, solo per i frame visibili; in pausa durante export, batch e playback. Nessun costo con le due opzioni spente.
- **Stacchi:** finestra Shots con analisi su richiesta di tagli, dissolvenze e salti di numerazione; sensibilita, conferma/rifiuto, marker sulla timeline, PageUp/PageDown, impostazione di In/Out sullo shot. Salvati nel progetto. I confini confermati sono rispettati da denoise OptiX temporale, deflicker e motion blur.
- **Motion blur:** da vettori forniti o da movimento stimato su CPU; angolo e posizione dell'otturatore, intensita, campioni, raggio massimo, qualita della stima. Non attraversa stacchi, salti di numerazione e estremi della sequenza. Dopo denoise e defirefly, prima di Bloom&Glare. Limite: NVIDIA Optical Flow non ancora usato; la stima e meno pulita dei vettori resi.
- **Deflicker:** analisi su richiesta, finestra, intensita, limite in stop, luminanza o per canale, bypass, grafico. Misure salvate nel progetto. Limite: la maschera di misura non e ancora disponibile; i frame non analizzati non hanno correzione.
- **Dithering di uscita:** rumore triangolare o pattern 8x8, nel pannello Finitura; anteprima a 8, 10 e 6 bit. Non si applica a EXR, output lineare e alpha.
- **GIF, APNG e WebP animati:** nella finestra di export filmati, nella conversione batch e da riga di comando (--codec, --anim). Trasparenza scelta in modo esplicito, palette globale o per frame, limiti di frame e dimensioni con messaggio chiaro.
- **Coda di consegne:** job con aspetto congelato, template di nome, rifiuto delle collisioni, esecuzione da finestra e con --run-deliveries; coda salvata nel progetto, mai avviata all'apertura.
- **Cache su disco:** proxy, frame PNG/TIFF e risultati dei filtri, piu il movimento stimato; chiavi su file sorgente e parametri, pulizia delle voci meno usate. Su un test 4K il PNG a 16 bit passa da 990 ms di decodifica a 92 ms dalla cache; un progetto con defirefly mostra la prima immagine in circa 0.6 s invece di 1.7 s.
- **Ripresa dell'export di immagini:** casella nel dialogo e --image-resume; file finiti saltati, descrizione dell'export accanto ai frame per rifiutare impostazioni diverse.

**Correzioni trasversali emerse nella revisione:** le nove funzioni sono state sviluppate in parallelo e poi unite; una revisione del codice unito ha trovato difetti nelle interazioni, tutti corretti con un controllo automatico dove possibile.

- Confermare, aggiungere o togliere uno stacco ora ricalcola il piano di decodifica anche per il motion blur con movimento stimato; prima i confini vecchi restavano in uso, anche in export e tra job della coda.
- Il deflicker viene applicato anche ai job della coda di consegne, come in un export diretto; resta escluso solo dalla conversione batch di piu sequenze. Se alcuni frame non hanno correzione, il job termina con una nota nel messaggio e nel log.
- La ripresa dell'export di immagini confronta l'intero aspetto dello shot, compresi motion blur, denoise, bloom, layer dello stack e stacchi confermati.
- Un'analisi di stacchi o deflicker che termina durante un export viene acquisita solo alla fine dell'export, cosi tutti i frame usano gli stessi dati.
- Export animati con trasparenza e ridimensionamento: scala su colore premoltiplicato, per non sporcare i bordi con il colore dei pixel trasparenti.
- Il file di palette della GIF viene eliminato anche quando la seconda passata non parte; le maschere di dither e deflicker non disattivano piu l'anteprima rapida del bloom.

**Verifica:** build Release riuscita, 11 test unitari e 11 script di integrazione superati sul ramo unito. Tempo fino a "first frame presented" su sequenza EXR 1080p, 30 esecuzioni alternate: 1.8.1 mediana 367 ms, dev-1.9 mediana 366 ms. Non verificati a schermo da una persona: tooltip di anteprima, pannelli Deflicker e Motion blur, finestre Stacchi e Consegne, resa visiva di GIF/WebP. Soglie degli stacchi e qualita di deflicker e motion blur provate solo su sequenze generate.
