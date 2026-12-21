#pragma once

#include <zip.h>

#pragma warning(disable : 4738 5045 4710)

// Must be defined before anything (directly or transitively) includes <dinput.h>
#define DIRECTINPUT_VERSION 0x0800

// Exclude rarely-used stuff from Windows headers
#define WIN32_LEAN_AND_MEAN  

// This warning always fires when including Windows.h for some reason
#pragma warning(disable : 5039 4514 4820 4668)
#pragma warning(push)

// Windows Header Files
#include <windows.h>
#include <shlobj_core.h>
#include <commdlg.h>
#pragma comment(lib, "Comdlg32.lib")
#include <winhttp.h>
#pragma comment(lib, "windowscodecs.lib")
#include <objbase.h>
#pragma comment(lib, "winhttp.lib")


#pragma warning(pop)

#pragma warning(disable : 4701 4711)
#pragma warning(push)
#include <minhook/include/MinHook.h>
#pragma warning(pop)

// Architecture detection header file
#include <Utils/Arch.h>

// Disable all warnings emmitted by DirectX11
#pragma warning(disable : 4061 4365 4820 4365 4005 5029 5267 4201)
#pragma warning(push)

// DirectX (11 for TMCN, 9 otherwise)
#ifdef X64

#include <d3d11.h>
#include <dxgi.h>

#else

#include <d3d9.h>
#include <D3dx9tex.h>

#endif

#pragma warning(pop)

// dear ImGui
// No idea why this define is needed
#define IMGUI_DEFINE_MATH_OPERATORS
#ifdef TWINKIEX_EXPORTS
#define IMGUI_API __declspec(dllexport)
#define IMPLOT_API __declspec(dllexport)
#else
#define IMGUI_API __declspec(dllimport)
#define IMPLOT_API __declspec(dllimport)
#endif

// Disable all warnings emmitted by dear ImGui
#pragma warning(disable : 4191 4582 4774 5219)
#pragma warning(push)

#include <imgui/imgui.h>

#ifdef X86
#include <imgui/imgui_impl_dx9.h>
#else
#include <imgui/imgui_impl_dx11.h>
#endif

#include <imgui/imgui_impl_win32.h>
#include <imgui/imgui_internal.h>
#include <implot/implot.h>
#include <stb/stb_image.h>

#pragma warning(pop)

#include <TMText/ImGuiTMText.h>

#include <GlyphTable/IconsForkAwesome.h>
#include <GlyphTable/IconsKenney.h>

#pragma warning(disable : 4244)
#pragma warning(push)
#include <algorithm>
#pragma warning(pop)

#include <vector>

#include <cstdlib>

#include <Veridian/Veridian.h>

#include <dinput.h>
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")

#define _CRT_SECURE_NO_WARNINGS
#include <DiscordGameSDK/discord.h>
#undef _CRT_SECURE_NO_WARNINGS

#include <angelscript/sdk/angelscript/include/angelscript.h>
#include <angelscript/sdk/add_on/scriptbuilder/scriptbuilder.h>
#include <angelscript/sdk/add_on/scriptstdstring/scriptstdstring.h>
#include <angelscript/sdk/add_on/scriptarray/scriptarray.h>
#include <chrono>
#include <iostream>
#include <sstream>

using namespace std::chrono_literals;