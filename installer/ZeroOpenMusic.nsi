Unicode True
!include "MUI2.nsh"
!include "LogicLib.nsh"

!ifndef PROJECT_DIR
  !define PROJECT_DIR ".."
!endif
!ifndef RELEASE_DIR
  !define RELEASE_DIR "${PROJECT_DIR}/../release/ZeroOpenMusic_v1.6.0"
!endif
!ifndef OUTFILE
  !define OUTFILE "${PROJECT_DIR}/../ZeroOpenMusic_v1.6.0_Setup.exe"
!endif

!define APP_NAME "Zero Open Music"
!define APP_VERSION "1.6.0"
!define APP_PUBLISHER "doubao30"
!define APP_EXE "Zero Open Music.exe"
!define APP_UNINSTALL "Uninstall Zero Open Music.exe"
!define APP_REGKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ZeroOpenMusic"

Name "${APP_NAME}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\Zero Open Music"
InstallDirRegKey HKCU "Software\ZeroOpenMusic" "InstallDir"
RequestExecutionLevel user
ShowInstDetails show
ShowUninstDetails show
BrandingText "Zero Open Music"
SetCompressor /SOLID lzma

VIProductVersion "1.6.0.0"
VIAddVersionKey /LANG=2052 "ProductName" "${APP_NAME}"
VIAddVersionKey /LANG=2052 "ProductVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=2052 "FileVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=2052 "FileDescription" "${APP_NAME} 安装程序"
VIAddVersionKey /LANG=2052 "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey /LANG=2052 "LegalCopyright" "GPL-3.0 · doubao30"
VIAddVersionKey /LANG=2052 "OriginalFilename" "ZeroOpenMusic_v${APP_VERSION}_Setup.exe"

!define MUI_ICON "${PROJECT_DIR}/assets/app.ico"
!define MUI_UNICON "${PROJECT_DIR}/assets/app.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "立即运行 ${APP_NAME}"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${PROJECT_DIR}/installer/sidebar.bmp"

!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "SimpChinese"

Section "Zero Open Music" SecMain
  SetOutPath "$INSTDIR"
  SetOverwrite on
  File /r "${RELEASE_DIR}/*.*"
  WriteUninstaller "$INSTDIR\${APP_UNINSTALL}"

  CreateDirectory "$SMPROGRAMS\Zero Open Music"
  CreateShortcut "$SMPROGRAMS\Zero Open Music\Zero Open Music.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
  CreateShortcut "$DESKTOP\Zero Open Music.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0

  WriteRegStr HKCU "Software\ZeroOpenMusic" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${APP_REGKEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "${APP_REGKEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "${APP_REGKEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKCU "${APP_REGKEY}" "DisplayIcon" "$INSTDIR\${APP_EXE}"
  WriteRegStr HKCU "${APP_REGKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${APP_REGKEY}" "UninstallString" '"$INSTDIR\${APP_UNINSTALL}"'
  WriteRegStr HKCU "${APP_REGKEY}" "QuietUninstallString" '"$INSTDIR\${APP_UNINSTALL}" /S'
  WriteRegDWORD HKCU "${APP_REGKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${APP_REGKEY}" "NoRepair" 1
  WriteRegDWORD HKCU "${APP_REGKEY}" "EstimatedSize" 38000
SectionEnd

Section "Uninstall"
  Delete "$DESKTOP\Zero Open Music.lnk"
  Delete "$SMPROGRAMS\Zero Open Music\Zero Open Music.lnk"
  RMDir "$SMPROGRAMS\Zero Open Music"
  RMDir /r "$INSTDIR"
  DeleteRegKey HKCU "${APP_REGKEY}"
  DeleteRegKey HKCU "Software\ZeroOpenMusic"
SectionEnd
