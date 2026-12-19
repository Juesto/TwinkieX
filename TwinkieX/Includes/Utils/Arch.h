// This file is for checking that the current build configuration is valid for the target game.
#pragma once

// _M_X64 is defined for x64
#ifdef _M_X64
#define X64
#else
#define X86
#endif

#ifdef X64
#define TWINKIEX_DLL ("Twinkie" "X64" ".dll")
#define TWINKIEX_DLLW (L"Twinkie" "X64" L".dll")
#else
#define TWINKIEX_DLL ("Twinkie" "X86" ".dll")
#define TWINKIEX_DLLW (L"Twinkie" "X86" L".dll")
#endif