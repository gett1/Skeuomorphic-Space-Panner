# Installer NSIS di Space Panner FREE 1.1.1

Compila il VST3 Release Windows x64 con CMake, quindi esegui MakeNSIS 3.11 dalla cartella che contiene questo file, il sorgente NSIS e i due asset dell’icona.

Su Windows:

    makensis /WX /DBUNDLE="C:\Build\Skeuomorphic Space Panner.vst3" /DOUTPUT="C:\Build\Setup_Space_Panner_FREE_1.1.1_Windows_x64.exe" Space_Panner_Free.nsi

Su Linux usa il prefisso `-` al posto di `/` per le opzioni e percorsi assoluti Linux.

Il setup cerca una singola copia del bundle in tre posizioni sotto `Common Files\VST3`:

- `gett1\Skeuomorphic Space Panner\Skeuomorphic Space Panner.vst3`
- `Skeuomorphic Space Panner\Skeuomorphic Space Panner.vst3`
- `Skeuomorphic Space Panner.vst3`

Se trova una copia, installa la 1.1.1 nello stesso percorso e sposta il bundle precedente in `Common Files\gett1\Backup VST3`. In assenza del bundle installa in `VST3\gett1\Skeuomorphic Space Panner`. La cartella `gett1` usa il file locale `PlugIn.ico`. In presenza di più copie il setup si ferma prima di scrivere.

Il progetto Inno Setup nei sorgenti è conservato come riferimento storico. Il pacchetto di questa candidata usa lo script NSIS qui presente.
