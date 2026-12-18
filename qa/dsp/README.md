# Validazione DSP · FREE 1.2.0 Alpha

[Audit FREE 1.1.1](01-audit-free-1.1.1.md) · [Changelog](../../CHANGELOG_1.2.0_ALPHA.md)

## FREE 1.2.0 RC1

Il preset Default richiama l'intero stato di fabbrica della FREE 1.2.0. Il salvataggio aggiorna il nome mostrato dopo la scrittura completata. I test nativi lanciano due volte l'evento reale della ComboBox e verificano salvataggio, caricamento, formato respinto e destinazioni non valide.

La compensazione del ritorno segue il feedback della stanza. La somma dell'energia delle ripetizioni ideali di un comb è proporzionale a `1 / (1 - feedback²)`. L'attenuazione smussata opera sulla coda dopo la matrice stereo. Questo mantiene il guadagno del plug-in a posizione neutra e il guadagno del diretto alle stesse impostazioni, a prescindere dal tema. La legge non limita i singoli picchi risonanti.

Per confrontare una build precedente con la candidata, passa a `qa/dsp/return_gain.py` i due bundle Linux e `white_pink_input.wav` generato da `measure.py`. La griglia contiene 360 coppie con quattro sample rate, cinque temi, due dimensioni stanza, tre profondità e tre segnali. Il limite di verifica vale solo per questi stimoli a ER e SEND spenti.

Riferimento per la distinzione tra distanza, livello del ritorno e mix. [FabFilter Pro-R 2, Main controls](https://www.fabfilter.com/help/pro-r/using/maincontrols) · [Post EQ](https://www.fabfilter.com/help/pro-r/using/posteq).

## Architettura Alpha

```mermaid
flowchart TD
    A["Ingresso stereo"] --> V["Validazione e snapshot parametri"]
    V --> G["Input gain"]
    G --> Y["Y: shelf parallelo"]
    Y --> Z["Z: blend filtro aria"]
    Z --> X["X: balance stereo"]
    X --> D["Diretto: attenuazione distanza/SEND"]
    X --> E["Delay: quattro riflessioni"]
    X --> R["Late reverb wet-only"]
    E --> R
    R --> W["Larghezza M/S e livello late"]
    E --> S["Somma diretto, ER, late"]
    W --> S
    D --> S
    S --> O["Output gain"]
    V --> B["Crossfade bypass"]
    O --> B
    B --> F["Recovery e meter"]
```

| Funzione | Trasformazione e carattere | Verifica |
|---|---|---|
| X | Balance stereo senza crossfeed, lato vicino unitario e lato opposto con coseno da 1 a 0. Un dual mono si sente spostato e un canale hard-panned può attenuarsi fino al silenzio. | Centro a null, estremi e simmetria. |
| Y | `s + k(Y) × (s − LP(s))`, con cutoff di progetto 4,5 kHz, `k` tra −0,75 e +1. Colore HF lieve verso il basso, progressivo verso l'alto. | Impulsi su/giù e nullo a Y zero. |
| Z | `s + Z × (LPtema(s) − s)`, diretto `1 − 0,85 Z^0,8`, late `0,85 Z^1,2` a regime. La combinazione altera spettro, livello e fase quando si sposta la sorgente. | Impulsi deep, rampa regolare e test di neutralità. |
| Room e nodi ER | Quattro tap stereo senza feedback, `5 + 40 × distanza × Room` ms; massimo <90 ms. Interpolazione lineare, coefficiente per tap ≤ `ER / (4 × (1 + 1,5 × Room))`. La somma coerente può dare comb filtering quando l'utente abilita ER. Spostare un tap introduce modulazione di ritardo. | Distanza dei tap, wrap, room piccola/grande, automazione di nodi e finitezza. |
| Riverbero e temi | JUCE Reverb in wet-only, con wetLevel 1/3 per eliminare il moltiplicatore del percorso wet interno. Cutoff aria, damping e room dipendono dal tema. Il ritorno stereo parte da un'eccitazione L+R. | Coda di 16 secondi per tema e risposte creative WAV. Il materiale anti-fase eccita poco il late. |
| Width | Ricostruzione `M ± width × S` sul ritorno late. A zero il late è mono. Diretto e riflessioni conservano la loro geometria stereo. | SEND late width 0/1 e bilanciamento neutrale. |
| SEND | Crossfade di 20 ms del solo diretto. ER e late sono disponibili in parallelo tramite i loro livelli. Con ER=0 e Z=0 il ritorno resta silenzioso. | Impulso zero al campione diretto e test della rampa. |
| Bypass e gain | Input e output lineari, crossfade sul dry originale. Nessuna saturazione nel nuovo motore. I valori float sopra 0 dBFS richiedono gain staging prima dell'uscita a risoluzione fissa. | Null in bypass, linearità scalata anche con DSP attivo, headroom float. |
| Automazioni | 20 ms per gain, room, width e mix; 150 ms per X/Y e nodi; 100 ms per le variabili del tema. Il riverbero aggiorna damping e feedback ogni 32 campioni e applica il proprio smoothing. I controlli partono dai valori effettivi al primo blocco. | Stimoli con cambi agli stessi campioni e richieste di blocco diverse, stress su sei sample rate. |

Scelte della revisione: la piatta implementazione neutrale richiede ER=0 come default Alpha; la scala di pan conserva la natura di balance del canale, con un nuovo centro unitario; i filtri di posizione sono a un polo e sono miscelati in parallelo. Il late continua a elaborare mentre è silenzioso, così un'automazione può rivelare una coda già alimentata. Le due catene sono preallocate per richiamare progetti legacy senza ricostruire il DSP sul callback. Un cambio di revisione azzera le code. I preset Alpha dello stesso motore interpolano i parametri. Il layout supportato è stereo/stereo.

## Riproduzione delle misure

Configurazione usata: JUCE 8.0.16-security, Release, processore float, Linux x86-64, host Pedalboard. Nel renderer i blocchi di test sono controllati e i segnali sono deterministici. Gli eseguibili reali ricompilati a parità di toolchain sono il riferimento.

```bash
git worktree add --detach ../ssp-baseline 654c1134d90b84b3b1a68771943fc34020f7f8e3
python -m pip install numpy scipy pedalboard matplotlib
cmake -S macos -B build-alpha -DGETT1_BUILD_DSP_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-alpha --target SpacePanner_VST3 SpacePannerDspTests --parallel 2
ctest --test-dir build-alpha --output-on-failure
cmake -S ../ssp-baseline/macos -B build-baseline -DCMAKE_BUILD_TYPE=Release \
  -DFETCHCONTENT_SOURCE_DIR_JUCE="$PWD/build-alpha/_deps/juce-src"
cmake --build build-baseline --target SpacePanner_VST3 --parallel 2
base="$(find build-baseline -type d -name '*.vst3' -print -quit)"
alpha="$(find build-alpha -type d -name '*.vst3' -print -quit)"
python qa/dsp/measure.py "$base" measurements/free-1.1.1
python qa/dsp/measure.py "$alpha" measurements/free-1.2.0-alpha --require-alpha \
  --legacy-state measurements/free-1.1.1/state.bin --baseline-bundle "$base"
python qa/dsp/plot.py measurements/free-1.1.1 measurements/free-1.2.0-alpha measurements/graphs
```

- **Griglia**: 44,1–192 kHz × 32–2048 campioni, un secondo di rumore bianco stereo indipendente. RMS, correlazione Pearson, M/S, somma mono e null a parità di timeline. Zero latenza dichiarata e nessun gain matching sul null. Il picco dell'impulso viene misurato separatamente.
- **Trasferimento**: impulso dual mono −24,08 dBFS dopo 250 ms di silenzio, FFT rettangolare di un secondo, bin da 1 Hz. Fase unwrapped, group delay `−dφ/dω`. Il tracciato della baseline descrive una risposta a basso livello, dove il limiter è approssimativamente lineare.
- **Distorsione**: sinusoidi coerenti a 250, 1.000 e 4.000 Hz, livelli da −60 a 0 dBFS. Mezzo secondo di preroll sinusoidale, FFT rettangolare di un secondo. THD H2–H10 sotto Nyquist. THD+N RMS su tutti i bin tranne DC e fondamentale, con peso Nyquist di Parseval. DC riportata a parte. A 60 Hz + 7 kHz, rapporto tra ampiezze 4:1 e misura dei tre sideband per lato attorno a 7 kHz.
- **RT**: test nativo dei blocchi da zero a 4.096 campioni, anche sopra 128 nominali, automazione di gain, scena e nodi, cambi di sample rate, fault NaN/Inf, ripetizioni di prepare/release e verifica allocator sul thread chiamante. Il link wrapping copre malloc/calloc/realloc/aligned_alloc/free del codice linkato e gli operatori new/delete sostituiti nel test. Non strumenta i chiamanti in librerie dinamiche esterne o il playhead di una DAW.
- **CPU e RAM**: sette render per scenario da quattro secondi a 48 kHz/64 campioni dopo preriscaldamento. Process CPU include overhead host, copia e reset. RSS Linux via procfs con istanze aggiuntive e reset ripetuti; è una misura del processo, non una stima per-oggetto né un audit di leak.
- **WAV musicale**: usare lo stesso WAV stereo su entrambe le versioni con `--music`. Per il report, 20–32 s del Notturno op. 62 n. 1 di Chopin eseguito da Olga Gurevich, CC0, decodificato a 48 kHz float senza normalizzazione. [Registrazione e licenza](https://commons.wikimedia.org/wiki/File:Frederic_Chopin_-_nocturne_no._1_in_b_major,_op._62.oga).

## Plugindoctor e ascolto indipendente

1. Conservare una copia della FREE 1.1.1. Poiché entrambe usano la stessa identità, usare installazioni e scansioni distinte, oppure renderizzare ciascuna versione prima di sostituirla. Testare una nuova istanza Alpha.
2. In **Linear Analysis** selezionare Delta e stimolo −24 dBFS, 48 kHz, FFT 65.536 ove disponibile. Salvare ampiezza e fase per L/R e M/S. Ripetere a 44,1 e 96 kHz. Per il confronto numerico a bin da 1 Hz usare il renderer sopra.
3. In **Harmonic Analysis**, misurare 250, 1.000 e 4.000 Hz a −60, −36, −24, −18, −12, −6, −3, −1 e 0 dBFS. Annotare THD, THD+N, H2, H3 e H5. In IMD usare 60 Hz + 7 kHz se la configurazione lo consente. Documentare l'effettiva finestra e il livello impostato.
4. In **Dynamics**, verificare la pendenza 1:1 del default Alpha e cercare la soglia del limiter della baseline. Esportare o catturare le annotazioni. In **Performance** tenere costanti l'architettura, il sample rate e il buffer. Evitare confronti in percentuale tra macchine diverse.
5. Con riferimento DAW, panner nativo centrato per il controllo lineare ed equivalenti benchmark mirati per balance/width, localizzazione e riverbero. DearVR MICRO, Waves S1, Sound Particles Space Controller e Vienna MIR Pro coprono funzioni differenti. Per ogni prova, annotare versione, modalità, preset, livello di riferimento e la trasformazione effettivamente confrontata. Le misure commerciali richiedono le rispettive installazioni. [Manuale DDMF](https://ddmf.eu/pdfmanuals/PlugindoctorManual.pdf).

## Ableton Live 12

- Fare una copia di una sessione FREE 1.1.1, preferibilmente con automazioni, ER, SEND, AUX e più istanze. Esportare anche un riferimento 1.1.1 prima dell'aggiornamento. Verificare che ogni istanza venga ritrovata, che riapra gli stessi valori e che il render allineato riproduca il suono legacy. Controllare anche l'attacco a trasporto appena avviato.
- Aprire un Live Set nuovo e usare una traccia con file stereo. Duplicare la traccia, mettere Space Panner per primo su una e Utility con polarità invertita su entrambi i canali dell'altra. Nessun Warp, normalizzazione, processing sulle due tracce o altri percorsi in parallelo. Mettere fader e send a parità. Verificare nullo, meter e spettro sul gruppo.
- Ripetere con dual mono, stereo decorrelato, polarità L/R opposta e una sezione musicale con transienti e basse frequenze. Provare bypass del dispositivo e bypass interno, poi X/Y/Z a parte. Verificare il risultato ascoltando anche in mono.
- Su un Return attivare SEND, alzare ER o Z e ascoltare componente diretta e coda separatamente. Provare width e tutti i temi, anche con automazioni rapide e cambi di preset. Verificare click su play/stop, loop e spostamento del cursore.
- Provare 64/128 e 1024 campioni, almeno 44,1/48/96 kHz, export offline e registrazione in tempo reale. Salvare, chiudere e riaprire varianti legacy e Alpha. In un progetto di test aprire anche ADV, preset e pannello aggiornamenti.
- Per adottare il motore Alpha su una traccia storica, inserire una nuova istanza, ricopiare i valori desiderati e riadattare gain/ER ad orecchio. L'istanza legacy resta la sorgente del riferimento.

## Build e diagnosi macOS

Su un Mac con Xcode, eseguire una directory di build per architettura:

```bash
cmake -S macos -B build-arm64 -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-arm64 --config Release --target SpacePanner_VST3 SpacePanner_AU SpacePanner_Standalone
cmake -S macos -B build-intel -DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-intel --config Release --target SpacePanner_VST3 SpacePanner_AU SpacePanner_Standalone
```

- Controllare l'architettura con `lipo -archs "$binario"` e il deployment target con `vtool -show-build "$binario"`. Poi verificare caricamento VST3/AU e firma con `codesign --verify --deep --strict --verbose=2 "$bundle"`, e AU tramite `auval -v aufx Spnr Gett`.
- Una firma ad-hoc controlla l'integrità locale. Per la distribuzione fuori dallo Store servono identità valide Developer ID Application per gli eseguibili e Developer ID Installer per il PKG. Usare timestamp e hardened runtime dove applicabile, verificare anche gli eseguibili annidati. Il PKG firmato si controlla con `pkgutil --check-signature`.
- Inviare l'archivio firmato a `xcrun notarytool submit "$pkg" --keychain-profile "$profilo" --wait`; controllare esito e log, poi `xcrun stapler staple "$pkg"` e `xcrun stapler validate "$pkg"`. Su un download reale assess Gatekeeper con `spctl --assess --type install --verbose=4 "$pkg"`. La presenza di quarantena si osserva con `xattr -p com.apple.quarantine "$file"`. Conservare il download di prova con i suoi attributi.
- Se il binario è compatibile e la firma è valida ma Gatekeeper segnala mancata verifica, verificare il ticket e il log notarile. Se il bundle passa l'assessment ma la DAW lo rifiuta, raccogliere log di validazione AU/VST3, compatibilità CPU, dipendenze e build target. Il messaggio esatto di Shadaloo e il suo artefatto distribuito devono essere raccolti per una diagnosi definitiva. [Apple, notarizzazione e plug-in](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution).

## Porting verso l'Alpha avanzata

Importare prima guardie, test e metodo di versionamento. Misurare separatamente Modern e Modern Neural nel proprio stato neutrale. Introdurre dry unitario, riverbero wet-only, ER indipendente e smoothing solo dove l'audit dell'Alpha avanzata rileva lo stesso problema. Conservare identificativi, state recall, algoritmi HRTF e loro latenza. Verificare offset e phase/null per ciascun motore, poi spatializzazione, Analyze Mix e più istanze. La matrice stereo e la geometria ER di FREE non si applicano automaticamente ai percorsi binaurali.

Il workflow `Alpha platform builds` prepara gli artefatti di test su runner Windows/macOS quando avviato manualmente. Il workflow produce i pacchetti macOS ad-hoc e non carica release. La validazione richiede ancora Ableton Live e macOS Ventura su macchine di prova.
