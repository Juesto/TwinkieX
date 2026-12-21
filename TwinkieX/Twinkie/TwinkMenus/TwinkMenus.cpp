#include "pch.h"
#include <Twinkie/TwinkMenus/TwinkMenus.h>
#include <Twinkie/Twinkie.h>
#include <Utils/Folders.h>
#include <Twinkie/TwinkSettings/TwinkSettings.h>
#include <Twinkie/TwinkModules/TwinkModules.h>
#include <Gecko/ScriptManager.h>
#include <Gecko/Exports/Audio/Audio.h>
#include <Gecko/Exports/Discord/Discord.h>
#include <Gecko/Exports/Fids/Fids.h>
#include <Gecko/Exports/Tests/Tests.h>
#include <Gecko/Exports/Trackmania/Trackmania.h>
#include <Modules/NodExplorerModule/NodExplorerModule.h>
#include <Modules/FidExplorerModule/FidExplorerModule.h>
#include <GlyphTable/IconsForkAwesome.h>
#include <shellapi.h>
#include <functional>

namespace TwinkMenus
{
	namespace Fids = Gecko::Exports::Fids;
	using Gecko::Script;
	using Gecko::Exports::Trackmania::ToUtf8;

	struct LoadCandidate
	{
		std::filesystem::path Path;
		bool FromApplicationFolder = false;
		std::string Label;
		std::string Error;
	};

	static std::vector<std::function<void()>> s_Pending;
	static std::vector<LoadCandidate> s_LoadCandidates;
	static double s_LoadCandidatesScanned = -100.0;
	static std::vector<CMwNod*> s_Packs;

	static Gecko::ScriptManager& Manager()
	{
		return *Gecko::TheScriptManager;
	}

	static TwinkOptions& Options()
	{
		return gTwinkie.Options;
	}

	static std::string Str(const std::u8string& Text)
	{
		return std::string((const char*)Text.c_str(), Text.size());
	}

	static void Defer(std::function<void()> Action)
	{
		s_Pending.push_back(std::move(Action));
	}

	static bool IsLoaded(const Script& Plugin)
	{
		return Plugin.LoadError.empty();
	}

	static Script* FindById(const std::string& Id)
	{
		return Id.empty() ? nullptr : Manager().FindScript(Id);
	}

	static void SetRecent(const Script& Plugin)
	{
		Options().RecentPlugin = Str(Plugin.Id);
	}

	template<typename ModuleT = IModule>
	static ModuleT* FindModule(std::string_view Id)
	{
		if (not TwinkUiState::UiMgr) return nullptr;
		for (IModule* Module : TwinkUiState::UiMgr->Modules)
		{
			if (Module and Module->Enabled and std::string_view(Module->ID) == Id) return static_cast<ModuleT*>(Module);
		}
		return nullptr;
	}

	static bool IsSystemModule(const IModule* Module)
	{
		std::string_view Id = Module->ID;
		return Id == "NodExplorerModule" or Id == "PackExplorerModule" or Id == "FidExplorerModule";
	}

	static void OpenFolder(const std::filesystem::path& Folder)
	{
		std::error_code Error;
		std::filesystem::create_directories(Folder, Error);
		ShellExecuteW(nullptr, L"open", Folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}

	static std::filesystem::path GameFolder()
	{
		wchar_t ExePath[MAX_PATH] = {};
		GetModuleFileNameW(nullptr, ExePath, MAX_PATH);
		return std::filesystem::path(ExePath).parent_path();
	}

	static void LoadPluginAt(const std::filesystem::path& Path, bool FromApplicationFolder)
	{
		Manager().LoadPlugin(Path, FromApplicationFolder, "from the Developer menu");
		std::error_code Error;
		for (Script& Plugin : Manager().AllScripts())
		{
			if (std::filesystem::equivalent(Plugin.ScriptPath, Path, Error)) SetRecent(Plugin);
		}
		s_LoadCandidatesScanned = -100.0;
	}

	static void ReloadPlugin(const std::string& Id, bool Solo)
	{
		Script* Plugin = FindById(Id);
		if (not Plugin) return;
		SetRecent(*Plugin);

		if (Solo)
		{
			size_t Disabled = 0;
			for (size_t Idx = 0; Idx < Manager().Scripts.size(); Idx++)
			{
				Script& Other = *Manager().Scripts[Idx];
				if (&Other == Plugin or not IsLoaded(Other) or not Other.Enabled or Other.Manifest.Essential) continue;
				Manager().SetEnabled(Idx, false);
				Disabled++;
			}
			LoggertTwink.print(LogFormat("Disabled {} other plugins", Disabled));
		}

		if (not IsLoaded(*Plugin))
		{
			LoadPluginAt(Plugin->ScriptPath, Plugin->FromApplicationFolder);
			return;
		}

		std::string Name = Str(Plugin->DisplayName);
		Manager().RebuildScript(*Plugin);
		LoggertTwink.print(LogFormat("Reloaded {}", Name));
	}

	static void UnloadPlugin(const std::string& Id)
	{
		Script* Plugin = FindById(Id);
		if (not Plugin or not IsLoaded(*Plugin) or Plugin->Manifest.Essential) return;
		SetRecent(*Plugin);
		Manager().UnloadScript(*Plugin);
		Plugin->LoadError = "Unloaded from the Developer menu";
		LoggertTwink.print(LogFormat("Unloaded {}", Str(Plugin->DisplayName)));
		s_LoadCandidatesScanned = -100.0;
	}

	static void TogglePlugin(const std::string& Id)
	{
		Script* Plugin = FindById(Id);
		if (not Plugin or not IsLoaded(*Plugin) or Plugin->Manifest.Essential) return;
		SetRecent(*Plugin);
		Manager().SetEnabled(Manager().IndexOf(Plugin), not Plugin->Enabled);
	}

	static void ReloadRecent()
	{
		if (Manager().EngineStopped) return;
		std::string Id = Options().RecentPlugin;
		if (FindById(Id)) Defer([Id] { ReloadPlugin(Id, false); });
	}

	static void StopEngine()
	{
		if (not Manager().EngineStopped) Manager().StopEngine();
	}

	static void StartEngine()
	{
		auto Start = std::chrono::steady_clock::now();
		Manager().ClearScripts();
		TwinkSettings::ApplyScriptEngineOptions();
		gTwinkie.AddPlugins();
		Manager().BuildAll();
		s_LoadCandidatesScanned = -100.0;
		LoggertTwink.print(LogFormat("The script engine started in {} ms", LogMsSince(Start)));
	}

	static void RestartEngine()
	{
		StopEngine();
		StartEngine();
	}

	static void SetSignatureMode(int64_t Mode)
	{
		if (Options().SignatureMode == Mode) return;
		Options().SignatureMode = Mode;
		Options().DeveloperMode = Mode == 2;
		TwinkSettings::ApplyScriptEngineOptions();
		static constexpr const char* Names[] = { "Official", "Regular", "Developer" };
		LoggertTwink.print(LogFormat("Switched to the {} signature mode, restarting the script engine", Names[Mode]));
		Defer(RestartEngine);
	}

	static void Shutdown()
	{
		LoggertTwink.print(u8"Shutting down, plugins and the overlay stay off until the game restarts");
		Manager().SaveSettings();
		TwinkModules::Destroy();
		StopEngine();
		Gecko::Exports::Audio::Shutdown();
		Gecko::Exports::Discord::Cleanup();
		TwinkSettings::Shutdown();
		if (Veridian::VastVeridian) Veridian::VastVeridian->Save();
		TwinkUiState::ShutDown = true;
	}

	static void ExitGame()
	{
		Manager().SaveSettings();
		PostMessageW(TwinkUiState::Window, WM_CLOSE, 0, 0);
	}

	static const std::vector<LoadCandidate>& LoadCandidates()
	{
		if (ImGui::GetTime() - s_LoadCandidatesScanned < 1.0) return s_LoadCandidates;
		s_LoadCandidatesScanned = ImGui::GetTime();
		s_LoadCandidates.clear();

		std::error_code Error;
		for (bool FromApplicationFolder : { true, false })
		{
			const std::filesystem::path& Folder = FromApplicationFolder ? Manager().ApplicationScriptsPath : Manager().UserScriptsPath;
			if (not FromApplicationFolder) Folders::Ensure(Folder);
			for (const auto& File : std::filesystem::directory_iterator(Folder, Error))
			{
				if (not File.is_directory() and File.path().extension() != ".op") continue;

				const Script* Known = nullptr;
				for (const Script& Plugin : Manager().AllScripts())
				{
					std::error_code SameError;
					if (std::filesystem::equivalent(Plugin.ScriptPath, File.path(), SameError)) Known = &Plugin;
				}
				if (Known and IsLoaded(*Known)) continue;

				LoadCandidate Candidate{ File.path(), FromApplicationFolder, Known ? Str(Known->DisplayName) : Str(File.path().filename().u8string()), Known ? Known->LoadError : std::string() };
				s_LoadCandidates.push_back(std::move(Candidate));
			}
		}
		return s_LoadCandidates;
	}

	void Tick()
	{
		if (Gecko::TheScriptManager and Options().DeveloperMode and not TwinkUiState::ShutDown)
		{
			if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_R)) ReloadRecent();
			if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_R)) Defer(RestartEngine);
		}

		std::vector<std::function<void()>> Actions = std::move(s_Pending);
		s_Pending.clear();
		for (auto& Action : Actions) Action();
	}

	static void RenderTwinkieMenu()
	{
		using namespace ImGui;
		TwinkUi& Ui = *TwinkUiState::UiMgr;
		if (not BeginMenu("\\$f0fTwinkie##Twinkie")) return;

		if (MenuItem(ICON_FK_COG " Settings", nullptr, Ui.ShowSettings)) Ui.ShowSettings = not Ui.ShowSettings;
		if (MenuItem(ICON_FK_COMMENT " Log", nullptr, Ui.Logger.Visible)) Ui.Logger.Visible = not Ui.Logger.Visible;

		if (MenuItem("\\$fc3" ICON_FK_FOLDER "\\$g Open user folder")) OpenFolder(gTwinkie.DocumentsFolderPath / "TwinkieX");
		if (MenuItem("\\$fc3" ICON_FK_FOLDER "\\$g Open plugins folder")) OpenFolder(Manager().UserScriptsPath);
		std::filesystem::path ExtractFolder = Fids::GetFolderPath(Fids::GetRootFolder(Fids::Root::User));
		if (MenuItem("\\$fc3" ICON_FK_FOLDER "\\$g Open extract folder", nullptr, false, not ExtractFolder.empty())) OpenFolder(ExtractFolder);
		SetItemTooltip("Where Fid Explorer and Pack Explorer extract files to");
		if (MenuItem("\\$fc3" ICON_FK_FOLDER "\\$g Open game folder")) OpenFolder(GameFolder());

		if (BeginMenu("\\$69f" ICON_FK_LOCK "\\$g Signature Mode"))
		{
			int64_t Mode = Options().SignatureMode;
			if (MenuItem("\\$3cf" ICON_FK_CIRCLE "\\$g Official \\$999(Only plugins shipped with TwinkieX)", nullptr, Mode == 0)) SetSignatureMode(0);
			if (MenuItem("\\$39f" ICON_FK_CIRCLE "\\$g Regular \\$999(Plugin archives, no plugin folders)", nullptr, Mode == 1)) SetSignatureMode(1);
			if (MenuItem("\\$f4b" ICON_FK_WRENCH "\\$g Developer \\$999(All plugins, plugin folders too)", nullptr, Mode == 2)) SetSignatureMode(2);
			ImGui::EndMenu();
		}

		if (MenuItem("\\$f55" ICON_FK_POWER_OFF "\\$g Shutdown")) Defer(Shutdown);
		SetItemTooltip("Stops every plugin and the overlay until the game restarts");
		if (MenuItem("\\$f55" ICON_FK_POWER_OFF "\\$g Exit")) ExitGame();

		ImGui::EndMenu();
	}

	static void RenderPluginsMenu()
	{
		using namespace ImGui;
		if (not BeginMenu(ICON_FK_CODE_FORK " Plugins##Twinkie")) return;

		for (IModule* Module : TwinkUiState::UiMgr->Modules)
		{
			if (not Module->Enabled or IsSystemModule(Module)) continue;
			IModule* Previous = TwinkModules::SetCurrent(Module);
			Module->RenderMenu();
			TwinkModules::SetCurrent(Previous);
		}
		Manager().RunAll(Gecko::CallbackType::RenderMenu);

		ImGui::EndMenu();
	}

	static void RenderPluginList(const char* Label, bool Enabled, const std::function<bool(const Script&)>& Include, const std::function<void(const Script&)>& Render)
	{
		using namespace ImGui;
		bool Any = false;
		for (const Script& Plugin : Manager().AllScripts()) Any = Any or Include(Plugin);
		if (not BeginMenu(Label, Enabled and Any)) return;

		for (const Script& Plugin : Manager().AllScripts())
		{
			if (not Include(Plugin)) continue;
			PushID((const char*)Plugin.Id.c_str());
			Render(Plugin);
			PopID();
		}
		ImGui::EndMenu();
	}

	static void RenderDeveloperMenu()
	{
		using namespace ImGui;
		if (not BeginMenu(ICON_FK_WRENCH " Developer##Twinkie")) return;

		bool Stopped = Manager().EngineStopped;
		bool Solo = GetIO().KeyAlt;
		Script* Recent = FindById(Options().RecentPlugin);
		if (Recent) TextUnformatted(std::format("Recent: {}", Str(Recent->DisplayName)).c_str());
		else TextDisabled("No recent plugin");

		if (MenuItem("\\$5e5" ICON_FK_REFRESH "\\$g Reload recent", "Ctrl+R", false, Recent != nullptr and not Stopped)) ReloadRecent();
		if (MenuItem(ICON_FK_SQUARE " Stop recent", nullptr, false, Recent != nullptr and IsLoaded(*Recent) and not Recent->Manifest.Essential))
		{
			std::string Id = Options().RecentPlugin;
			Defer([Id] { UnloadPlugin(Id); });
		}
		if (MenuItem(ICON_FK_TIMES " Forget recent", nullptr, false, Recent != nullptr)) Options().RecentPlugin.clear();

		Separator();

		auto Loaded = [](const Script& Plugin) { return IsLoaded(Plugin); };
		auto Removable = [](const Script& Plugin) { return IsLoaded(Plugin) and not Plugin.Manifest.Essential; };

		RenderPluginList(Solo ? "\\$5e5" ICON_FK_REFRESH "\\$g Reload plugin (solo)###ReloadPlugin" : "\\$5e5" ICON_FK_REFRESH "\\$g Reload plugin###ReloadPlugin", not Stopped, Loaded, [](const Script& Plugin)
		{
			if (MenuItem(Str(Plugin.DisplayName).c_str()))
			{
				std::string Id = Str(Plugin.Id);
				bool ReloadSolo = GetIO().KeyAlt;
				Defer([Id, ReloadSolo] { ReloadPlugin(Id, ReloadSolo); });
			}
		});
		if (not Solo) SetItemTooltip("Hold Alt to disable every other plugin and reload only this one");

		RenderPluginList("\\$5e5" ICON_FK_CHECK_CIRCLE "\\$g Toggle plugin", not Stopped, Loaded, [](const Script& Plugin)
		{
			if (MenuItem(Str(Plugin.DisplayName).c_str(), nullptr, Plugin.Enabled, not Plugin.Manifest.Essential))
			{
				std::string Id = Str(Plugin.Id);
				Defer([Id] { TogglePlugin(Id); });
			}
			if (Plugin.Unstable) SetItemTooltip("Plugin has become unstable, so it has been stopped! Check the log for details.");
		});

		const std::vector<LoadCandidate>& Candidates = LoadCandidates();
		if (BeginMenu("\\$5e5" ICON_FK_PLAY "\\$g Load plugin", not Stopped and not Candidates.empty()))
		{
			for (size_t Idx = 0; Idx < Candidates.size(); Idx++)
			{
				const LoadCandidate& Candidate = Candidates[Idx];
				PushID((int)Idx);
				if (MenuItem(Candidate.Label.c_str()))
				{
					std::filesystem::path Path = Candidate.Path;
					bool FromApplicationFolder = Candidate.FromApplicationFolder;
					Defer([Path, FromApplicationFolder] { LoadPluginAt(Path, FromApplicationFolder); });
				}
				SetItemTooltip("%s%s%s", Str(Candidate.Path.u8string()).c_str(), Candidate.Error.empty() ? "" : "\n", Candidate.Error.c_str());
				PopID();
			}
			ImGui::EndMenu();
		}

		RenderPluginList("\\$5e5" ICON_FK_STOP "\\$g Unload plugin", not Stopped, Removable, [](const Script& Plugin)
		{
			if (MenuItem(Str(Plugin.DisplayName).c_str()))
			{
				std::string Id = Str(Plugin.Id);
				Defer([Id] { UnloadPlugin(Id); });
			}
		});

		if (MenuItem(ICON_FK_PUZZLE_PIECE " Load module")) TwinkUiState::UiMgr->PickModule();
		SetItemTooltip("Loads a .txm module");

		Separator();

		if (MenuItem(ICON_FK_STEP_FORWARD " Restart script engine", "Ctrl+Shift+R")) Defer(RestartEngine);
		if (Stopped)
		{
			if (MenuItem("\\$5e5" ICON_FK_PLAY "\\$g Start script engine")) Defer(StartEngine);
		}
		else if (MenuItem(ICON_FK_SQUARE " Stop script engine")) Defer(StopEngine);

		Separator();

		if (BeginMenu("\\$fd3" ICON_FK_BUG "\\$g Debug"))
		{
			Gecko::Exports::Tests::RenderMenu();
			Separator();
			MenuItem("Input debug", nullptr, &Options().ShowInputDebug);
			ImGui::EndMenu();
		}

		ImGui::EndMenu();
	}

	static void RenderExploreItem(const char* Label, CMwNod* Folder, const std::filesystem::path& Path)
	{
		using namespace ImGui;
		NodExplorerModule* Explorer = FindModule<NodExplorerModule>("NodExplorerModule");
		PushID(Folder);
		if (MenuItem(Label, nullptr, false, Folder != nullptr and Explorer != nullptr)) Explorer->Explore(Label, Folder, nullptr);
		if (not Path.empty()) SetItemTooltip("%s", Str(Path.u8string()).c_str());
		PopID();
	}

	static void RenderSystemMenu()
	{
		using namespace ImGui;
		if (not BeginMenu(ICON_FK_SERVER " System##Twinkie")) return;

		for (const char* Id : { "NodExplorerModule", "PackExplorerModule", "FidExplorerModule" })
		{
			IModule* Module = FindModule(Id);
			if (not Module) continue;
			IModule* Previous = TwinkModules::SetCurrent(Module);
			Module->RenderMenu();
			TwinkModules::SetCurrent(Previous);
		}

		Separator();

		if (BeginMenu(ICON_FK_ARCHIVE " Packs"))
		{
			if (IsWindowAppearing()) s_Packs = FindPackFiles();
			PackExplorerModule* Explorer = FindModule<PackExplorerModule>("PackExplorerModule");
			if (s_Packs.empty()) TextDisabled("No packs were found");
			for (CMwNod* Pack : s_Packs)
			{
				PushID(Pack);
				if (MenuItem(ToUtf8(Fids::FileName(Pack)).c_str(), nullptr, false, Explorer != nullptr)) Explorer->Open(Pack);
				SetItemTooltip("%s", ToUtf8(Fids::FullPath(Pack)).c_str());
				PopID();
			}
			ImGui::EndMenu();
		}

		if (BeginMenu(ICON_FK_HDD_O " Drives"))
		{
			std::vector<CMwNod*> Roots = Fids::RootFolders();
			if (Roots.empty()) TextDisabled("The game's drives weren't found yet");
			for (CMwNod* Root : Roots)
			{
				std::filesystem::path Path = Fids::GetFolderPath(Root);
				RenderExploreItem(Str(Path.u8string()).c_str(), Root, {});
			}
			ImGui::EndMenu();
		}

		if (BeginMenu(ICON_FK_FOLDER " Folders"))
		{
			struct NamedRoot { const char* Name; Fids::Root Which; };
			static constexpr NamedRoot Named[] = { { "Game", Fids::Root::Game }, { "User", Fids::Root::User }, { "Program data", Fids::Root::ProgramData }, { "Resource", Fids::Root::Resource }, { "Fake", Fids::Root::Fake } };
			for (const NamedRoot& Root : Named)
			{
				CMwNod* Folder = Fids::GetRootFolder(Root.Which);
				RenderExploreItem(Root.Name, Folder, Folder ? Fids::GetFolderPath(Folder) : std::filesystem::path());
			}
			ImGui::EndMenu();
		}

		ImGui::EndMenu();
	}

	void RenderMainMenus()
	{
		RenderTwinkieMenu();
		RenderPluginsMenu();
		if (Options().DeveloperMode) RenderDeveloperMenu();
		RenderSystemMenu();
	}
}
