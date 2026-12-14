Unicode true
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

Name "Skeuomorphic Space Panner FREE 1.1.1"
OutFile "${OUTPUT}"
InstallDir "$COMMONFILES64\VST3\gett1\${PRODUCT}"
Icon "${BRAND_ICON}"
SetCompressor /SOLID lzma
ShowInstDetails show
VIProductVersion "1.1.1.0"
VIAddVersionKey /LANG=1040 "ProductName" "Skeuomorphic Space Panner FREE"
VIAddVersionKey /LANG=1040 "CompanyName" "gett1"
VIAddVersionKey /LANG=1040 "FileDescription" "Skeuomorphic Space Panner FREE - Setup Windows x64"
VIAddVersionKey /LANG=1040 "FileVersion" "1.1.1"
VIAddVersionKey /LANG=1040 "LegalCopyright" "gett1"

Var VstRoot
Var VendorDir
Var StageDir
Var Existing
Var Target

!define MUI_ABORTWARNING
!define MUI_TEXT_WELCOME_INFO_TEXT "Aggiorna Space Panner FREE nel percorso esistente. Per una nuova installazione, usa la cartella gett1 con l'icona del gattino. Chiudi Ableton Live e le altre DAW prima di continuare."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Italian"

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "Questo setup richiede Windows a 64 bit."
        Abort
    ${EndIf}

    StrCpy $VstRoot "$COMMONFILES64\VST3"
    StrCpy $VendorDir "$VstRoot\gett1"
    StrCpy $INSTDIR "$VendorDir\${PRODUCT}"
    StrCpy $Target "$INSTDIR\${BUNDLE_NAME}"
    Call FindExisting
    ${If} $Existing != ""
        StrCpy $Target "$Existing"
        ${GetParent} "$Target" $INSTDIR
    ${EndIf}
FunctionEnd

; A valid on-disk bundle or a legacy single-file VST3 occupies this path.
Function FindExisting
    StrCpy $Existing ""
    StrCpy $1 0
    IfFileExists "$Target" 0 +3
        StrCpy $Existing "$Target"
        IntOp $1 $1 + 1
    IfFileExists "$VstRoot\${PRODUCT}\${BUNDLE_NAME}" 0 +3
        StrCpy $Existing "$VstRoot\${PRODUCT}\${BUNDLE_NAME}"
        IntOp $1 $1 + 1
    IfFileExists "$VstRoot\${BUNDLE_NAME}" 0 +3
        StrCpy $Existing "$VstRoot\${BUNDLE_NAME}"
        IntOp $1 $1 + 1
    ${If} $1 > 1
        MessageBox MB_ICONSTOP "Sono presenti piu copie di Space Panner FREE. Conserva una sola copia nelle cartelle VST3 e rilancia il setup."
        SetErrorLevel 1
        Abort
    ${EndIf}
FunctionEnd

Section "Cartella gett1 e icona del gattino (richiesta)"
    ClearErrors
    SetOutPath "$VendorDir"
    IfErrors failed_icon
    IfFileExists "$VendorDir\desktop.ini" 0 +3
        SetFileAttributes "$VendorDir\desktop.ini" NORMAL
        IfErrors failed_icon
    IfFileExists "$VendorDir\PlugIn.ico" 0 +3
        SetFileAttributes "$VendorDir\PlugIn.ico" NORMAL
        IfErrors failed_icon
    SetOverwrite on
    File "PlugIn.ico"
    IfErrors failed_icon
    File /oname=desktop.ini "desktop-template.ini"
    IfErrors failed_icon
    SetFileAttributes "$VendorDir\desktop.ini" HIDDEN|SYSTEM
    IfErrors failed_icon
    SetFileAttributes "$VendorDir" READONLY
    IfErrors failed_icon
    System::Call 'shell32::SHChangeNotify(i 0x2000, i 0x0005, w "$VendorDir", p 0) v'
    System::Call 'shell32::SHChangeNotify(i 0x1000, i 0x0005, w "$VstRoot", p 0) v'
    DetailPrint "Icona installata: $VendorDir\PlugIn.ico"
    Goto icon_done

failed_icon:
    MessageBox MB_ICONSTOP "Impossibile scrivere l'icona o le impostazioni di $VendorDir."
    SetErrorLevel 1
    Abort
icon_done:
SectionEnd

Section "Skeuomorphic Space Panner FREE 1.1.1 (VST3 x64)"
    StrCpy $StageDir ""
    ClearErrors
    CreateDirectory "$COMMONFILES64\gett1\Backup VST3"
    IfErrors failed_stage
    GetTempFileName $StageDir "$COMMONFILES64\gett1\Backup VST3"
    IfErrors failed_stage
    Delete "$StageDir"
    IfErrors failed_stage
    CreateDirectory "$StageDir"
    IfErrors failed_stage
    SetOutPath "$StageDir\${BUNDLE_NAME}"
    IfErrors failed_stage
    File /r "${BUNDLE}\*"
    IfErrors failed_stage
    SetOutPath "$COMMONFILES64\gett1"
    IfErrors failed_stage
    CreateDirectory "$INSTDIR"
    IfErrors failed_stage

    ${If} $Existing != ""
        ClearErrors
        FileOpen $0 "$StageDir\Posizione precedente.txt" w
        IfErrors failed_stage
        FileWrite $0 "$Existing$\r$\n"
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
    Goto install_done

failed_commit:
    ${If} $Existing != ""
        ClearErrors
        Rename "$StageDir\Backup - ${BUNDLE_NAME}" "$Existing"
        IfErrors failed_restore
    ${EndIf}
failed_stage:
    ${If} $StageDir != ""
        RMDir /r "$StageDir\${BUNDLE_NAME}"
        Delete "$StageDir\Posizione precedente.txt"
        RMDir "$StageDir"
    ${EndIf}
    MessageBox MB_ICONSTOP "Installazione VST3 interrotta. Chiudi la DAW e controlla i permessi della cartella."
    SetErrorLevel 1
    Abort

failed_restore:
    MessageBox MB_ICONSTOP "Il ripristino automatico non e riuscito. Il bundle precedente e salvo in:$\r$\n$StageDir"
    SetErrorLevel 1
    Abort
install_done:
SectionEnd
