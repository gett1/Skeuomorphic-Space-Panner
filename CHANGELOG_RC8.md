# Skeuomorphic Space Panner FREE 1.2.0 RC8 - Windows loader hotfix

- Aggiunta risorsa PE RT_MANIFEST ID 2 con dipendenza Microsoft.Windows.Common-Controls 6.0.0.0.
- Build CMake Windows configurata per MSVC nativo, CRT statico e manifest esplicito; gate LoadLibrary e controllo export prima del packaging NSIS.
- Il setup hotfix fornito riutilizza il binario RC7: la sola risorsa PE e i metadati associati sono corretti; il payload NSIS è ricostruito con CRC aggiornato. Non è una ricompilazione.
- Nessuna modifica al DSP, sorgenti editor/processore, parametri, preset, ID, nome VST3, asset, networking o logica di sostituzione/rollback dell'installer.
- Test Windows nativo e Ableton ancora da effettuare. Nessuna pubblicazione.
