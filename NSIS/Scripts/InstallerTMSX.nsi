!include "MUI2.nsh"
!include "Redist.nsh"
!include "Plugins.nsh"

Name "TwinkieX for TMSX"
OutFile "Output/TwinkieXTMSX.exe"
InstallDir "$PROGRAMFILES32\TrackMania Sunrise\"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\..\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_LANGUAGE "English"

Section ""
    SetOutPath $INSTDIR
    File "..\..\Builds\Win32\Release\TwinkieX86.dll"
    File "..\..\Builds\Win32\Release\dinput8.dll"
    File "..\..\Builds\Win32\Release\TwinkieX86.pdb"
    File "..\..\Builds\Win32\Release\dinput8.pdb"
    File "..\ReleaseDeps\TMSX\discord_game_sdk.dll"
    !insertmacro InstallRedist x86
    !insertmacro InstallPlugins
    SetOutPath "$DOCUMENTS\TwinkieX\"
    File /r "..\ReleaseDeps\DocumentsFolder\Fonts"
SectionEnd