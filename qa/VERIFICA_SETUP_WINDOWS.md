# Verifica privata Windows x64

- MakeNSIS 3.11 ha compilato l’installer con gli avvisi trattati come errori. L’estrazione dall’EXE ha verificato il bundle, il manifest VST3, l’icona e il file desktop.ini.
- Il binario è PE x64 e coincide con la 1.1.1 Compat Live consegnata per il test. SHA-256 `f9f487bdaa6c902200424de34727f8471f07fa5406ffcf7126606d0a6e22e642`.
- Il Set originale e il Set di prova realizzato in Live riportano gli stessi ID VST3 e gli stessi ID dei 19 parametri esposti.
- L’autore ha aperto in Live sia il Set di prova sia la copia con lo stato VST3 del vecchio slot pads. In seguito ha riaperto la sessione originale e ha confermato il caricamento delle sette istanze originali. La configurazione provata aveva un solo bundle VST3 Free nel percorso originale.
- La causa esatta del mancato ricollegamento iniziale resta indeterminata. Il comportamento di installazione e aggiornamento del nuovo EXE va verificato su Windows. Il test Ctrl+Z sul nuovo candidato, la firma e le verifiche macOS non fanno parte di questa conferma.
