!include "MUI2.nsh"
!include "Redist.nsh"
!include "Plugins.nsh"

Name "TwinkieX for TMCN"
OutFile "Output/TwinkieXTMCN.exe"
InstallDir "$PROGRAMFILES32\TrackmaniaChina\"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\..\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_LANGUAGE "English"

Section ""
    SetOutPath $INSTDIR
    File "..\..\Builds\x64\Release\TwinkieX64.dll"
    File "..\..\Builds\x64\Release\dinput8.dll"
    File "..\..\Builds\x64\Release\TwinkieX64.pdb"
    File "..\..\Builds\x64\Release\dinput8.pdb"
    File "..\ReleaseDeps\TMCN\discord_game_sdk.dll"
    File "..\ReleaseDeps\TMCN\TrackmaniaCN.exe"
    File "..\ReleaseDeps\TMCN\TrackmaniaUS.exe"
    File "..\ReleaseDeps\TMCN\README.txt"
    !insertmacro InstallRedist x64
    !insertmacro InstallPlugins
    SetOutPath "$DOCUMENTS\TwinkieX\"
    File /r "..\ReleaseDeps\DocumentsFolder\Fonts"
SectionEnd