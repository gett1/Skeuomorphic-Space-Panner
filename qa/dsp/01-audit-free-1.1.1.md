# Audit FREE 1.1.1

Baseline immutabile: commit `654c1134d90b84b3b1a68771943fc34020f7f8e3`, checkout separato. I due `PluginProcessor.cpp` della baseline sono identici. Dipendenza di misura: JUCE 8.0.16-security, commit `ea77444750de45e036e0279bb0291144bf8e3688`.

```mermaid
flowchart TD
    A["Ingresso stereo"] --> V["Validazione blocco e parametri"]
    V -->|Bypass| L["Limiter JUCE"]
    V -->|Insert o SEND| I["Input gain"]
    I --> E["Y: diretto + passa-alto TPT"]
    E --> X["X: cos/sin per canale"]
    X --> D["Delay stereo: quattro tap lineari"]
    X --> S["Somma diretto e tap"]
    D --> S
    S --> F["Z e tema: passa-basso atmosferico"]
    F --> R["Riverbero JUCE: dry/wet, damping e width"]
    R --> G["Output gain"]
    G --> L
    L --> O["Fade di recovery, uscita e meter"]
```

| Stadio | Comportamento e conseguenze verificabili nel codice |
|---|---|
| Input, output | Gain statico per blocco, da −24 a +24 dB ciascuno. Mancanza di smoothing sulle automazioni. |
| X | Balance stereo con scala equal-power di una sorgente mono. Al centro entrambi i canali valgono circa 0,707, senza trasferimento intercanale. |
| Y | Il ramo high-pass a 4,5 kHz, Q 0,3, vale ancora +0,25 al centro. La somma altera ampiezza e fase anche con posizione Y zero. |
| ER | Quattro tap feed-forward, nessun feedback nel delay. Interpolazione lineare con wrap in double e indici controllati. Al default i quattro tempi coincidono a regime e la loro somma coerente modifica il trasferimento. I nodi partono da zero, con movimento iniziale anche su un preset statico. |
| Z | Il passa-basso a Q 0,1 rimane in serie a Z zero. Un cutoff nominale a 20 kHz con questo Q non dà una banda passante piatta. Z viene letto prima di avanzare la rampa e applicato all'intero blocco: comportamento dipendente dalla dimensione dei blocchi. |
| Riverbero | JUCE moltiplica dryLevel per 2 (+6,02 dB) e wetLevel per 3 prima della matrice stereo. A Z zero la manopola Room imposta i coefficienti, mentre l'uscita late è muta; SEND a Z zero sopprime sia diretto sia ER. Width agisce solo sul late. |
| Dinamica | Il limiter JUCE include uno stadio 4:1 con soglia −10 dBFS, attacco 2 ms e release 200 ms, un secondo stadio quasi brickwall, circa +3,85 dB di makeup a threshold −0,1 dB e clip finale a ±1. Si applica anche a bypass. |
| Feedback | Solo nel late reverb JUCE (comb/allpass). I controlli pubblici limitano room, damping, width. La baseline dichiara coda zero all'host anche in presenza di reverb. |
| Validazione | Guardie finite, recupero dopo blocchi invalidi, no-denormals e delay preallocato. Lookup APVTS per nome sul callback. I reset di emergenza cancellano fino a oltre un secondo di delay. |
| Layout | Stereo → stereo. Un segnale mono duplicato può essere misurato come dual mono. Una traccia mono nativa dipende dal routing dell'host. |

Stima per una sinusoide di basso livello in banda bassa, prima delle misure: +6,02 dB di dry JUCE, −3,01 dB di X e +3,85 dB di makeup producono circa +6,86 dB prima delle riflessioni. Compressione, clipping, fase e risposta effettiva dipendono da frequenza, livello e storia. I valori riportati da Shadaloo restano un'osservazione su una sessione reale.
