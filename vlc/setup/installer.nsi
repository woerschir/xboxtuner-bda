; SPDX-License-Identifier: GPL-2.0-only
; installer.nsi - Setup del plugin VLC per la Xbox One Digital TV Tuner.
;
; Cosa fa, in una sola procedura guidata:
;   - trova VLC 3.0 a 64 bit;
;   - copia il plugin e il firmware DiB0700 in <VLC>\plugins\access;
;   - (facoltativo) copia il firmware MN88472 scelto dall'utente, solo se
;     riconosciuto (SHA-256);
;   - associa il driver Microsoft WinUSB alla chiavetta (xbt-setup.exe),
;     al posto di Zadig;
;   - registra la disinstallazione in "App installate".
;
; Compilazione: make -C vlc setup   (makensis, NSIS 3)

Unicode true
!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"

!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!ifndef OUTFILE
  !define OUTFILE "xboxtuner-vlc-setup.exe"
!endif
!define NAME      "Xbox One TV Tuner per VLC"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\XboxTunerVLC"
!define FWNAME    "dvb-demod-mn88472-02.fw"

Name "${NAME} ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\Xbox One TV Tuner VLC"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
ShowInstDetails show
ShowUninstDetails show
BrandingText "${NAME} ${VERSION}"

VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=1040 "ProductName" "${NAME}"
VIAddVersionKey /LANG=1040 "FileDescription" "Installazione di ${NAME}"
VIAddVersionKey /LANG=1040 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1040 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=1040 "LegalCopyright" "GPL-2.0-only"

Var VlcDir
Var FwPath
Var FwField
Var FinishText
Var DriverRc

!define MUI_ICON   "${NSISDIR}\Contrib\Graphics\Icons\modern-install.ico"
!define MUI_UNICON "${NSISDIR}\Contrib\Graphics\Icons\modern-uninstall.ico"
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TITLE "Xbox One Digital TV Tuner per VLC"
!define MUI_WELCOMEPAGE_TEXT "Questa procedura installa il supporto per la chiavetta TV Xbox One \
(Microsoft, USB 045E:02D5) in VLC 3.0.$\r$\n$\r$\n\
Al termine si guarda la TV da VLC: Media → Apri dispositivo di acquisizione → TV - digitale.$\r$\n$\r$\n\
Non serve Zadig: il driver USB (WinUSB, di Microsoft) viene associato alla chiavetta automaticamente.$\r$\n$\r$\n\
Chiudere VLC prima di continuare."
!insertmacro MUI_PAGE_WELCOME

!define MUI_LICENSEPAGE_TEXT_TOP "Il plugin è software libero (GPL-2.0). Non c'è nulla da accettare per usarlo."
!define MUI_LICENSEPAGE_BUTTON "Avanti >"
!define MUI_LICENSEPAGE_TEXT_BOTTOM "Premere Avanti per continuare."
!insertmacro MUI_PAGE_LICENSE "GPL-2.0.txt"

Page custom FirmwarePage FirmwarePageLeave

!insertmacro MUI_PAGE_INSTFILES

!define MUI_PAGE_CUSTOMFUNCTION_PRE FinishPre
!define MUI_FINISHPAGE_TITLE "Installazione completata"
!define MUI_FINISHPAGE_TEXT "$FinishText"
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Apri VLC"
!define MUI_FINISHPAGE_RUN_FUNCTION LaunchVlc
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\README.txt"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Leggi le istruzioni"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Italian"

; ---------------------------------------------------------------- funzioni

!macro WaitVlcClosed HELPER
  ${Do}
    ClearErrors
    ExecWait '"${HELPER}" vlc-running' $0
    ${If} $0 != 1
      ${Break}
    ${EndIf}
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "VLC è aperto. Chiuderlo e premere Riprova." IDRETRY +2
    Abort "Operazione annullata: VLC è aperto."
  ${Loop}
!macroend

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "Serve Windows a 64 bit."
    Abort
  ${EndIf}
  SetRegView 64

  ; VLC: chiave scritta dall'installer ufficiale di VideoLAN.
  ReadRegStr $VlcDir HKLM "Software\VideoLAN\VLC" "InstallDir"
  ${If} $VlcDir == ""
  ${OrIfNot} ${FileExists} "$VlcDir\vlc.exe"
    StrCpy $VlcDir "$PROGRAMFILES64\VideoLAN\VLC"
  ${EndIf}
  ${IfNot} ${FileExists} "$VlcDir\vlc.exe"
    MessageBox MB_YESNO|MB_ICONSTOP "VLC a 64 bit non è installato.$\r$\n$\r$\nAprire la pagina di download di VLC?" IDNO +2
    ExecShell "open" "https://www.videolan.org/vlc/"
    Abort
  ${EndIf}
  ReadRegStr $0 HKLM "Software\VideoLAN\VLC" "Version"
  StrCpy $1 $0 2
  ${If} $0 != ""
  ${AndIf} $1 != "3."
    MessageBox MB_OKCANCEL|MB_ICONEXCLAMATION "È installato VLC $0. Il plugin funziona solo con VLC 3.0.x.$\r$\nContinuare comunque?" IDOK +2
    Abort
  ${EndIf}

  InitPluginsDir
  File "/oname=$PLUGINSDIR\xbt-setup.exe" "xbt-setup.exe"

  ; Firmware gia' presente da un'installazione precedente?
  StrCpy $FwPath ""
  ${If} ${FileExists} "$VlcDir\plugins\access\${FWNAME}"
    ExecWait '"$PLUGINSDIR\xbt-setup.exe" fw-check "$VlcDir\plugins\access\${FWNAME}"' $0
    ${If} $0 == 0
      StrCpy $FwPath "$VlcDir\plugins\access\${FWNAME}"
    ${EndIf}
  ${EndIf}
FunctionEnd

Function FirmwarePage
  !insertmacro MUI_HEADER_TEXT "Firmware del demodulatore" "File ${FWNAME} (facoltativo ora, necessario per vedere la TV)"
  nsDialogs::Create 1018
  Pop $0
  ${NSD_CreateLabel} 0 0 100% 64u "Il firmware del demodulatore Panasonic MN88472 non può essere distribuito \
con il plugin. Si trova per esempio nei pacchetti firmware di LibreELEC o Armbian.$\r$\n$\r$\n\
Selezionarlo qui: viene controllato e copiato nella cartella di VLC. Si può anche lasciare vuoto e copiarlo dopo \
in <VLC>\plugins\access."
  Pop $0
  ${NSD_CreateText} 0 72u 78% 13u "$FwPath"
  Pop $FwField
  ${NSD_CreateBrowseButton} 80% 71u 20% 15u "Sfoglia..."
  Pop $0
  ${NSD_OnClick} $0 FirmwareBrowse
  ${If} $FwPath != ""
    ${NSD_CreateLabel} 0 92u 100% 12u "Firmware già presente e riconosciuto."
    Pop $0
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function FirmwareBrowse
  ${NSD_GetText} $FwField $0
  nsDialogs::SelectFileDialog open "$0" "Firmware (*.fw)|*.fw|Tutti i file|*.*"
  Pop $0
  ${If} $0 != ""
    ${NSD_SetText} $FwField $0
  ${EndIf}
FunctionEnd

Function FirmwarePageLeave
  ${NSD_GetText} $FwField $FwPath
  ${If} $FwPath == ""
    MessageBox MB_YESNO|MB_ICONQUESTION "Senza il firmware del demodulatore il plugin si installa ma non sintonizza.$\r$\nContinuare senza?" IDYES +2
    Abort
    Return
  ${EndIf}
  ${IfNot} ${FileExists} "$FwPath"
    MessageBox MB_OK|MB_ICONEXCLAMATION "Il file indicato non esiste."
    Abort
  ${EndIf}
  ExecWait '"$PLUGINSDIR\xbt-setup.exe" fw-check "$FwPath"' $0
  ${If} $0 != 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "Questo file non è un firmware MN88472 riconosciuto (dimensione o SHA-256 diversi).$\r$\nScegliere ${FWNAME} (2005 byte)."
    Abort
  ${EndIf}
FunctionEnd

Function FinishPre
  ExecWait '"$INSTDIR\xbt-setup.exe" device-status' $0
  ${If} $DriverRc != 0
  ${AndIf} $DriverRc != 3
    StrCpy $FinishText "Il plugin è installato, ma l'associazione del driver WinUSB non è riuscita (codice $DriverRc).$\r$\n$\r$\nI dettagli sono in $INSTDIR\setup.log."
  ${ElseIf} $0 == 0
    StrCpy $FinishText "La chiavetta è pronta (driver WinUSB attivo).$\r$\n$\r$\nIn VLC: Media → Apri dispositivo di acquisizione → TV - digitale, scegliere DVB-T, DVB-T2 o DVB-C e la frequenza."
  ${ElseIf} $0 == 2
    StrCpy $FinishText "Il plugin è installato. Collegare la chiavetta: Windows le assegnerà il driver WinUSB da solo.$\r$\n$\r$\nIn VLC: Media → Apri dispositivo di acquisizione → TV - digitale."
  ${Else}
    StrCpy $FinishText "Il plugin è installato. Scollegare e ricollegare la chiavetta per attivare il driver WinUSB.$\r$\n$\r$\nIn VLC: Media → Apri dispositivo di acquisizione → TV - digitale."
  ${EndIf}
  ${If} $DriverRc == 3
    StrCpy $FinishText "$FinishText$\r$\n$\r$\nWindows chiede di riavviare il computer per completare."
  ${EndIf}
  ${If} $FwPath == ""
    StrCpy $FinishText "$FinishText$\r$\n$\r$\nManca ancora il firmware ${FWNAME}: copiarlo in $VlcDir\plugins\access."
  ${EndIf}
FunctionEnd

Function LaunchVlc
  ; Tramite Explorer, cosi' VLC non parte con i diritti di amministratore.
  Exec '"$WINDIR\explorer.exe" "$VlcDir\vlc.exe"'
FunctionEnd

; ----------------------------------------------------------------- sezioni

Section "Installa"
  SetRegView 64
  !insertmacro WaitVlcClosed "$PLUGINSDIR\xbt-setup.exe"

  SetOutPath "$INSTDIR"
  File "xbt-setup.exe"
  File "/oname=README.txt" "README.txt"
  File "GPL-2.0.txt"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  DetailPrint "Copia del plugin in $VlcDir\plugins\access"
  SetOutPath "$VlcDir\plugins\access"
  File "..\bin\libxboxtuner_plugin.dll"
  File "..\..\firmware\dvb-usb-dib0700-1.20.fw"
  File "..\..\firmware\LICENSE.dib0700"
  ${If} $FwPath != ""
  ${AndIf} $FwPath != "$VlcDir\plugins\access\${FWNAME}"
    CopyFiles /SILENT "$FwPath" "$VlcDir\plugins\access\${FWNAME}"
  ${EndIf}

  DetailPrint "Associazione del driver Microsoft WinUSB alla chiavetta..."
  ExecWait '"$INSTDIR\xbt-setup.exe" driver-install' $DriverRc
  ${If} $DriverRc == 0
    DetailPrint "Driver WinUSB pronto."
  ${ElseIf} $DriverRc == 3
    DetailPrint "Driver WinUSB installato: serve un riavvio."
    SetRebootFlag true
  ${Else}
    DetailPrint "Associazione del driver non riuscita (codice $DriverRc): vedere $INSTDIR\setup.log"
  ${EndIf}

  WriteRegStr HKLM "${UNINSTKEY}" "DisplayName" "${NAME}"
  WriteRegStr HKLM "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTKEY}" "Publisher" "xboxtuner-bda"
  WriteRegStr HKLM "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${UNINSTKEY}" "DisplayIcon" "$VlcDir\vlc.exe"
  WriteRegStr HKLM "${UNINSTKEY}" "VlcDir" "$VlcDir"
  WriteRegDWORD HKLM "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTKEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  WriteRegDWORD HKLM "${UNINSTKEY}" "EstimatedSize" $0
SectionEnd

Function un.onInit
  SetRegView 64
  ReadRegStr $VlcDir HKLM "${UNINSTKEY}" "VlcDir"
FunctionEnd

Section "Uninstall"
  SetRegView 64
  !insertmacro WaitVlcClosed "$INSTDIR\xbt-setup.exe"

  DetailPrint "Rimozione del driver WinUSB e del certificato locale..."
  ExecWait '"$INSTDIR\xbt-setup.exe" driver-uninstall' $0

  ${If} $VlcDir != ""
    Delete "$VlcDir\plugins\access\libxboxtuner_plugin.dll"
    Delete "$VlcDir\plugins\access\dvb-usb-dib0700-1.20.fw"
    Delete "$VlcDir\plugins\access\LICENSE.dib0700"
    Delete "$VlcDir\plugins\access\${FWNAME}"
  ${EndIf}

  Delete "$INSTDIR\xbt-setup.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\GPL-2.0.txt"
  Delete "$INSTDIR\setup.log"
  RMDir /r "$INSTDIR\driver"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${UNINSTKEY}"
SectionEnd
