#pragma once
#include <Utils/Offsets.h>
#include <ModuleApi/SettingsSection.h>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class IModule;


namespace TwinkieX::Settings
{
	struct Options
	{
		std::string Key;
		std::string Description;
		std::string Category;
		std::optional<double> Min;
		std::optional<double> Max;
		std::optional<double> Step;
		bool Drag = false;
		bool Color = false;
		bool Multiline = false;
		bool Password = false;
		bool Hidden = false;
		const bool* If = nullptr;
		bool NegateIf = false;
		const bool* EnableIf = nullptr;
		bool NegateEnableIf = false;
		std::function<void()> BeforeRender;
		std::function<void()> AfterRender;
	};

	TWINKIEX_API void Add(IModule& Module, bool& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void Add(IModule& Module, int8_t& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void Add(IModule& Module, int16_t& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void Add(IModule& Module, int32_t& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void Add(IModule& Module, uint8_t& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void Add(IModule& Module, uint16_t& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void Add(IModule& Module, uint32_t& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void Add(IModule& Module, float& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void Add(IModule& Module, double& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void Add(IModule& Module, std::string& Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void AddVec2(IModule& Module, float* Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void AddVec3(IModule& Module, float* Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void AddVec4(IModule& Module, float* Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void AddInt2(IModule& Module, int32_t* Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void AddInt3(IModule& Module, int32_t* Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void AddNat2(IModule& Module, uint32_t* Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void AddNat3(IModule& Module, uint32_t* Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void AddQuat(IModule& Module, float* Value, const std::string& Name, const Options& Setting = {});
	TWINKIEX_API void AddEnum(IModule& Module, int32_t& Value, const std::string& Name, const std::vector<std::pair<std::string, int32_t>>& Values, const Options& Setting = {});
	TWINKIEX_API void AddTab(IModule& Module, const std::string& Name, std::function<void()> Render, const std::string& Icon = "", int32_t Order = 0);
	TWINKIEX_API void Reset(IModule& Module, const std::string& Key);
	TWINKIEX_API Gecko::SettingsSection& Section(IModule& Module);
	TWINKIEX_API void Save(IModule& Module);
	TWINKIEX_API void OpenSettings(IModule& Module);
}
