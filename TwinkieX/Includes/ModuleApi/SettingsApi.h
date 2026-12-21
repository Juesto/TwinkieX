#pragma once
#include <Utils/Offsets.h>
#include <ModuleApi/SettingsSection.h>
#include <cstdint>
#include <string>
#include <vector>



namespace TwinkieX::SettingsApi
{
	TWINKIEX_API void Clear(Gecko::SettingsSection& Section);
	TWINKIEX_API bool GetBool(Gecko::SettingsSection& Section, const std::string& Key, bool Default = false);
	TWINKIEX_API int32_t GetInt(Gecko::SettingsSection& Section, const std::string& Key, int32_t Default = 0);
	TWINKIEX_API float GetFloat(Gecko::SettingsSection& Section, const std::string& Key, float Default = 0.0f);
	TWINKIEX_API std::string GetString(Gecko::SettingsSection& Section, const std::string& Key, const std::string& Default = "");
	TWINKIEX_API void SetBool(Gecko::SettingsSection& Section, const std::string& Key, bool Value);
	TWINKIEX_API void SetInt(Gecko::SettingsSection& Section, const std::string& Key, int32_t Value);
	TWINKIEX_API void SetFloat(Gecko::SettingsSection& Section, const std::string& Key, float Value);
	TWINKIEX_API void SetString(Gecko::SettingsSection& Section, const std::string& Key, const std::string& Value);
	TWINKIEX_API std::vector<std::string> GetKeys(Gecko::SettingsSection& Section);
}
