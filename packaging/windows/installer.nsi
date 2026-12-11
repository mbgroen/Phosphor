; Phosphor installer for Windows (NSIS 3, Modern UI 2).
;   makensis -DVERSION=0.1.0 -DSOURCE=<folder with Phosphor.exe and its DLLs> -DOUTFILE=<setup.exe> installer.nsi
; Installs for all users into Program Files, with Start menu entry, optional
; desktop shortcut, and an entry in Settings > Apps that can uninstall it.

Unicode true
!include "MUI2.nsh"
!include "x64.nsh"

!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!ifndef SOURCE
  !error "Pass -DSOURCE=<folder with the deployed program>"
!endif
!ifndef OUTFILE
  !define OUTFILE "Phosphor-${VERSION}-windows-x64-setup.exe"
!endif

!define APP "Phosphor"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP}"

Name "${APP}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\${APP}"
InstallDirRegKey HKLM "Software\${APP}" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
BrandingText "${APP} ${VERSION}"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APP}"
VIAddVersionKey "FileDescription" "${APP} installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "GPL-3.0-or-later"

; Look
!define MUI_ICON "Phosphor.ico"
!define MUI_UNICON "Phosphor.ico"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "header.bmp"
!define MUI_HEADERIMAGE_UNBITMAP "header.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP "welcome.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "welcome.bmp"
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TITLE "Welcome to ${APP} ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "${APP} connects to other computers over VNC, RDP and SSH.$\r$\n$\r$\nClick Next to continue."
!define MUI_FINISHPAGE_RUN "$INSTDIR\Phosphor.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open ${APP}"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\..\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "${APP} needs a 64-bit version of Windows."
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Function un.onInit
  SetRegView 64
FunctionEnd

Section "${APP}" SecApp
  SectionIn RO
  ; Close a running copy first so its files can be replaced.
  nsExec::Exec 'taskkill /im Phosphor.exe'
  SetOutPath "$INSTDIR"
  RMDir /r "$INSTDIR\qml"
  File /r "${SOURCE}\*.*"
  File "/oname=Phosphor.ico" "Phosphor.ico"

  CreateShortcut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\Phosphor.exe" "" "$INSTDIR\Phosphor.exe" 0

  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "Software\${APP}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayName" "${APP}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "Publisher" "Phosphor contributors"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\Phosphor.exe,0"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "URLInfoAbout" "https://github.com/mbgroen/Phosphor"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoRepair" 1

  ; Virtual machine console files (.vv, from Proxmox, oVirt and libvirt):
  ; offer Phosphor under "Open with", and open them by default only when no
  ; other program (virt-viewer) has claimed them.
  WriteRegStr HKLM "Software\Classes\Phosphor.vv" "" "Virtual machine console"
  WriteRegStr HKLM "Software\Classes\Phosphor.vv\DefaultIcon" "" "$INSTDIR\Phosphor.exe,0"
  WriteRegStr HKLM "Software\Classes\Phosphor.vv\shell\open\command" "" '"$INSTDIR\Phosphor.exe" "%1"'
  WriteRegStr HKLM "Software\Classes\.vv\OpenWithProgids" "Phosphor.vv" ""
  ReadRegStr $0 HKCR ".vv" ""
  StrCmp $0 "" 0 +2
    WriteRegStr HKLM "Software\Classes\.vv" "" "Phosphor.vv"
  ; Terminal recordings (.cast, asciinema): the same, Phosphor plays them.
  WriteRegStr HKLM "Software\Classes\Phosphor.cast" "" "Terminal recording"
  WriteRegStr HKLM "Software\Classes\Phosphor.cast\DefaultIcon" "" "$INSTDIR\Phosphor.exe,0"
  WriteRegStr HKLM "Software\Classes\Phosphor.cast\shell\open\command" "" '"$INSTDIR\Phosphor.exe" "%1"'
  WriteRegStr HKLM "Software\Classes\.cast\OpenWithProgids" "Phosphor.cast" ""
  ReadRegStr $0 HKCR ".cast" ""
  StrCmp $0 "" 0 +2
    WriteRegStr HKLM "Software\Classes\.cast" "" "Phosphor.cast"
  ; Connection files (.phr) are Phosphor's own.
  WriteRegStr HKLM "Software\Classes\Phosphor.connections" "" "Phosphor connections"
  WriteRegStr HKLM "Software\Classes\Phosphor.connections\DefaultIcon" "" "$INSTDIR\Phosphor.exe,0"
  WriteRegStr HKLM "Software\Classes\Phosphor.connections\shell\open\command" "" '"$INSTDIR\Phosphor.exe" "%1"'
  WriteRegStr HKLM "Software\Classes\.phr" "" "Phosphor.connections"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Section /o "Desktop shortcut" SecDesktop
  CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\Phosphor.exe" "" "$INSTDIR\Phosphor.exe" 0
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecApp} "The ${APP} program."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Put a ${APP} shortcut on the desktop."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  nsExec::Exec 'taskkill /im Phosphor.exe'
  Delete "$SMPROGRAMS\${APP}.lnk"
  Delete "$DESKTOP\${APP}.lnk"
  ; Your connections and settings (in %APPDATA%\Phosphor) are kept.
  RMDir /r "$INSTDIR"
  DeleteRegKey HKLM "${UNINSTALL_KEY}"
  DeleteRegKey HKLM "Software\${APP}"
  DeleteRegKey HKLM "Software\Classes\Phosphor.vv"
  DeleteRegKey HKLM "Software\Classes\Phosphor.connections"
  DeleteRegKey HKLM "Software\Classes\.phr"
  DeleteRegValue HKLM "Software\Classes\.vv\OpenWithProgids" "Phosphor.vv"
  ReadRegStr $0 HKLM "Software\Classes\.vv" ""
  StrCmp $0 "Phosphor.vv" 0 +2
    DeleteRegValue HKLM "Software\Classes\.vv" ""
  DeleteRegKey HKLM "Software\Classes\Phosphor.cast"
  DeleteRegValue HKLM "Software\Classes\.cast\OpenWithProgids" "Phosphor.cast"
  ReadRegStr $0 HKLM "Software\Classes\.cast" ""
  StrCmp $0 "Phosphor.cast" 0 +2
    DeleteRegValue HKLM "Software\Classes\.cast" ""
SectionEnd
