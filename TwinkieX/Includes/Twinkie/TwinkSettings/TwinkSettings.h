#pragma once

#include <cstdint>
#include <string>

struct TwinkOptions
{
	std::string OverlayKey = "F3";
	int64_t PluginListType = 0;
	bool HideOverlayOnHiddenGameUi = false;
	bool AvoidPowersaving = true;
	bool LaggyPluginWarnings = true;
	bool LongFrameWarnings = false;

	bool ResetUiSettings = false;
	std::string ActiveStyle;

	bool DeveloperModeOnStartup = true;
	bool DeveloperMode = true;
	int64_t SignatureMode = 2;
	std::string RecentPlugin;
	bool VerboseCompileLog = false;
	bool ShowSettingVarNames = false;
	bool AllowScriptConflicts = false;
	int64_t ScriptTimeoutMs = 1000;
	bool ShowExecutingPluginInTitle = false;

	std::string AudioDevice;
	float AudioGain = 1.0f;

	bool ShowInputDebug = false;
};

namespace TwinkSettings
{
	void Register(TwinkOptions& Options);
	void Tick();
	void ApplyScriptEngineOptions();
	void EndFrame();
	void RenderWindow(bool& Open);
	bool IsOverlayVisible();
	bool IsOverlayKeyPressed();
	std::string OverlayKeyName();
	void ResetUiSettingsIfRequested();
	void SetExecutingPlugin(const std::u8string& Name);
	void Shutdown();
}
