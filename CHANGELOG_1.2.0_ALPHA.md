# Skeuomorphic Space Panner FREE 1.2.0 Alpha

## RC2 Windows

- Ripristinate le cinque texture, le cinque illustrazioni e la vite grafica della FREE 1.1.1 a partire dal VST3 originale. Le immagini sono incorporate nel VST3 Windows tramite JUCE BinaryData.
- Aggiornata la dicitura del setup e del pannello versione a RC2.

## Audio

- Le nuove istanze partono con X/Y/Z centrali, width unitario, gain unitari ed ER a zero. Il diretto passa a livello unitario, con la stessa fase e gli stessi canali.
- Il pan è un balance stereo con attenuazione a coseno sul lato opposto; entrambi i lati valgono uno al centro.
- Elevazione e aria intervengono tramite rami in parallelo con intensità zero al centro. La profondità conserva attenuazione, assorbimento e riverbero.
- Il riverbero riceve diretto ed ER, restituisce solo il segnale elaborato e ha il proprio mix. SEND esclude il diretto e lascia ER e late reverb.
- Rimosso il limiter JUCE dal nuovo percorso, anche con il bypass interno. I segnali finiti sopra 0 dBFS restano disponibili al mixer float dell'host.
- Parametri continui e transizioni verso bypass e SEND interpolati in base al sample rate. Dimensione stanza e temi agiscono senza riallocazioni nel callback.
- Conservati delay frazionario verificato, recovery dopo dati invalidi e prevenzione dei denormali. Coda dichiarata all'host di 15 s per il nuovo motore.

## Compatibilità

- Identificativi VST3/AU, ID e ordine dei parametri, vendor, formato XML dei preset e layout grafico conservati. Lo stato Alpha aggiunge l'attributo opzionale `dspRevision`.
- Progetti e preset FREE salvati senza revisione selezionano la catena DSP legacy, incluso il suo limiter e la sua colorazione. Una nuova istanza permette di adottare il motore Alpha ricopiando le impostazioni.
- La build riporta 1.2.0 nel manifest e 1.2.0-alpha nel pannello aggiornamenti, così il checker può ancora riconoscere una futura 1.2.0 stabile.

## QA e distribuzione

- Audit della baseline, misure VST3 riproducibili, test del processore e CI aggiunti. Istruzioni in [qa/dsp](qa/dsp/README.md).
- Il build CMake macOS dichiara di default un target minimo 12.0. Il packaging macOS sperimentale resta ad-hoc e richiede una pipeline Developer ID per la distribuzione verificata da Gatekeeper.
