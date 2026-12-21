#include "pch.h"
#include <Twinkie/TwinkSettings/TwinkSettings.h>
#include <Twinkie/Twinkie.h>
#include <Utils/Folders.h>
#include <Twinkie/TwinkNotifications/TwinkNotifications.h>
#include <Gecko/ScriptManager.h>
#include <Gecko/Exports/Audio/Audio.h>
#include <Gecko/Exports/Meta/Meta.h>
#include <Gecko/Exports/imgui/ExportImgui.h>
#include <Gecko/Exports/imgui/Font/Font.h>
#include <Gecko/Exports/imgui/Texture/Texture.h>
#include <Gecko/Exports/Global/MemoryBuffer/MemoryBuffer.h>
#include <Gecko/Exports/Json/ExportJson.h>
#include <Gecko/Exports/Net/Http/HttpReq.h>
#include <Gecko/Exports/Net/Socket.h>
#include <Gecko/Exports/Nvg/ExportNvg.h>
#include <Gecko/Exports/IO/ExportIO.h>
#include <shellapi.h>
#include <algorithm>
#include <atomic>

namespace TwinkSettings
{
	static constexpr double s_LaggyFrameMs = 3.0;
	static constexpr uint32_t s_LaggyFrames = 300;
	static constexpr double s_LongFrameMs = 100.0;
	static constexpr double s_LongFrameCooldown = 30.0;
	static constexpr const char* s_PagePrefix = "TwinkieX:";
	static constexpr const char* s_Pages[] = { "General", "Overlay", "Script engine", "Audio", "Plugins", "Debug" };
	static constexpr const char* s_PluginListTypes[] = { "Categorized with named separators", "Categorized with separators", "Uncategorized" };
	static constexpr const char* s_LegacySections[] = { "Twinkie", "Scripting", "Overlay", "Modules", "PluginsFavorited", "PluginsEnabled", "TwinkieX" };

	static TwinkOptions* s_Options = nullptr;
	static std::atomic<bool> s_GameUiAllowsOverlay{ true };
	static ImGuiKey s_OverlayKey = ImGuiKey_F3;
	static std::string s_ResolvedKeyName;
	static bool s_PowersavingApplied = false;
	static bool s_PowersavingState = false;
	static bool s_StyleApplied = false;
	static bool s_StylesListed = false;
	static std::vector<std::string> s_Styles;
	static std::vector<std::string> s_AudioDevices;
	static std::u8string s_TitlePlugin;
	static std::wstring s_OriginalTitle;
	static bool s_TitleChanged = false;
	static bool s_SettingTitle = false;
	static std::u8string s_DeleteConfirm;
	static std::u8string s_PendingDelete;

	struct SidebarEntry
	{
		std::string Section;
		std::string Label;
		std::string Category;
	};

	struct PluginRow
	{
		std::string Name;
		IModule* Module = nullptr;
		size_t ScriptIdx = 0;
	};

	static std::string ToStr(const std::u8string& Text)
	{
		return std::string((const char*)Text.data(), Text.size());
	}

	static std::filesystem::path ToPath(const std::string& Text)
	{
		return std::filesystem::path(std::u8string((const char8_t*)Text.data(), Text.size()));
	}

	static std::wstring ToWide(const std::u8string& Text)
	{
		if (Text.empty()) return {};
		int Length = MultiByteToWideChar(CP_UTF8, 0, (const char*)Text.data(), (int)Text.size(), nullptr, 0);
		std::wstring Result((size_t)(std::max)(Length, 0), L'\0');
		if (Length > 0) MultiByteToWideChar(CP_UTF8, 0, (const char*)Text.data(), (int)Text.size(), Result.data(), Length);
		return Result;
	}

	static std::string Lower(std::string Text)
	{
		std::transform(Text.begin(), Text.end(), Text.begin(), [](char C) { return (char)std::tolower((unsigned char)C); });
		return Text;
	}

	static void HelpMarker(const char* Text)
	{
		ImGui::SameLine();
		ImGui::TextDisabled(ICON_FK_QUESTION_CIRCLE);
		ImGui::SetItemTooltip("%s", Text);
	}

	static void Stat(const char* Label, const std::string& Value)
	{
		std::string Line = std::format("{}: {}", Label, Value);
		ImGui::TextUnformatted(Line.c_str());
	}

	static void Stat(const char* Label, int64_t Value)
	{
		Stat(Label, std::to_string(Value));
	}

	static bool IsKeyboardKey(int Key)
	{
		return Key >= ImGuiKey_NamedKey_BEGIN and Key < ImGuiKey_GamepadStart;
	}

	static void ResolveOverlayKey()
	{
		if (s_ResolvedKeyName == s_Options->OverlayKey) return;
		s_ResolvedKeyName = s_Options->OverlayKey;
		s_OverlayKey = ImGuiKey_F3;
		for (int Key = ImGuiKey_NamedKey_BEGIN; IsKeyboardKey(Key); Key++)
		{
			if (s_Options->OverlayKey != ImGui::GetKeyName((ImGuiKey)Key)) continue;
			s_OverlayKey = (ImGuiKey)Key;
			return;
		}
	}

	static std::filesystem::path StylesFolder()
	{
		return Folders::Ensure(gTwinkie.DocumentsFolderPath / "TwinkieX" / "Styles");
	}

	static void RefreshStyles()
	{
		s_StylesListed = true;
		s_Styles.clear();
		std::error_code Error;
		for (const auto& Entry : std::filesystem::directory_iterator(StylesFolder(), Error))
		{
			if (not Entry.is_regular_file(Error) or Lower(ToStr(Entry.path().extension().u8string())) != ".toml") continue;
			s_Styles.push_back(ToStr(Entry.path().filename().u8string()));
		}
		std::sort(s_Styles.begin(), s_Styles.end(), [](const std::string& A, const std::string& B) { return Lower(A) < Lower(B); });
	}

	static void ApplyStyle(const std::string& Name)
	{
		Gecko::Exports::Meta::UseOverlayStyle(Name.empty() ? std::filesystem::path() : StylesFolder() / ToPath(Name));
	}

	static void OpenFolder(const std::filesystem::path& Folder)
	{
		std::error_code Error;
		std::filesystem::create_directories(Folder, Error);
		ShellExecuteW(nullptr, L"open", Folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}

	static void RestoreTitle()
	{
		if (not s_TitleChanged) return;
		s_TitleChanged = false;
		s_TitlePlugin.clear();
		if (TwinkUiState::Window) SetWindowTextW(TwinkUiState::Window, s_OriginalTitle.c_str());
	}

	static bool SendToRecycleBin(const std::filesystem::path& Target)
	{
		std::wstring From = Target.wstring();
		From.push_back(L'\0');
		SHFILEOPSTRUCTW Operation = {};
		Operation.wFunc = FO_DELETE;
		Operation.pFrom = From.c_str();
		Operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
		return SHFileOperationW(&Operation) == 0 and not Operation.fAnyOperationsAborted;
	}

	static void ProcessPendingDelete()
	{
		if (s_PendingDelete.empty() or not Gecko::TheScriptManager) return;
		std::u8string Id = std::move(s_PendingDelete);
		s_PendingDelete.clear();

		Gecko::Script* Target = Gecko::TheScriptManager->FindScript(std::string_view((const char*)Id.data(), Id.size()));
		if (not Target or Target->FromApplicationFolder or Target->Manifest.Essential) return;

		std::string Name = ToStr(Target->DisplayName);
		std::filesystem::path Path = Target->ScriptPath;
		Gecko::TheScriptManager->UnloadScript(*Target);
		Veridian::Unregister("PluginsFavorited", ToStr(Id));

		if (not SendToRecycleBin(Path))
		{
			Target->LoadError = "Couldn't be deleted";
			LoggertAngelscript.warn(LogFormat("[{}] Couldn't move {} to the Recycle Bin", ToStr(Id), ToStr(Path.u8string())));
			ShowNotification(std::format("Couldn't delete {}", Name), "It's unloaded, but its files are still there.");
			return;
		}

		Target->Deleted = true;
		Target->LoadError = "Deleted";
		LoggertAngelscript.print(LogFormat("[{}] Deleted: moved {} to the Recycle Bin", ToStr(Id), ToStr(Path.u8string())));
		ShowNotification(std::format("Deleted {}", Name), "Its files are in the Recycle Bin.");
	}

	void Register(TwinkOptions& Options)
	{
		s_Options = &Options;
		using enum Veridian::VSettingType;
		auto Add = [](const char* Name, Veridian::VSettingType Type, void* Value) { Veridian::Register("TwinkieX", Name, Name, Type, Value, true); };

		Add("OverlayKey", VString, &Options.OverlayKey);
		Add("PluginListType", VInt, &Options.PluginListType);
		Add("HideOverlayOnHiddenGameUi", VBool, &Options.HideOverlayOnHiddenGameUi);
		Add("AvoidPowersaving", VBool, &Options.AvoidPowersaving);
		Add("LaggyPluginWarnings", VBool, &Options.LaggyPluginWarnings);
		Add("LongFrameWarnings", VBool, &Options.LongFrameWarnings);
		Add("ResetUiSettings", VBool, &Options.ResetUiSettings);
		Add("ActiveStyle", VString, &Options.ActiveStyle);
		Add("DeveloperModeOnStartup", VBool, &Options.DeveloperModeOnStartup);
		Add("VerboseCompileLog", VBool, &Options.VerboseCompileLog);
		Add("ShowSettingVarNames", VBool, &Options.ShowSettingVarNames);
		Add("AllowScriptConflicts", VBool, &Options.AllowScriptConflicts);
		Add("ScriptTimeoutMs", VInt, &Options.ScriptTimeoutMs);
		Add("ShowExecutingPluginInTitle", VBool, &Options.ShowExecutingPluginInTitle);
		Add("AudioDevice", VString, &Options.AudioDevice);
		Add("AudioGain", VFloat, &Options.AudioGain);
		Add("ShowInputDebug", VBool, &Options.ShowInputDebug);
		Add("RecentPlugin", VString, &Options.RecentPlugin);

		Options.SignatureMode = Options.DeveloperModeOnStartup ? 2 : 1;
		Options.DeveloperMode = Options.SignatureMode == 2;
	}

	void Shutdown()
	{
		SetThreadExecutionState(ES_CONTINUOUS);
		RestoreTitle();
	}

	void ApplyScriptEngineOptions()
	{
		Gecko::ScriptManager* Manager = Gecko::TheScriptManager;
		if (not s_Options or not Manager) return;
		Manager->TimeoutDurationMs = std::chrono::milliseconds((std::max)(s_Options->ScriptTimeoutMs, int64_t{ 0 }));
		Manager->VerboseCompileLog = s_Options->VerboseCompileLog;
		Manager->AllowScriptConflicts = s_Options->AllowScriptConflicts;
		Manager->SignatureMode = s_Options->SignatureMode;
	}

	void Tick()
	{
		if (not s_Options) return;
		TwinkOptions& Options = *s_Options;

		ResolveOverlayKey();
		ApplyScriptEngineOptions();

		Gecko::Exports::Audio::SetDevice(Options.AudioDevice);
		Gecko::Exports::Audio::SetMasterGain(Options.AudioGain);

		if (not s_PowersavingApplied or s_PowersavingState != Options.AvoidPowersaving)
		{
			s_PowersavingApplied = true;
			s_PowersavingState = Options.AvoidPowersaving;
			SetThreadExecutionState(Options.AvoidPowersaving ? ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED : ES_CONTINUOUS);
		}

		if (not s_StyleApplied)
		{
			s_StyleApplied = true;
			if (not Options.ActiveStyle.empty()) ApplyStyle(Options.ActiveStyle);
		}

		if (not Options.ShowExecutingPluginInTitle) RestoreTitle();

		s_GameUiAllowsOverlay = not Options.HideOverlayOnHiddenGameUi or Gecko::Exports::ImGui::IsGameUiVisible();

		ProcessPendingDelete();
	}

	void EndFrame()
	{
		if (not s_Options or not Gecko::TheScriptManager) return;
		TwinkOptions& Options = *s_Options;
		double Now = ImGui::GetTime();

		for (Gecko::Script& Plugin : Gecko::TheScriptManager->AllScripts())
		{
			double FrameTime = Plugin.FrameTimeMs;
			Plugin.FrameTimeMs = 0.0;
			Plugin.AverageFrameTimeMs = Plugin.AverageFrameTimeMs * 0.95 + FrameTime * 0.05;
			Plugin.LongestFrameTimeMs = (std::max)(Plugin.LongestFrameTimeMs, FrameTime);

			if (not Plugin.Enabled or not Plugin.LoadError.empty())
			{
				Plugin.SlowFrames = 0;
				continue;
			}

			Plugin.SlowFrames = Plugin.AverageFrameTimeMs > s_LaggyFrameMs ? Plugin.SlowFrames + 1 : 0;
			if (Options.LaggyPluginWarnings and not Plugin.LaggyWarned and Plugin.SlowFrames >= s_LaggyFrames)
			{
				Plugin.LaggyWarned = true;
				ShowNotification(std::format("{} is slowing the game down", ToStr(Plugin.DisplayName)), std::format("It takes {:.1f} ms per frame on average.", Plugin.AverageFrameTimeMs), 8000);
			}

			if (Options.LongFrameWarnings and FrameTime >= s_LongFrameMs and Now - Plugin.LongFrameWarnedAt > s_LongFrameCooldown)
			{
				Plugin.LongFrameWarnedAt = Now;
				ShowNotification(std::format("{} took a very long frame", ToStr(Plugin.DisplayName)), std::format("It ran for {:.0f} ms in one frame.", FrameTime), 8000);
			}
		}
	}

	bool IsOverlayVisible()
	{
		return TwinkUiState::RenderUi and not TwinkUiState::ShutDown and s_GameUiAllowsOverlay.load(std::memory_order_relaxed);
	}

	bool IsOverlayKeyPressed()
	{
		return ImGui::IsKeyPressed(s_OverlayKey, false);
	}

	std::string OverlayKeyName()
	{
		return s_Options ? s_Options->OverlayKey : std::string("F3");
	}

	void ResetUiSettingsIfRequested()
	{
		if (not s_Options or not s_Options->ResetUiSettings) return;
		s_Options->ResetUiSettings = false;
		if (Veridian::VastVeridian) Veridian::VastVeridian->Save();

		const char* IniFilename = ImGui::GetIO().IniFilename;
		if (not IniFilename) return;
		std::error_code Error;
		std::filesystem::remove(std::filesystem::path(IniFilename), Error);
		LoggertTwink.print(u8"Reset the overlay's window layout");
	}

	void SetExecutingPlugin(const std::u8string& Name)
	{
		if (not s_Options or not s_Options->ShowExecutingPluginInTitle or s_SettingTitle or not TwinkUiState::Window) return;
		if (Name == s_TitlePlugin) return;
		if (GetWindowThreadProcessId(TwinkUiState::Window, nullptr) != GetCurrentThreadId()) return;

		s_SettingTitle = true;
		if (not s_TitleChanged)
		{
			wchar_t Buffer[512] = {};
			GetWindowTextW(TwinkUiState::Window, Buffer, (int)std::size(Buffer));
			s_OriginalTitle = Buffer;
			s_TitleChanged = true;
		}
		s_TitlePlugin = Name;
		std::wstring Title = Name.empty() ? s_OriginalTitle : s_OriginalTitle + L" - " + ToWide(Name);
		SetWindowTextW(TwinkUiState::Window, Title.c_str());
		s_SettingTitle = false;
	}

	static std::string PageSection(size_t Page)
	{
		return std::string(s_PagePrefix) + s_Pages[Page];
	}

	static bool IsLegacySection(const std::string& Section)
	{
		return std::find_if(std::begin(s_LegacySections), std::end(s_LegacySections), [&Section](const char* Name) { return Section == Name; }) != std::end(s_LegacySections);
	}

	static std::vector<SidebarEntry> SidebarEntries(int64_t ListType)
	{
		std::vector<SidebarEntry> Entries;
		for (const std::string& Section : Veridian::GetSectionOrder())
		{
			if (IsLegacySection(Section) or Section.starts_with(s_PagePrefix) or not Veridian::IsSectionVisible(Section)) continue;
			std::string Category = Veridian::GetSectionCategory(Section);
			Entries.push_back({ Section, Veridian::GetSectionFacingName(Section), Category.empty() ? "Uncategorized" : Category });
		}

		std::sort(Entries.begin(), Entries.end(), [ListType](const SidebarEntry& A, const SidebarEntry& B)
		{
			if (ListType != 2)
			{
				bool AUncategorized = A.Category == "Uncategorized", BUncategorized = B.Category == "Uncategorized";
				if (AUncategorized != BUncategorized) return BUncategorized;
				std::string ACategory = Lower(A.Category), BCategory = Lower(B.Category);
				if (ACategory != BCategory) return ACategory < BCategory;
			}
			return Lower(A.Label) < Lower(B.Label);
		});
		return Entries;
	}

	static void RenderSidebar(std::string& Active, const std::vector<SidebarEntry>& Entries, int64_t ListType)
	{
		for (size_t Page = 0; Page < std::size(s_Pages); Page++)
		{
			std::string Section = PageSection(Page);
			if (ImGui::Selectable(s_Pages[Page], Active == Section)) Veridian::SetActiveSection(Active = Section);
		}

		const std::string* LastCategory = nullptr;
		for (const SidebarEntry& Entry : Entries)
		{
			if (ListType == 2)
			{
				if (not LastCategory) ImGui::Separator();
			}
			else if (not LastCategory or *LastCategory != Entry.Category)
			{
				if (ListType == 0) ImGui::SeparatorText(Entry.Category.c_str());
				else ImGui::Separator();
			}
			LastCategory = &Entry.Category;

			std::string Label = std::format(ICON_FK_WRENCH " {}##{}", Entry.Label, Entry.Section);
			if (ImGui::Selectable(Label.c_str(), Active == Entry.Section)) Veridian::SetActiveSection(Active = Entry.Section);
		}
	}

	static void RenderGeneral(TwinkOptions& Options)
	{
		if (ImGui::BeginCombo("Overlay key", Options.OverlayKey.c_str()))
		{
			for (int Key = ImGuiKey_NamedKey_BEGIN; IsKeyboardKey(Key); Key++)
			{
				const char* Name = ImGui::GetKeyName((ImGuiKey)Key);
				if (ImGui::Selectable(Name, Options.OverlayKey == Name)) Options.OverlayKey = Name;
			}
			ImGui::EndCombo();
		}

		int ListType = (int)std::clamp(Options.PluginListType, int64_t{ 0 }, (int64_t)std::size(s_PluginListTypes) - 1);
		if (ImGui::Combo("Plugin list type", &ListType, s_PluginListTypes, (int)std::size(s_PluginListTypes))) Options.PluginListType = ListType;
		HelpMarker("How the plugin pages are grouped in this window's sidebar.");

		ImGui::Checkbox("Hide overlay on hidden game UI", &Options.HideOverlayOnHiddenGameUi);
		HelpMarker("Hides the overlay while the game's own interface is hidden.");

		ImGui::Separator();
		ImGui::Checkbox("Avoid Windows powersaving", &Options.AvoidPowersaving);
		HelpMarker("Keeps the screen on and stops Windows from sleeping while the game runs.");

		ImGui::Separator();
		ImGui::Checkbox("Show \"laggy plugin\" warnings", &Options.LaggyPluginWarnings);
		HelpMarker(std::format("Warns once when a plugin takes more than {:.0f} ms per frame on average.", s_LaggyFrameMs).c_str());
		ImGui::Checkbox("Show warning when a plugin takes a very long frame time", &Options.LongFrameWarnings);
		HelpMarker(std::format("Warns when a plugin runs for more than {:.0f} ms in one frame.", s_LongFrameMs).c_str());
	}

	static void RenderOverlay(TwinkOptions& Options)
	{
		TwinkUi& Ui = gTwinkie.UiMgr;

		ImGui::Checkbox("Reset internal UI settings on next startup", &Options.ResetUiSettings);
		HelpMarker("Forgets the position and size of every window, and the docking layout, the next time the game starts.");

		ImGui::Separator();
		ImGui::Checkbox("Enable window collapsing", &Ui.EnableWindowCollapsing);
		ImGui::Checkbox("Enable window docking", &Ui.EnableWindowDocking);
		ImGui::Checkbox("Enable window docking with shift", &Ui.EnableWindowDockingWithShift);

		float Scale = Ui.UiScale;
		if (ImGui::InputFloat("UI scale", &Scale, 0.05f, 0.25f, "%.3f")) Ui.UiScale = std::clamp(Scale, 0.5f, 3.0f);
		Veridian::RenderSetting("Twinkie", "FontPath");

		ImGui::Separator();
		ImGui::TextWrapped("You can create custom styles for the entire overlay. This affects all interfaces and plugins.");
		if (not s_StylesListed) RefreshStyles();

		if (ImGui::Button(ICON_FK_LIST " Refresh styles list")) RefreshStyles();
		ImGui::SameLine();
		if (ImGui::Button(ICON_FK_FOLDER_OPEN " Open styles folder")) OpenFolder(StylesFolder());
		ImGui::SameLine();
		if (ImGui::Button(ICON_FK_REFRESH " Reload style")) ApplyStyle(Options.ActiveStyle);

		if (ImGui::BeginListBox("Active style"))
		{
			if (ImGui::Selectable("Default", Options.ActiveStyle.empty()))
			{
				Options.ActiveStyle.clear();
				ApplyStyle(Options.ActiveStyle);
			}
			for (const std::string& Style : s_Styles)
			{
				if (not ImGui::Selectable(Style.c_str(), Options.ActiveStyle == Style)) continue;
				Options.ActiveStyle = Style;
				ApplyStyle(Options.ActiveStyle);
			}
			ImGui::EndListBox();
		}
		std::string Folder = ToStr(StylesFolder().u8string());
		ImGui::TextDisabled("Styles are .toml files in %s", Folder.c_str());
	}

	static void RenderScriptEngine(TwinkOptions& Options)
	{
		ImGui::Checkbox("Enable developer mode on startup", &Options.DeveloperModeOnStartup);
		HelpMarker("Starts in the Developer signature mode, which loads plugin folders, shows the Developer menu, and makes Meta::IsDeveloperMode() return true. Otherwise TwinkieX starts in the Regular signature mode. Twinkie > Signature Mode switches right away.");

		ImGui::Checkbox("Verbose script compilation log", &Options.VerboseCompileLog);
		HelpMarker("Logs every file that's compiled, and the compiler's information messages.");
		ImGui::Checkbox("Show setting variable names", &Options.ShowSettingVarNames);
		HelpMarker("Shows the script variable behind each plugin setting.");
		ImGui::Checkbox("Allow script conflicts (not recommended)", &Options.AllowScriptConflicts);
		HelpMarker("Loads a plugin even when another plugin says it conflicts with it. It applies to plugins loaded after you change it.");

		ImGui::Separator();
		Veridian::RenderSetting("Scripting", "PreferredEditor");

		int Timeout = (int)std::clamp(Options.ScriptTimeoutMs, int64_t{ 0 }, int64_t{ 600000 });
		if (ImGui::InputInt("Script execution timeout", &Timeout, 100, 1000)) Options.ScriptTimeoutMs = std::clamp(Timeout, 0, 600000);
#ifdef _DEBUG
		HelpMarker("How long, in milliseconds, a plugin callback can run without yielding before the plugin is stopped. 0 turns it off. A plugin's own limit in its info.toml comes first. Debug builds don't enforce it.");
#else
		HelpMarker("How long, in milliseconds, a plugin callback can run without yielding before the plugin is stopped. 0 turns it off. A plugin's own limit in its info.toml comes first.");
#endif

		ImGui::Checkbox("Show executing plugin in window title", &Options.ShowExecutingPluginInTitle);
		HelpMarker("Puts the name of the plugin that's running in the game's window title, so you can tell which plugin froze the game. It slows plugins down a little.");
	}

	static std::string DeviceLabel(const std::string& Device)
	{
		constexpr std::string_view Prefix = "OpenAL Soft on ";
		return Device.starts_with(Prefix) ? Device.substr(Prefix.size()) : Device;
	}

	static void RenderAudio(TwinkOptions& Options)
	{
		Gecko::Exports::Audio::DeviceInfo Info = Gecko::Exports::Audio::GetDeviceInfo();

		if (Info.GameContext)
		{
			ImGui::BeginDisabled();
			std::string Current = DeviceLabel(Info.Device);
			if (ImGui::BeginCombo("Playback device", Current.c_str())) ImGui::EndCombo();
			ImGui::EndDisabled();
			HelpMarker("Plugins play through the game's own audio, so they use the game's playback device.");
		}
		else
		{
			std::string Preview = Options.AudioDevice.empty() ? std::string("Default") : DeviceLabel(Options.AudioDevice);
			if (ImGui::BeginCombo("Playback device", Preview.c_str()))
			{
				if (ImGui::IsWindowAppearing()) s_AudioDevices = Gecko::Exports::Audio::ListDevices();
				if (ImGui::Selectable("Default", Options.AudioDevice.empty())) Options.AudioDevice.clear();
				for (const std::string& Device : s_AudioDevices)
				{
					std::string Label = DeviceLabel(Device);
					if (ImGui::Selectable(Label.c_str(), Options.AudioDevice == Device)) Options.AudioDevice = Device;
				}
				ImGui::EndCombo();
			}
			if (not Info.CanSwitch) HelpMarker("This OpenAL can't switch devices while it plays, so the new device is used the next time the game starts.");
		}

		ImGui::SliderFloat("Gain", &Options.AudioGain, 0.0f, 1.0f, "%.3f");
		HelpMarker("The volume of every sound plugins play. The game's own sounds don't change.");
	}

	static void RenderPluginRow(Gecko::ScriptManager& Manager, const PluginRow& Row, bool& OpenDeletePopup)
	{
		ImGui::TableNextRow();
		ImGui::PushID(Row.Module ? (const void*)Row.Module : (const void*)Manager.Scripts[Row.ScriptIdx].get());

		if (Row.Module)
		{
			ImGui::TableNextColumn();
			ImGui::Text(ICON_FK_HEART " %s", Row.Name.c_str());
			ImGui::SetItemTooltip("Built into TwinkieX");
			ImGui::TableNextColumn();
			ImGui::TextUnformatted("TwinkieX");
			ImGui::TableNextColumn();
			ImGui::TextUnformatted("Module");
			ImGui::TableNextColumn();
			ImGui::Checkbox("##Enable", &Row.Module->Enabled);
			ImGui::PopID();
			return;
		}

		Gecko::Script& Plugin = *Manager.Scripts[Row.ScriptIdx];
		std::error_code Error;
		bool IsFolder = std::filesystem::is_directory(Plugin.ScriptPath, Error);

		ImGui::TableNextColumn();
		const char* Icon = Plugin.FromApplicationFolder ? ICON_FK_HEART : IsFolder ? ICON_FK_CODE : ICON_FK_ARCHIVE;
		if (Plugin.LoadError.empty()) ImGui::Text("%s %s", Icon, Row.Name.c_str());
		else ImGui::TextDisabled("%s %s", Icon, Row.Name.c_str());
		if (not Plugin.LoadError.empty()) ImGui::SetItemTooltip("Not loaded: %s", Plugin.LoadError.c_str());
		else if (Plugin.FromApplicationFolder) ImGui::SetItemTooltip("Ships with TwinkieX");
		else ImGui::SetItemTooltip("%s", ToStr(Plugin.ScriptPath.u8string()).c_str());

		if (Plugin.Unstable)
		{
			ImGui::SameLine();
			ImGui::TextColored({ 1.0f, 0.4f, 0.4f, 1.0f }, ICON_FK_EXCLAMATION_TRIANGLE);
			ImGui::SetItemTooltip("It became unstable, so it was stopped. The log has the details.");
		}
		else if (Plugin.Enabled and Plugin.AverageFrameTimeMs > s_LaggyFrameMs)
		{
			ImGui::SameLine();
			ImGui::TextColored({ 1.0f, 0.8f, 0.2f, 1.0f }, ICON_FK_EXCLAMATION_TRIANGLE);
			ImGui::SetItemTooltip("It takes %.1f ms per frame on average.", Plugin.AverageFrameTimeMs);
		}

		ImGui::TableNextColumn();
		ImGui::TextUnformatted(Plugin.Manifest.Author.c_str());
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(Plugin.Manifest.Category.c_str());

		ImGui::TableNextColumn();
		bool Enabled = Plugin.Enabled;
		ImGui::BeginDisabled(not Plugin.LoadError.empty() or Plugin.Manifest.Essential);
		if (ImGui::Checkbox("##Enable", &Enabled)) Manager.SetEnabled(Row.ScriptIdx, Enabled);
		ImGui::EndDisabled();
		if (Plugin.Manifest.Essential) ImGui::SetItemTooltip("Essential plugins can't be disabled.");

		ImGui::TableNextColumn();
		bool Favorite = Plugin.Favorite;
		if (ImGui::Checkbox("##Favorite", &Favorite)) Manager.SetFavorite(Plugin, Favorite);

		ImGui::TableNextColumn();
		if (not Plugin.FromApplicationFolder and not Plugin.Manifest.Essential and ImGui::SmallButton(ICON_FK_TRASH))
		{
			s_DeleteConfirm = Plugin.Id;
			OpenDeletePopup = true;
		}

		ImGui::TableNextColumn();
		if (IsFolder and ImGui::SmallButton(ICON_FK_PENCIL)) Gecko::Exports::Meta::OpenInPreferredEditor(Plugin.ScriptPath);

		ImGui::PopID();
	}

	static void RenderDeletePopup(Gecko::ScriptManager& Manager)
	{
		if (not ImGui::BeginPopupModal("Delete plugin?##TwinkieX", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

		Gecko::Script* Target = Manager.FindScript(std::string_view((const char*)s_DeleteConfirm.data(), s_DeleteConfirm.size()));
		if (not Target)
		{
			ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
			return;
		}

		ImGui::Text("Delete %s?", ToStr(Target->DisplayName).c_str());
		ImGui::TextDisabled("%s goes to the Recycle Bin.", ToStr(Target->ScriptPath.u8string()).c_str());
		if (ImGui::Button("Delete"))
		{
			s_PendingDelete = s_DeleteConfirm;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}

	static void RenderPlugins()
	{
		Gecko::ScriptManager* Manager = Gecko::TheScriptManager;
		if (not Manager) return;

		std::vector<PluginRow> Rows;
		for (IModule* Module : gTwinkie.UiMgr.Modules) Rows.push_back({ Module->Name, Module, 0 });
		for (size_t Idx = 0; Idx < Manager->Scripts.size(); Idx++)
		{
			if (not Manager->Scripts[Idx]->Deleted) Rows.push_back({ ToStr(Manager->Scripts[Idx]->DisplayName), nullptr, Idx });
		}
		std::sort(Rows.begin(), Rows.end(), [](const PluginRow& A, const PluginRow& B) { return Lower(A.Name) < Lower(B.Name); });

		bool OpenDeletePopup = false;
		ImGuiTableFlags Flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;
		if (ImGui::BeginTable("##Plugins", 7, Flags))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("Plugin", ImGuiTableColumnFlags_WidthStretch, 3.0f);
			ImGui::TableSetupColumn("Author", ImGuiTableColumnFlags_WidthStretch, 2.0f);
			ImGui::TableSetupColumn("Category", ImGuiTableColumnFlags_WidthStretch, 1.5f);
			ImGui::TableSetupColumn("Enable", ImGuiTableColumnFlags_WidthFixed);
			ImGui::TableSetupColumn("Favorite", ImGuiTableColumnFlags_WidthFixed);
			ImGui::TableSetupColumn("Delete", ImGuiTableColumnFlags_WidthFixed);
			ImGui::TableSetupColumn("Edit", ImGuiTableColumnFlags_WidthFixed);
			ImGui::TableHeadersRow();

			for (const PluginRow& Row : Rows) RenderPluginRow(*Manager, Row, OpenDeletePopup);
			ImGui::EndTable();
		}

		if (OpenDeletePopup) ImGui::OpenPopup("Delete plugin?##TwinkieX");
		RenderDeletePopup(*Manager);
	}

	static void RenderDebug(TwinkOptions& Options)
	{
		if (ImGui::CollapsingHeader("Overlay"))
		{
			ImGui::Checkbox("Show input debug information", &Options.ShowInputDebug);
		}

		if (ImGui::CollapsingHeader("Overlay resources"))
		{
			std::vector<std::string> Fonts = ListScriptFonts();
			Stat("Script UI font count", (int64_t)Fonts.size());
			ImGui::Indent();
			for (const std::string& Font : Fonts) ImGui::BulletText("%s", Font.c_str());
			ImGui::Unindent();
			Stat("Script UI texture count", Texture::Live());
			Stat("Script NanoVG texture count", Gecko::Exports::Nvg::LiveTextureCount());
		}

		if (ImGui::CollapsingHeader("Audio"))
		{
			Gecko::Exports::Audio::DeviceInfo Info = Gecko::Exports::Audio::GetDeviceInfo();
			if (not Info.Running) ImGui::TextDisabled("Audio starts when a plugin first plays a sound.");
			else Stat("Device", (Info.GameContext ? std::string("the game's, ") : std::string()) + DeviceLabel(Info.Device));
			Stat("Sample rate", Info.SampleRate);
			Stat("Channels", Info.Channels);
			Stat("Sample count", Gecko::Exports::Audio::LiveSampleCount());
			Stat("Voice count", (int64_t)Gecko::Exports::Audio::VoiceCount());
		}

		if (ImGui::CollapsingHeader("Files"))
		{
			Stat("FileSource buffers", Gecko::Exports::IO::LiveFileSourceCount());
			Stat("Memory buffers", MemoryBuffer::Live());
		}

		if (ImGui::CollapsingHeader("Scripting"))
		{
			int64_t Coroutines = 0;
			if (Gecko::TheScriptManager)
			{
				for (Gecko::Script& Plugin : Gecko::TheScriptManager->AllScripts()) Coroutines += (int64_t)Plugin.Coroutines.size();
			}
			Stat("Coroutine instances", Coroutines);
			Stat("Json::Value instances", Gecko::Exports::Json::Value::Live());
			Stat("Net::HttpRequest instances", HttpRequest::Live());
			Stat("Net::Socket instances", Gecko::Exports::NetSocket::LiveSocketCount());
		}
	}

	static void RenderInputDebug(TwinkOptions& Options)
	{
		ImGui::SetNextWindowSize({ 340.0f, 0.0f }, ImGuiCond_FirstUseEver);
		if (ImGui::Begin("Input debug##TwinkieX", &Options.ShowInputDebug, TwinkUiState::DefaultWindowFlags()))
		{
			ImGuiIO& Io = ImGui::GetIO();
			Stat("Mouse position", std::format("{:.0f}, {:.0f}", Io.MousePos.x, Io.MousePos.y));
			Stat("Mouse wheel", std::format("{:.2f}, {:.2f}", Io.MouseWheelH, Io.MouseWheel));

			std::string Buttons;
			for (int Button = 0; Button < ImGuiMouseButton_COUNT; Button++)
			{
				if (Io.MouseDown[Button]) Buttons += std::format("{} ", Button);
			}
			Stat("Mouse buttons down", Buttons.empty() ? std::string("none") : Buttons);

			std::string Keys;
			for (int Key = ImGuiKey_NamedKey_BEGIN; Key < ImGuiKey_NamedKey_END; Key++)
			{
				if (ImGui::IsKeyDown((ImGuiKey)Key)) Keys += std::format("{} ", ImGui::GetKeyName((ImGuiKey)Key));
			}
			Stat("Keys down", Keys.empty() ? std::string("none") : Keys);
			Stat("Modifiers", std::format("{}{}{}{}", Io.KeyCtrl ? "Ctrl " : "", Io.KeyShift ? "Shift " : "", Io.KeyAlt ? "Alt " : "", Io.KeySuper ? "Super" : ""));

			ImGui::Separator();
			Stat("Overlay wants the mouse", Io.WantCaptureMouse ? "yes" : "no");
			Stat("Overlay wants the keyboard", Io.WantCaptureKeyboard ? "yes" : "no");
			Stat("Overlay wants text input", Io.WantTextInput ? "yes" : "no");
			Stat("Overlay shown", IsOverlayVisible() ? "yes" : "no");
			Stat("Game UI shown", Gecko::Exports::ImGui::IsGameUiVisible() ? "yes" : "no");
		}
		ImGui::End();
	}

	void RenderWindow(bool& Open)
	{
		if (not s_Options) return;
		TwinkOptions& Options = *s_Options;

		if (Options.ShowInputDebug) RenderInputDebug(Options);
		if (not Open) return;

		ImGui::SetNextWindowSize({ 760.0f, 480.0f }, ImGuiCond_FirstUseEver);
		if (ImGui::Begin("Settings##Twinkie", &Open, TwinkUiState::DefaultWindowFlags()))
		{
			std::vector<SidebarEntry> Entries = SidebarEntries(Options.PluginListType);
			std::string Active = Veridian::GetActiveSection();
			bool IsPage = std::any_of(std::begin(s_Pages), std::end(s_Pages), [&Active](const char* Page) { return Active == std::string(s_PagePrefix) + Page; });
			bool IsEntry = std::any_of(Entries.begin(), Entries.end(), [&Active](const SidebarEntry& Entry) { return Entry.Section == Active; });
			if (not IsPage and not IsEntry) Veridian::SetActiveSection(Active = PageSection(0));

			if (ImGui::BeginChild("##SettingsSidebar", { 170.0f, 0.0f }, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX)) RenderSidebar(Active, Entries, Options.PluginListType);
			ImGui::EndChild();
			ImGui::SameLine();

			if (ImGui::BeginChild("##SettingsPage"))
			{
				if (Active == PageSection(0)) RenderGeneral(Options);
				else if (Active == PageSection(1)) RenderOverlay(Options);
				else if (Active == PageSection(2)) RenderScriptEngine(Options);
				else if (Active == PageSection(3)) RenderAudio(Options);
				else if (Active == PageSection(4)) RenderPlugins();
				else if (Active == PageSection(5)) RenderDebug(Options);
				else Veridian::RenderSection(Active);
			}
			ImGui::EndChild();
		}
		ImGui::End();
	}
}
