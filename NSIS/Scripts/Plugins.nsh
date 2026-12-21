!macro InstallPlugins
    SetOutPath "$INSTDIR\TwinkieX\Scripts"
    File /nonfatal /r /x .gitkeep "..\ReleaseDeps\Plugins\*.*"
!macroend
