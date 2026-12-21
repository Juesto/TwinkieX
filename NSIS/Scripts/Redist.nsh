!include "LogicLib.nsh"

!macro InstallRedist ARCH
    SetOverwrite off
    !if "${ARCH}" == "x64"
        File /oname=OpenAL64_bundled.dll "..\ReleaseDeps\Redist\soft_oal.x64.dll"
    !else
        File /oname=OpenAL32.dll "..\ReleaseDeps\Redist\soft_oal.x86.dll"
    !endif
    File "..\ReleaseDeps\Redist\OpenAL-Soft-LICENSE.txt"
    File /oname=d3dcompiler_47.dll "..\ReleaseDeps\Redist\d3dcompiler_47.${ARCH}.dll"
    SetOverwrite on
    InitPluginsDir
    SetOutPath $PLUGINSDIR
    File "..\ReleaseDeps\Redist\vc_redist.${ARCH}.exe"
    DetailPrint "Installing the Visual C++ runtime (${ARCH})"
    ExecWait '"$PLUGINSDIR\vc_redist.${ARCH}.exe" /install /quiet /norestart' $0
    DetailPrint "The Visual C++ runtime installer exited with code $0"
    ${If} $0 != 0
    ${AndIf} $0 != 1638
    ${AndIf} $0 != 3010
        MessageBox MB_OK|MB_ICONEXCLAMATION "The Visual C++ runtime could not be installed (code $0). TwinkieX needs it to load. You can install it from https://aka.ms/vs/17/release/vc_redist.${ARCH}.exe"
    ${EndIf}
!macroend
