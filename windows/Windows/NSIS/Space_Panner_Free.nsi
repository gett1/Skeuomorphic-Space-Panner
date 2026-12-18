Unicode true
CRCCheck force
RequestExecutionLevel admin

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"

!ifndef BUNDLE
    !error "Pass the VST3 bundle directory with -DBUNDLE."
!endif
!ifndef OUTPUT
    !error "Pass the setup executable path with -DOUTPUT."
!endif
!define PRODUCT "Skeuomorphic Space Panner"
!define BUNDLE_NAME "${PRODUCT}.vst3"
!define BRAND_ICON "PlugIn.ico"

Name "Skeuomorphic Space Panner FREE 1.2.0 RC2 - Setup di test"
OutFile "${OUTPUT}"
InstallDir "$COMMONFILES64\VST3\gett1\${PRODUCT}"
Icon "${BRAND_ICON}"
SetCompressor /SOLID lzma
ShowInstDetails show
VIProductVersion "1.2.0.0"
VIAddVersionKey /LANG=1040 "ProductName" "Skeuomorphic Space Panner FREE"
VIAddVersionKey /LANG=1040 "CompanyName" "gett1"
VIAddVersionKey /LANG=1040 "FileDescription" "Skeuomorphic Space Panner FREE - Setup Windows x64"
VIAddVersionKey /LANG=1040 "FileVersion" "1.2.0-rc2"
VIAddVersionKey /LANG=1040 "LegalCopyright" "gett1"

Var VstRoot
Var VendorDir
Var StageDir
Var Existing
Var Target
Var SetupMutex
Var BackupRoot

!define MUI_ABORTWARNING
!define MUI_TEXT_WELCOME_INFO_TEXT "Aggiorna Space Panner FREE nel percorso esistente. Per una nuova installazione, usa la cartella gett1 con l'icona del gattino. Chiudi Ableton Live e le altre DAW prima di continuare."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Italian"

!macro FindBundle path
    IfFileExists "${path}" 0 +3
        StrCpy $Existing "${path}"
        IntOp $1 $1 + 1
!macroend

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "Questo setup richiede Windows a 64 bit." /SD IDOK
        SetErrorLevel 1
        Abort
    ${EndIf}

    System::Call 'kernel32::CreateMutexW(p 0, i 0, w "Global\gett1.SkeuomorphicSpacePanner.Setup") p .r0 ?e'
    Pop $1
    StrCpy $SetupMutex "$0"
    ${If} $SetupMutex == 0
    ${OrIf} $1 == 183
        MessageBox MB_ICONSTOP "Chiudi eventuali altri setup di Space Panner e riprova." /SD IDOK
        SetErrorLevel 1
        Abort
    ${EndIf}

    StrCpy $VstRoot "$COMMONFILES64\VST3"
    StrCpy $VendorDir "$VstRoot\gett1"
    StrCpy $BackupRoot "$COMMONFILES64\gett1\Backup VST3"
    Call ResolveTarget
    ${If} $1 > 1
        MessageBox MB_ICONSTOP "Sono presenti piu copie di Space Panner FREE nei percorsi VST3. Conserva una sola copia e riavvia il setup." /SD IDOK
        SetErrorLevel 1
        Abort
    ${EndIf}
FunctionEnd

; Always start from the canonical paths, including on the pre-commit recheck.
Function ResolveTarget
    StrCpy $INSTDIR "$VendorDir\${PRODUCT}"
    StrCpy $Target "$INSTDIR\${BUNDLE_NAME}"
    StrCpy $Existing ""
    StrCpy $1 0
    !insertmacro FindBundle "$VendorDir\${PRODUCT}\${BUNDLE_NAME}"
    !insertmacro FindBundle "$VendorDir\${BUNDLE_NAME}"
    !insertmacro FindBundle "$VstRoot\${PRODUCT}\${BUNDLE_NAME}"
    !insertmacro FindBundle "$VstRoot\${BUNDLE_NAME}"
    ${If} $1 == 1
        StrCpy $Target "$Existing"
        ${GetParent} "$Target" $INSTDIR
    ${EndIf}
FunctionEnd

Function InstallVendorIcon
    IfFileExists "$VendorDir\desktop.ini" icon_done
    ClearErrors
    SetOutPath "$VendorDir"
    IfErrors failed_icon
    SetOverwrite off
    File "PlugIn.ico"
    IfErrors failed_icon
    File /oname=desktop.ini "desktop-template.ini"
    IfErrors failed_icon
    SetOverwrite on
    SetFileAttributes "$VendorDir\desktop.ini" HIDDEN|SYSTEM
    IfErrors failed_icon
    SetFileAttributes "$VendorDir" READONLY
    IfErrors failed_icon
    System::Call 'shell32::SHChangeNotify(i 0x2000, i 0x0005, w "$VendorDir", p 0) v'
    Goto icon_done

failed_icon:
    DetailPrint "Il VST3 e stato installato. Completamento dell'icona gett1 non riuscito."
    MessageBox MB_OK|MB_ICONEXCLAMATION "Il VST3 e stato installato. L'icona della cartella gett1 non e stata aggiornata." /SD IDOK
icon_done:
FunctionEnd

Section "Skeuomorphic Space Panner FREE 1.2.0 (VST3 x64)"
    StrCpy $StageDir ""
    ClearErrors
    CreateDirectory "$BackupRoot"
    IfErrors failed_stage
    GetTempFileName $StageDir "$BackupRoot"
    IfErrors failed_stage
    Delete "$StageDir"
    IfErrors failed_stage
    CreateDirectory "$StageDir"
    IfErrors failed_stage
    SetOutPath "$StageDir\${BUNDLE_NAME}\Contents\x86_64-win"
    IfErrors failed_stage
    File "${BUNDLE}\Contents\x86_64-win\${BUNDLE_NAME}"
    IfErrors failed_stage
    SetOutPath "$StageDir\${BUNDLE_NAME}\Contents\Resources"
    IfErrors failed_stage
    File "${BUNDLE}\Contents\Resources\moduleinfo.json"
    IfErrors failed_stage
    SetOutPath "$BackupRoot"
    IfErrors failed_stage

    StrCpy $2 "$Target"
    StrCpy $3 "$Existing"
    Call ResolveTarget
    ${If} $1 > 1
    ${OrIf} $2 != $Target
    ${OrIf} $3 != $Existing
        Goto changed_target
    ${EndIf}
    ClearErrors
    CreateDirectory "$INSTDIR"
    IfErrors failed_stage

    ${If} $Existing != ""
        ClearErrors
        FileOpen $0 "$StageDir\Posizione precedente.txt" w
        IfErrors failed_stage
        FileWriteUTF16LE /BOM $0 "$Existing$\r$\n"
        IfErrors failed_journal
        FileClose $0
        IfErrors failed_stage
        ClearErrors
        Rename "$Existing" "$StageDir\Backup - ${BUNDLE_NAME}"
        IfErrors failed_stage
    ${EndIf}

    ClearErrors
    Rename "$StageDir\${BUNDLE_NAME}" "$Target"
    IfErrors failed_commit
    ${If} $Existing != ""
        DetailPrint "Copia precedente conservata in: $StageDir"
    ${Else}
        RMDir "$StageDir"
    ${EndIf}
    DetailPrint "Plugin installato in: $Target"
    Call InstallVendorIcon
    Goto install_done

changed_target:
    StrCpy $4 "I percorsi VST3 sono cambiati durante il setup. Controlla che esista una sola copia e riprova."
    Goto cleanup

failed_journal:
    FileClose $0
    Goto failed_stage

failed_commit:
    ${If} $Existing != ""
        ClearErrors
        Rename "$StageDir\Backup - ${BUNDLE_NAME}" "$Existing"
        IfErrors failed_restore
    ${EndIf}
failed_stage:
    StrCpy $4 "Installazione VST3 interrotta. Chiudi la DAW e controlla i permessi della cartella."
cleanup:
    SetOutPath "$TEMP"
    ${If} $StageDir != ""
        RMDir /r "$StageDir\${BUNDLE_NAME}"
        Delete "$StageDir\Posizione precedente.txt"
        RMDir "$StageDir"
    ${EndIf}
    MessageBox MB_ICONSTOP "$4" /SD IDOK
    SetErrorLevel 1
    Abort

failed_restore:
    MessageBox MB_ICONSTOP "Il ripristino automatico non e riuscito. Il bundle precedente e salvo in:$\r$\n$StageDir" /SD IDOK
    SetErrorLevel 1
    Abort
install_done:
SectionEnd
