; DOWNHILL for Windows - the setup. Built by build.sh (make.py), which gives VERSION, OUTFILE, STAGE, the file lists and the rest.
; For the current user, no administrator rights. Switches: /S silent, /D=folder (last, no quotes), /UPDATE (the game's updater:
; leaves shortcuts alone, and a folder that was not installed by this setup stays that way), /RESTART (start the game after,
; when silent), /NODESKTOP. It is not signed.
Unicode true
!ifdef AMD64
  Target amd64-unicode
!endif
SetCompressor /SOLID lzma
SetCompressorDictSize 32

!include MUI2.nsh
!include LogicLib.nsh
!include FileFunc.nsh
!include x64.nsh
!include Sections.nsh
!include WordFunc.nsh

!define REGKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Downhill"
!define SITE "https://github.com/colemanuk82/downhill-windows"

Name "Downhill"
OutFile "${OUTFILE}"
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\Programs\Downhill"
InstallDirRegKey HKCU "Software\Downhill" "InstallDir"
BrandingText "Downhill ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "Downhill"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "Downhill setup"
VIAddVersionKey "CompanyName" "Coleman"
VIAddVersionKey "LegalCopyright" "MIT License"

Var Restart
Var Updating
Var Register
Var Shortcuts

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_WELCOMEFINISHPAGE_BITMAP "side.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "side.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_BITMAP "head.bmp"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TEXT "This puts Downhill ${VERSION} on this PC, for you only.$\r$\n$\r$\nIt needs 64-bit Windows 10 or 11 and a graphics driver with Vulkan 1.3.$\r$\n$\r$\nThe setup is not signed, so Windows may have warned you about it."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "notice.txt"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\Downhill.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Play Downhill now"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_COMPONENTS
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; the game's exe cannot be opened for writing while it runs: that is how an open game is noticed, whichever folder it is in.
; A silent setup waits up to a minute for the updater's game to close
!macro WaitForGame UN
Function ${UN}WaitForGame
  StrCpy $R1 0
  again:
  IfFileExists "$INSTDIR\Downhill.exe" 0 free
  ClearErrors
  FileOpen $R0 "$INSTDIR\Downhill.exe" a
  IfErrors busy
  FileClose $R0
  Goto free
  busy:
  IfSilent wait
  MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Downhill is running. Close the game, then choose Retry." IDRETRY again
  Abort
  wait:
  Sleep 500
  IntOp $R1 $R1 + 1
  IntCmp $R1 120 0 again
  SetErrorLevel 2
  Abort
  free:
FunctionEnd
!macroend
!insertmacro WaitForGame ""
!insertmacro WaitForGame "un."

; a shortcut to this copy, written down as ours. Somebody else's of the same name (another copy, made by hand) is left as it is,
; and ours goes beside it under a second name
!macro Link FOLDER VALUE
  ReadRegStr $R8 HKCU "${REGKEY}" "${VALUE}"
  ${If} $R8 == ""
    StrCpy $R8 "${FOLDER}\Downhill.lnk"
    ${If} ${FileExists} "$R8"
      StrCpy $R8 "${FOLDER}\Downhill (installed).lnk"
    ${EndIf}
  ${EndIf}
  CreateShortcut "$R8" "$INSTDIR\Downhill.exe"
  WriteRegStr HKCU "${REGKEY}" "${VALUE}" "$R8"
!macroend

Section "Downhill" SecGame
  SectionIn RO
  Call WaitForGame
  ; room first, so that a full disk does not leave half a game
  ${GetRoot} "$INSTDIR" $R0
  ${DriveSpace} "$R0\" "/D=F /S=K" $R1
  ${If} $R1 != ""
  ${AndIf} $R1 < ${NEED_KB}
    MessageBox MB_OK|MB_ICONSTOP "There is not enough room on $R0 for Downhill." /SD IDOK
    SetErrorLevel 3
    Call RestartOld
    Abort
  ${EndIf}

  ; registry and shortcuts: not for a folder that the updater is bringing up to date and that this setup never installed
  StrCpy $Register 1
  StrCpy $Shortcuts 1
  ${If} $Updating == 1
    StrCpy $Shortcuts 0
    ReadRegStr $R0 HKCU "${REGKEY}" "InstallLocation"
    ${If} $R0 != $INSTDIR
      StrCpy $Register 0
    ${EndIf}
  ${EndIf}

  ClearErrors
  SetOverwrite on
  !include "${WORK}\files.nsh"
  SetOutPath "$INSTDIR"
  !ifdef MUSIC_INCLUDE
    File "${STAGE}\music.dat"
  !endif
  !ifdef MUSIC_NONE
    Delete "$INSTDIR\music.dat"
  !endif
  ; the player's own folder: made once, and never touched again
  ${IfNot} ${FileExists} "$INSTDIR\music\*.*"
    CreateDirectory "$INSTDIR\music"
    File "/oname=music\Add your songs here.txt" "${STAGE}\music\Add your songs here.txt"
  ${EndIf}
  ${If} ${Errors}
    MessageBox MB_OK|MB_ICONSTOP "Not every file could be written. Run the setup again." /SD IDOK
    SetErrorLevel 4
    Call RestartOld
    Abort
  ${EndIf}

  ${If} $Register == 1
  ${OrIf} ${FileExists} "$INSTDIR\Uninstall Downhill.exe"
    WriteUninstaller "$INSTDIR\Uninstall Downhill.exe"
  ${EndIf}
  ${If} $Register == 1
    WriteRegStr HKCU "Software\Downhill" "InstallDir" "$INSTDIR"
    WriteRegStr HKCU "${REGKEY}" "DisplayName" "Downhill"
    WriteRegStr HKCU "${REGKEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${REGKEY}" "Publisher" "Coleman"
    WriteRegStr HKCU "${REGKEY}" "DisplayIcon" "$INSTDIR\Downhill.exe"
    WriteRegStr HKCU "${REGKEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${REGKEY}" "UninstallString" '"$INSTDIR\Uninstall Downhill.exe"'
    WriteRegStr HKCU "${REGKEY}" "QuietUninstallString" '"$INSTDIR\Uninstall Downhill.exe" /S'
    WriteRegStr HKCU "${REGKEY}" "URLInfoAbout" "${SITE}"
    WriteRegDWORD HKCU "${REGKEY}" "EstimatedSize" ${TOTAL_KB}
    WriteRegDWORD HKCU "${REGKEY}" "NoModify" 1
    WriteRegDWORD HKCU "${REGKEY}" "NoRepair" 1
    ${If} $Shortcuts == 1
      SetOutPath "$INSTDIR"
      !insertmacro Link "$SMPROGRAMS" "StartLink"
    ${EndIf}
  ${EndIf}
SectionEnd

Section "Desktop shortcut" SecDesktop
  ${If} $Register == 1
  ${AndIf} $Shortcuts == 1
    SetOutPath "$INSTDIR"
    !insertmacro Link "$DESKTOP" "DesktopLink"
  ${EndIf}
SectionEnd

Function RestartOld ; a silent update that could not be done: the player gets their game back
  ${If} $Restart == 1
  ${AndIf} ${Silent}
  ${AndIf} ${FileExists} "$INSTDIR\Downhill.exe"
    SetOutPath "$INSTDIR"
    Exec '"$INSTDIR\Downhill.exe"'
  ${EndIf}
FunctionEnd

Function .onInit
  StrCpy $Restart 0
  StrCpy $Updating 0
  ${GetParameters} $R0
  ClearErrors
  ${GetOptions} $R0 "/RESTART" $R1
  ${IfNot} ${Errors}
    StrCpy $Restart 1
  ${EndIf}
  ClearErrors
  ${GetOptions} $R0 "/UPDATE" $R1
  ${IfNot} ${Errors}
    StrCpy $Updating 1
  ${EndIf}
  ClearErrors
  ${GetOptions} $R0 "/NODESKTOP" $R1
  ${IfNot} ${Errors}
    !insertmacro UnselectSection ${SecDesktop}
  ${EndIf}
  ${IfNot} ${RunningX64}
    MessageBox MB_OKCANCEL|MB_ICONEXCLAMATION "Downhill needs 64-bit Windows and will not run on this PC.$\r$\nInstall anyway?" /SD IDCANCEL IDOK +2
    Abort
  ${EndIf}
  !ifdef FROM
    ; the small update: only over a game that has the mountains already
    ${IfNot} ${FileExists} "$INSTDIR\courses\*.course"
      Goto needed
    ${EndIf}
    !ifdef MUSIC_KEEP
      IfFileExists "$INSTDIR\music.dat" 0 needed
    !endif
    ClearErrors
    GetDLLVersion "$INSTDIR\Downhill.exe" $R1 $R2
    IfErrors needed
    IntOp $R3 $R1 >> 16
    IntOp $R4 $R1 & 0xFFFF
    IntOp $R5 $R2 >> 16
    StrCpy $R6 "$R3.$R4.$R5"
    ${VersionCompare} "$R6" "${FROM}" $R7
    ${If} $R7 != 2
      Return
    ${EndIf}
    needed:
    MessageBox MB_OK|MB_ICONSTOP "This update is for Downhill ${FROM} or later, installed already. Get the full setup from ${SITE}/releases." /SD IDOK
    SetErrorLevel 5
    Call RestartOld
    Abort
  !endif
FunctionEnd

Function .onInstSuccess
  ${If} $Restart == 1
  ${AndIf} ${Silent}
    SetOutPath "$INSTDIR"
    Exec '"$INSTDIR\Downhill.exe"'
  ${EndIf}
FunctionEnd

; ---------------------------------------------------------------- taking it away again: only what the setup put there
Section "un.Downhill" UnGame
  SectionIn RO
  Call un.WaitForGame
  ReadRegStr $R9 HKCU "${REGKEY}" "InstallLocation"
  !include "${WORK}\unfiles.nsh"
  Delete "$INSTDIR\music\Add your songs here.txt"
  RMDir "$INSTDIR\music" ; stays if it holds anything
  Delete "$INSTDIR\Uninstall Downhill.exe"
  RMDir "$INSTDIR"
  Delete "$LOCALAPPDATA\Downhill\update\Downhill-*.exe"
  Delete "$LOCALAPPDATA\Downhill\update\Downhill-*.part"
  RMDir "$LOCALAPPDATA\Downhill\update"
  RMDir "$LOCALAPPDATA\Downhill"
  ${If} $R9 == $INSTDIR ; not another copy's shortcuts and entry
    ; a shortcut this setup did not make stays, whatever its name
    ReadRegStr $R8 HKCU "${REGKEY}" "StartLink"
    ${If} $R8 != ""
      Delete "$R8"
    ${EndIf}
    ReadRegStr $R8 HKCU "${REGKEY}" "DesktopLink"
    ${If} $R8 != ""
      Delete "$R8"
    ${EndIf}
    DeleteRegKey HKCU "${REGKEY}"
    DeleteRegKey HKCU "Software\Downhill"
  ${EndIf}
SectionEnd

Section /o "un.Also remove my saves and settings" UnSaves
  RMDir /r "$APPDATA\Downhill"
SectionEnd
