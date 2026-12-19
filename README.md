# Skeuomorphic Space Panner

**Sorgenti FREE 1.2.0 RC3.** [Changelog](CHANGELOG_1.2.0_ALPHA.md) e [audit, misure e procedure QA](qa/dsp/README.md).

L’Update Checker continua a indicare **FREE 1.1.1** come versione stabile. La 1.2.0 RC3 è una release candidate e non viene annunciata come aggiornamento stabile. Consulta il [changelog](CHANGELOG_1.1.1_UPDATE_CHECKER.md) e le [istruzioni di pubblicazione](PUBBLICAZIONE_AGGIORNAMENTI.md).

Skeuomorphic Space Panner è un plug-in audio di Giuseppe “Gettone” Ambrosino (gett1), scritto in C++ con JUCE. Il pad controlla panorama stereo, altezza percepita e profondità. Il pannello ADV permette di regolare le prime riflessioni della stanza virtuale.

| Piattaforma | Formati | Progetto |
| --- | --- | --- |
| Windows x64 | VST3 | [windows](windows/) |
| macOS Apple Silicon e Intel | AU, VST3, Standalone | [macos](macos/) |

## Download e installazione

Scarica la versione FREE dalla [pagina ufficiale Gumroad](https://gett1.gumroad.com/l/SkeuomorphicPannerunpluginVST3), scegliendo il pacchetto adatto al tuo sistema:

- **Windows x64:** VST3, installer EXE.
- **macOS Apple Silicon (arm64):** VST3, AU e Standalone, installer PKG.
- **macOS Intel (x86_64):** VST3, AU e Standalone, installer PKG.

Chiudi la DAW prima di installare o aggiornare. Su Windows il setup conserva il percorso delle installazioni precedenti riconosciute; su macOS segui la [guida dedicata](macos/INSTALLAZIONE_MACOS.txt) per evitare copie duplicate. Il pacchetto macOS non è notarizzato e usa firme ad-hoc per i bundle.

## Novità della 1.1.1

- Miglioramenti alla stabilità numerica e alla gestione del buffer circolare.
- Indicatore della versione e controllo aggiornamenti manuale o automatico.
- Gestione raggruppata delle modifiche XY per l'Undo negli host VST3 compatibili.
- Aggiornamento Windows nel percorso esistente riconosciuto, con backup del bundle precedente.

Il controllo aggiornamenti consulta il [manifest pubblico](update.json) e rimanda a Gumroad; non installa automaticamente nuovi binari.

## Sorgenti 1.2.0 RC3

Il motore corretto è usato dalle nuove istanze e dal richiamo esplicito di Default. Gli stati salvati con RC2 e quelli della FREE 1.1.1 conservano il motore originale. La RC3 allinea il verticale del pad con le prime riflessioni, impedisce il moto all’indietro dei tap durante automazioni rapide e compensa la somma coerente di diretto e prime riflessioni senza introdurre un limiter. Riverbero, EQ e gain creativi possono ancora superare 0 dBFS: lascia margine prima dello stadio successivo.

Le risorse pubbliche per la compilazione restano neutre. I pacchetti macOS di controllo verificano installazione, Audio Unit e VST3 su Intel e Apple Silicon; questo non equivale a una prova in tutti gli host. Gli installer macOS non hanno Developer ID e non sono notarizzati; consultare la guida prima dell’apertura.

## Risorse per compilare

I progetti includono immagini e texture neutre per consentire la compilazione dai sorgenti. Il font Pixelify Sans è incluso con la propria licenza SIL Open Font License. Per riprodurre la grafica della release puoi sostituire le risorse neutre con le corrispondenti immagini originali da una copia a cui hai accesso.

## Windows

Usa Visual Studio 2026 con Desktop development with C++, Windows SDK, CMake con il generatore Visual Studio 18 2026 e una copia locale dei sorgenti JUCE. Dalla cartella `windows`:

```powershell
.\Windows\Build-Windows.ps1 -JucePath "D:\JUCE" -PluginOnly
```

Per preparare l’installer della release, usa [la procedura NSIS](windows/Windows/NSIS/BUILD.md).

## macOS

Usa Xcode, CMake e Python 3. Dalla cartella `macos` esegui:

```sh
cmake -S . -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO
cmake --build build --config Release --parallel 2
```

Usa `x86_64` al posto di `arm64` per la build Intel. Per ricostruire il pacchetto macOS, segui i passaggi di staging e packaging nel [workflow QA](.github/workflows/free-macos-release-qa.yml) e usa [package_macos.sh](macos/scripts/package_macos.sh).

## Licenze

Il codice del progetto usa la [GNU Affero General Public License, versione 3](LICENSE). JUCE e Pixelify Sans sono distribuiti con i rispettivi termini.
