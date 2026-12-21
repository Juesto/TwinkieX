#include "pch.h"
#include <Twinkie/TwinkIo/TwinkIo.h>
#include <Utils/Offsets.h>
#include <atomic>
#include <imgui/imgui.h>
#include <Twinkie/TwinkSettings/TwinkSettings.h>

namespace TwinkIoState
{
    DInput8GetDeviceStateFn oGetDeviceState[2] = {};
    DInput8GetDeviceDataFn  oGetDeviceData[2] = {};

    std::atomic<bool> BlockKeyboard{ false };
    std::atomic<bool> BlockMouse{ false };
};

void TwinkIo::Sync()
{
    bool Capturing = ImGui::GetCurrentContext() != nullptr and TwinkSettings::IsOverlayVisible();
    TwinkIoState::BlockKeyboard.store(Capturing and ImGui::GetIO().WantCaptureKeyboard, std::memory_order_relaxed);
    TwinkIoState::BlockMouse.store(Capturing and ImGui::GetIO().WantCaptureMouse, std::memory_order_relaxed);
}

static DWORD BlockedDeviceType(IDirectInputDevice8* Device)
{
    bool Keyboard = TwinkIoState::BlockKeyboard.load(std::memory_order_relaxed);
    bool Mouse = TwinkIoState::BlockMouse.load(std::memory_order_relaxed);
    if (not Keyboard and not Mouse) return 0;

    DIDEVCAPS Caps = {};
    Caps.dwSize = sizeof(Caps);
    if (FAILED(Device->GetCapabilities(&Caps))) return 0;

    DWORD Type = GET_DIDEVICE_TYPE(Caps.dwDevType);
    if (Type == DI8DEVTYPE_KEYBOARD and Keyboard) return Type;
    if (Type == DI8DEVTYPE_MOUSE and Mouse) return Type;
    return 0;
}

static bool KeepsBlockedEntry(DWORD Type, const DIDEVICEOBJECTDATA& Entry)
{
    bool Release = (Entry.dwData & 0x80) == 0;
    if (Type == DI8DEVTYPE_MOUSE) return Entry.dwOfs >= (DWORD)DIMOFS_BUTTON0 and Release;
    return Release;
}

template<int Variant>
static HRESULT WINAPI hkGetDeviceState(IDirectInputDevice8* Device, DWORD Size, LPVOID Data)
{
    HRESULT Result = TwinkIoState::oGetDeviceState[Variant](Device, Size, Data);
    if (SUCCEEDED(Result) and Data and BlockedDeviceType(Device)) ZeroMemory(Data, Size);
    return Result;
}

template<int Variant>
static HRESULT WINAPI hkGetDeviceData(IDirectInputDevice8* Device, DWORD ObjectSize, LPDIDEVICEOBJECTDATA Objects, LPDWORD Count, DWORD Flags)
{
    HRESULT Result = TwinkIoState::oGetDeviceData[Variant](Device, ObjectSize, Objects, Count, Flags);
    if (FAILED(Result) or not Objects or not Count or *Count == 0 or ObjectSize < sizeof(DIDEVICEOBJECTDATA)) return Result;

    DWORD Type = BlockedDeviceType(Device);
    if (not Type) return Result;

    DWORD Kept = 0;
    for (DWORD Idx = 0; Idx < *Count; Idx++)
    {
        uint8_t* Entry = (uint8_t*)Objects + (size_t)Idx * ObjectSize;
        if (not KeepsBlockedEntry(Type, *(const DIDEVICEOBJECTDATA*)Entry)) continue;
        if (Kept != Idx) memmove((uint8_t*)Objects + (size_t)Kept * ObjectSize, Entry, ObjectSize);
        Kept++;
    }
    *Count = Kept;
    return Result;
}

template<int Variant>
static void HookDeviceVtable(REFIID Iid)
{
    if (TwinkIoState::oGetDeviceState[Variant]) return;

    IDirectInput8W* Input = nullptr;
    if (FAILED(DirectInput8Create(GetModuleHandle(NULL), DIRECTINPUT_VERSION, Iid, (void**)&Input, NULL))) return;

    IDirectInputDevice8W* Device = nullptr;
    if (SUCCEEDED(Input->CreateDevice(GUID_SysKeyboard, &Device, NULL)))
    {
        Unprotect(VirtualPtr(9, (uintptr_t)Device), sizeof(uintptr_t));
        Unprotect(VirtualPtr(10, (uintptr_t)Device), sizeof(uintptr_t));

        TwinkIoState::oGetDeviceState[Variant] = (DInput8GetDeviceStateFn)VirtualWrite(9, (uintptr_t)Device, (uintptr_t)&hkGetDeviceState<Variant>);
        TwinkIoState::oGetDeviceData[Variant] = (DInput8GetDeviceDataFn)VirtualWrite(10, (uintptr_t)Device, (uintptr_t)&hkGetDeviceData<Variant>);

        Device->Release();
    }
    Input->Release();
}

void TwinkIo::Update()
{
    HookDeviceVtable<0>(IID_IDirectInput8A);
    HookDeviceVtable<1>(IID_IDirectInput8W);
}
