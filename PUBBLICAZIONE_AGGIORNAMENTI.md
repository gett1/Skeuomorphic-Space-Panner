# Pubblicazione futura degli aggiornamenti

L’endpoint incorporato nella FREE 1.1.1 è `https://raw.githubusercontent.com/gett1/Skeuomorphic-Space-Panner/main/update.json`. Il download è vincolato alla [scheda Gumroad della Free](https://gett1.gumroad.com/l/SkeuomorphicPannerunpluginVST3).

1. Dopo l’approvazione dell’autore, carica su Gumroad gli installer effettivi della nuova versione Free e verifica che la scheda distribuisca i file corretti.
2. Compila `update.json` con `schemaVersion` pari a 1, `product` pari a `skeuomorphic-space-panner`, `edition` pari a `free` e `channel` pari a `stable`. Usa il numero stabile effettivo in formato `MAJOR.MINOR.PATCH`, la data reale `YYYY-MM-DD` e il collegamento Gumroad ufficiale indicato sopra. Il campo data vuoto del modello impedisce di usarlo accidentalmente come manifest attivo.
3. Scrivi da una a otto note brevi di testo semplice, ciascuna di 160 byte al massimo. Mantieni il JSON complessivo entro 16 KiB. La risposta deve essere HTTPS, HTTP 200 e senza redirect.
4. Pubblica il file nella radice di `main` soltanto dopo aver completato il punto 1. Verifica che il raw URL restituisca il contenuto atteso e prova un controllo manuale con una build Free compatibile. Le versioni Alpha, Beta e RC devono restare fuori dal manifest Stable.
5. Le build eseguono il primo controllo all’apertura dell’editor, poi rispettano 24 ore tra i controlli automatici. Il controllo manuale consente di anticipare l’attesa. La preferenza e la cache sono condivise tra le istanze del medesimo binario di plugin in un processo.
6. Se una release viene ritirata, aggiorna il manifest con l’ultima versione stabile effettivamente disponibile. Le build non propongono downgrade.

## Riproduzione delle build

Windows nativo con Visual Studio, Windows SDK, CMake e JUCE `8.0.16-security` (commit `ea77444750de45e036e0279bb0291144bf8e3688`). CMake recupera le versioni fissate e verificate tramite SHA-256 di c-ares e libcurl con Schannel.

```powershell
cmake -S windows -B build-windows -A x64 -DGETT1_JUCE_PATH=D:/JUCE
cmake --build build-windows --config Release --target GettoneSpacePanner_VST3
```

Per macOS, usa il progetto `macos` con Xcode. Imposta separatamente `arm64` e `x86_64` e mantieni il deployment target macOS 12. Il progetto include VST3, AU e Standalone e usa libcurl di sistema.

```sh
cmake -S macos -B build-arm64 -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO
cmake --build build-arm64 --config Release
```

Ripeti con `-B build-intel -DCMAKE_OSX_ARCHITECTURES=x86_64`. Firma, notarizzazione e test AU restano operazioni distinte. I file precedenti di Projucer sono conservati come riferimento storico. Il percorso aggiornato di build è CMake.
