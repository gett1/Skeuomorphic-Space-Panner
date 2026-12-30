# Setup NSIS per Space Panner FREE 1.2.0 RC8

Usare Build-Windows.ps1: il gate Windows nativo verifica il manifest DLL ID 2 e LoadLibrary prima di compilare NSIS. Non utilizzare il vecchio installer Inno Setup.

Compila il VST3 Release Windows x64. Esegui MakeNSIS 3.11 dalla cartella dello script e degli asset dell'icona.

```bat
makensis /WX /DBUNDLE="C:\Build\Skeuomorphic Space Panner.vst3" /DOUTPUT="C:\Build\Setup_Space_Panner_FREE_1.2.0_Windows_x64.exe" Space_Panner_Free.nsi
```

Su Linux usa il prefisso `-` per le opzioni e percorsi assoluti Linux. Il bundle deve includere il binario in `Contents\x86_64-win` e `Contents\Resources\moduleinfo.json`.

Il setup verifica l'integrità del payload, evita installazioni concorrenti e cerca Space Panner in quattro percorsi sotto `Common Files\VST3`.

- `gett1\Skeuomorphic Space Panner\Skeuomorphic Space Panner.vst3`
- `gett1\Skeuomorphic Space Panner.vst3`
- `Skeuomorphic Space Panner\Skeuomorphic Space Panner.vst3`
- `Skeuomorphic Space Panner.vst3`

Se trova una sola copia, usa quel percorso. Più copie interrompono l'installazione. Una nuova installazione usa il primo percorso. Il setup estrae il nuovo bundle fuori dalla cartella VST3, ricontrolla il percorso e salva il precedente in `Common Files\gett1\Backup VST3`. In caso di errore nella sostituzione tenta il ripristino. Il file `Posizione precedente.txt` identifica la destinazione del backup. Le impostazioni esistenti dell'icona gett1 vengono conservate. I file per l'icona vengono aggiunti quando manca un desktop.ini.
