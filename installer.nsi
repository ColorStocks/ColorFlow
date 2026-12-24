Unicode true
!include "MUI2.nsh"
Name "ColorFlow"
OutFile "ColorFlow-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\ColorFlow"
InstallDirRegKey HKCU "Software\ColorFlow" "Dir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "colorflow.ico"
!define MUI_UNICON "colorflow.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "installer.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "installer.bmp"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ColorFlow"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\ColorFlow.exe"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Section
  SetOutPath "$INSTDIR"
  File "dist\ColorFlow.exe"
  File "dist\ffmpeg.exe"
  File "dist\ffprobe.exe"
  File "dist\FFmpeg-LICENSE.txt"
  File "LICENSE"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\ColorFlow.lnk" "$INSTDIR\ColorFlow.exe"
  CreateShortcut "$DESKTOP\ColorFlow.lnk" "$INSTDIR\ColorFlow.exe"
  WriteRegStr HKCU "Software\ColorFlow" "Dir" "$INSTDIR"
  WriteRegStr HKCU "${UNKEY}" "DisplayName" "ColorFlow"
  WriteRegStr HKCU "${UNKEY}" "DisplayIcon" "$INSTDIR\ColorFlow.exe"
  WriteRegStr HKCU "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd
Section "Uninstall"
  Delete "$INSTDIR\ColorFlow.exe"
  Delete "$INSTDIR\ffmpeg.exe"
  Delete "$INSTDIR\ffprobe.exe"
  Delete "$INSTDIR\FFmpeg-LICENSE.txt"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\ColorFlow.lnk"
  Delete "$DESKTOP\ColorFlow.lnk"
  DeleteRegKey HKCU "${UNKEY}"
  DeleteRegKey HKCU "Software\ColorFlow"
SectionEnd
