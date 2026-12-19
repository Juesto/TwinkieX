// This file is for checking that the current build configuration is valid for the target game.
#pragma once

// _M_X64 is defined for x64
#ifdef _M_X64
#define X64
#else
#define X86
#endif

#ifdef X64
#define TWINKIEX_DLL ("TwinkieX64.dll")
#else
#define TWINKIEX_DLL ("TwinkieX86.dll")
#endif