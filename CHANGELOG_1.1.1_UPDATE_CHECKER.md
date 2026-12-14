# 1.1.1 — Candidata privata

- Indicatore della versione e pannello per disponibilità, note di rilascio, download, rinvio e salto della versione.
- Controlli asincroni, manuali o automatici ogni 24 ore con cache e preferenze persistenti.
- Manifest Stable Free con validazione di schema, versione, payload e collegamento Gumroad.
- Recupero delle illustrazioni e delle texture Free a partire dagli asset conservati nel repository privato del progetto.
- La correzione RC1 per la lettura del buffer circolare proviene dalla build dell’11 dicembre 2026.

## Revisione privata Undo

- Un gesto continuo per ciascun trascinamento XY, con raggruppamento su host VST3 compatibili.
- Il gesto termina al rilascio o alla chiusura dell’editor. Un clic fuori dal pad non scrive più la posizione.

## Revisione privata Compatibilità Live

- Il pacchetto Windows ripropone la gerarchia di installazione della 1.1.0 originale. Sono stati confrontati gli ID VST3 delle DLL effettive.
- A trasporto fermo il pad raggruppa al rilascio l’unica coppia di coordinate inviata a Live. Durante il movimento si usa un’anteprima temporanea; con il trasporto attivo si inviano le modifiche a ogni evento per conservare i tempi dell’automazione.

## Installer Windows

- Le installazioni esistenti vengono aggiornate nella stessa posizione, con copia di sicurezza fuori dalla scansione VST3.
- Le prime installazioni usano la cartella gett1 con l’icona del gattino.
- Il setup contiene il binario 1.1.1 Compat Live già provato dall’autore in Ableton Live.
