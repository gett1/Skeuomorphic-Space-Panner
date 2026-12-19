# Skeuomorphic Space Panner FREE 1.2.0 RC3

## RC3

- Allineato l’asse verticale delle prime riflessioni tra il pad e ADV.
- Limitata la velocità di variazione dei tap per evitare lettura a ritroso durante movimenti rapidi.
- Compensata la somma coerente di diretto e prime riflessioni, senza limiter né modifiche al Default neutro. Gain, EQ e ritorno late non hanno un tetto garantito di 0 dBFS.
- Il nuovo DSP è usato in una nuova istanza o richiamando esplicitamente Default. Gli stati salvati con RC2 e FREE 1.1.1 conservano la risposta dei rispettivi motori.
- Preset parziali completati in modo deterministico; valori noti malformati e revisioni sconosciute vengono respinti. La coda viene dichiarata anche in modalità compatibilità.
- La RC3 non cambia il manifest stabile, che resta 1.1.1.

## RC2

- I pacchetti di distribuzione mantengono le cinque texture, le cinque illustrazioni e la vite grafica della FREE 1.1.1. Le risorse pubbliche per la compilazione restano neutre.
- Il pannello aggiornamenti riporta 1.2.0-rc2 su Windows e macOS. Default ripristina i parametri e SAVE aggiorna il nome del preset solo dopo un salvataggio riuscito.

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
- Il manifest pubblico annuncia solo le versioni stabili. Un futuro rilascio 1.2.0 stabile può essere distinto da 1.2.0-rc2.

## QA e distribuzione

- Audit della baseline, misure VST3 riproducibili, test del processore e CI aggiunti. Istruzioni in [qa/dsp](qa/dsp/README.md).
- Il build CMake macOS dichiara di default un target minimo 12.0. Il packaging macOS sperimentale resta ad-hoc e richiede una pipeline Developer ID per la distribuzione verificata da Gatekeeper.
