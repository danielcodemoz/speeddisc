Unicode true
!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"
!ifndef PAYLOAD
  !error "PAYLOAD path is required"
!endif
!ifndef OUTPUT
  !error "OUTPUT path is required"
!endif
Name "SpeedDisc"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\SpeedDisc"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "DanielPro | SpeedDisc"
VIProductVersion "0.3.3.0"
VIAddVersionKey /LANG=1033 "ProductName" "SpeedDisc"
VIAddVersionKey /LANG=1033 "FileDescription" "SpeedDisc Setup"
VIAddVersionKey /LANG=1033 "CompanyName" "DanielPro"
VIAddVersionKey /LANG=1033 "FileVersion" "0.3.3"
VIAddVersionKey /LANG=1033 "LegalCopyright" "DanielPro"
!define MUI_ICON "${PAYLOAD}\speeddisc.ico"
!define MUI_UNICON "${PAYLOAD}\speeddisc.ico"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_BITMAP "${PAYLOAD}\setup-header.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${PAYLOAD}\setup-welcome.bmp"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\SpeedDisc-Bambo.exe"
!define MUI_FINISHPAGE_RUN_NOTCHECKED
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\LEIA-ME.md"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED
Var Qa
Var Existing
Var Params
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${PAYLOAD}\SpeedDisc-LICENSE.txt"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckDir
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Portuguese"
!insertmacro MUI_LANGUAGE "English"
Function .onInit
  SetShellVarContext current
  StrCpy $Qa "0"
  ${GetParameters} $Params
  ClearErrors
  ${GetOptions} $Params "/QA" $0
  IfErrors +2 0
  StrCpy $Qa "1"
  ${If} $Qa == "0"
    ReadRegStr $Existing HKCU "Software\DanielPro\SpeedDiscFocus" "InstallDir"
    ${If} $Existing != ""
      StrCpy $INSTDIR $Existing
    ${EndIf}
  ${EndIf}
FunctionEnd
Function CheckDir
  IfFileExists "$INSTDIR\*.*" 0 done
  IfFileExists "$INSTDIR\speeddisc-focus.install" done
  MessageBox MB_OK|MB_ICONEXCLAMATION "Escolha uma pasta vazia ou uma instalação SpeedDisc existente."
  Abort
  done:
FunctionEnd
Section "SpeedDisc (required)" Core
  SectionIn RO
  Call CheckDir
  ; Do not replace an active executable. Check open/mapped files before writes.
  ; No process is stopped automatically.
  !macro RejectLocked NAME
    IfFileExists "$INSTDIR\${NAME}" 0 +6
    System::Call 'kernel32::CreateFileW(w "$INSTDIR\${NAME}", i 0x40000000, i 0, p 0, i 3, i 0, p 0) p.r0'
    IntCmp $0 -1 0 +3 +3
    MessageBox MB_OK|MB_ICONEXCLAMATION "Feche o SpeedDisc e as ferramentas antes de actualizar. / Close SpeedDisc and tool windows before updating."
    Abort
    System::Call 'kernel32::CloseHandle(p r0)'
  !macroend
  !insertmacro RejectLocked "SpeedDisc-Bambo.exe"
  !insertmacro RejectLocked "SpeedDisc-GUI.exe"
  SetOutPath "$INSTDIR"
  File "${PAYLOAD}\SpeedDisc-Bambo.exe"
  File "${PAYLOAD}\SpeedDisc-GUI.exe"
  File "${PAYLOAD}\SpeedDisc-Focus-Update.exe"
  File "${PAYLOAD}\bamboo.dll"
  File "${PAYLOAD}\dxcompiler.dll"
  File "${PAYLOAD}\dxil.dll"
  File "${PAYLOAD}\msvcp140.dll"
  File "${PAYLOAD}\msvcp140_1.dll"
  File "${PAYLOAD}\msvcp140_atomic_wait.dll"
  File "${PAYLOAD}\vcruntime140.dll"
  File "${PAYLOAD}\vcruntime140_1.dll"
  File "${PAYLOAD}\libssl-3-x64.dll"
  File "${PAYLOAD}\libcrypto-3-x64.dll"
  File "${PAYLOAD}\OpenSSL-LICENSE.txt"
  File "${PAYLOAD}\SpeedDisc-LICENSE.txt"
  File "${PAYLOAD}\BamboUI-LICENSE.txt"
  File "${PAYLOAD}\ThirdPartyNotices.txt"
  File "${PAYLOAD}\LEIA-ME.md"
  File "${PAYLOAD}\speeddisc-logo.png"
  File "${PAYLOAD}\speeddisc.ico"
  FileOpen $0 "$INSTDIR\speeddisc-focus.install" w
  FileWrite $0 "SpeedDisc 0.3.3"
  FileClose $0
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  ${If} $Qa == "0"
    WriteRegStr HKCU "Software\DanielPro\SpeedDiscFocus" "InstallDir" "$INSTDIR"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SpeedDiscFocus" "DisplayName" "SpeedDisc"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SpeedDiscFocus" "DisplayVersion" "0.3.3"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SpeedDiscFocus" "Publisher" "DanielPro"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SpeedDiscFocus" "DisplayIcon" "$INSTDIR\speeddisc.ico"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SpeedDiscFocus" "UninstallString" '$\"$INSTDIR\Uninstall.exe$\"'
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SpeedDiscFocus" "NoModify" 1
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SpeedDiscFocus" "NoRepair" 1
    ; Migrate only the legacy shortcut belonging to the recorded installation.
    ${If} $Existing == $INSTDIR
      Delete "$SMPROGRAMS\SpeedDisc Focus.lnk"
      IfFileExists "$DESKTOP\SpeedDisc Focus.lnk" 0 +3
        CreateShortcut "$DESKTOP\SpeedDisc.lnk" "$INSTDIR\SpeedDisc-Bambo.exe" "" "$INSTDIR\speeddisc.ico"
        Delete "$DESKTOP\SpeedDisc Focus.lnk"
    ${EndIf}
    CreateShortcut "$SMPROGRAMS\SpeedDisc.lnk" "$INSTDIR\SpeedDisc-Bambo.exe" "" "$INSTDIR\speeddisc.ico"
  ${EndIf}
SectionEnd
Section /o "Atalho no ambiente de trabalho / Desktop shortcut" DesktopShortcut
  ${If} $Qa == "0"
    CreateShortcut "$DESKTOP\SpeedDisc.lnk" "$INSTDIR\SpeedDisc-Bambo.exe" "" "$INSTDIR\speeddisc.ico"
  ${EndIf}
SectionEnd
Section "Uninstall"
  SetShellVarContext current
  ReadRegStr $0 HKCU "Software\DanielPro\SpeedDiscFocus" "InstallDir"
  ${If} $0 == $INSTDIR
    Delete "$SMPROGRAMS\SpeedDisc.lnk"
    Delete "$DESKTOP\SpeedDisc.lnk"
    Delete "$SMPROGRAMS\SpeedDisc Focus.lnk"
    Delete "$DESKTOP\SpeedDisc Focus.lnk"
    DeleteRegKey HKCU "Software\DanielPro\SpeedDiscFocus"
    DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SpeedDiscFocus"
  ${EndIf}
  Delete "$INSTDIR\SpeedDisc-Bambo.exe"
  Delete "$INSTDIR\SpeedDisc-GUI.exe"
  Delete "$INSTDIR\SpeedDisc-Focus-Update.exe"
  Delete "$INSTDIR\bamboo.dll"
  Delete "$INSTDIR\dxcompiler.dll"
  Delete "$INSTDIR\dxil.dll"
  Delete "$INSTDIR\msvcp140.dll"
  Delete "$INSTDIR\msvcp140_1.dll"
  Delete "$INSTDIR\msvcp140_atomic_wait.dll"
  Delete "$INSTDIR\vcruntime140.dll"
  Delete "$INSTDIR\vcruntime140_1.dll"
  Delete "$INSTDIR\libssl-3-x64.dll"
  Delete "$INSTDIR\libcrypto-3-x64.dll"
  Delete "$INSTDIR\OpenSSL-LICENSE.txt"
  Delete "$INSTDIR\SpeedDisc-LICENSE.txt"
  Delete "$INSTDIR\BamboUI-LICENSE.txt"
  Delete "$INSTDIR\ThirdPartyNotices.txt"
  Delete "$INSTDIR\LEIA-ME.md"
  Delete "$INSTDIR\speeddisc-logo.png"
  Delete "$INSTDIR\speeddisc.ico"
  Delete "$INSTDIR\speeddisc-focus.install"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
