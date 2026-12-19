#pragma once
#include <string>
#include <imgui/imgui.h>
#include <Utils/Offsets.h>

TWINKIEX_API void ShowNotification(const std::string& Header, int TimeMs = 5000);

TWINKIEX_API void ShowNotification(const std::string& Header, const std::string& Text, int TimeMs = 5000);

TWINKIEX_API void ShowNotification(const std::string& Header, const std::string& Text, const ImVec4& Background, int TimeMs = 5000);
