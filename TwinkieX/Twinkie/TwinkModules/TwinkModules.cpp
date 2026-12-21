#include "pch.h"
#include <Twinkie/TwinkModules/TwinkModules.h>
#include <Twinkie/Twinkie.h>
#include <Gecko/PluginSettings.h>
#include <Gecko/GameCallbacks.h>
#include <ModuleApi/Coroutines.h>
#include <ModuleApi/Settings.h>
#include <ModuleApi/Dev.h>
#include <Veridian/Veridian.h>
#include <algorithm>
#include <chrono>
#include <unordered_map>

namespace TwinkieX
{
	struct ModuleCoroutine
	{
		IModule* Owner = nullptr;
		std::function<void()> Function;
		LPVOID Fiber = nullptr;
		RunContext Context = RunContext::Main;
		bool Running = true;
		double WakeAt = 0.0;
		int32_t FramesLeft = 0;
		std::vector<Awaitable> Awaiting;
		bool WaitForAny = false;
	};
}

namespace TwinkModules
{
	using TwinkieX::Awaitable;
	using TwinkieX::ModuleCoroutine;

	struct ModuleTab
	{
		std::string Name;
		std::string Icon;
		int32_t Order = 0;
		std::function<void()> Render;
	};

	struct ModuleState
	{
		bool Seen = false;
		bool Started = false;
		bool WasEnabled = true;
		Gecko::SettingsSection Section;
		std::vector<std::shared_ptr<Gecko::PluginSetting>> Settings;
		std::vector<ModuleTab> Tabs;
		std::vector<uint32_t> LoadCallbackIds;
		std::vector<Awaitable> Coroutines;
	};

	static std::unordered_map<IModule*, ModuleState> s_States;
	static IModule* s_Current = nullptr;
	static ModuleCoroutine* s_Running = nullptr;
	static LPVOID s_SchedulerFiber = nullptr;

	struct CurrentScope
	{
		IModule* Previous;
		explicit CurrentScope(IModule* Module) : Previous(s_Current) { s_Current = Module; }
		CurrentScope(const CurrentScope&) = delete;
		CurrentScope& operator=(const CurrentScope&) = delete;
		~CurrentScope() { s_Current = Previous; }
	};

	static double NowMs()
	{
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	static std::vector<IModule*> AllModules()
	{
		return TwinkUiState::UiMgr ? TwinkUiState::UiMgr->Modules : std::vector<IModule*>();
	}

	static ModuleState& StateOf(IModule* Module)
	{
		ModuleState& State = s_States[Module];
		if (State.Section.Name.empty()) State.Section.Name = std::string("Module_") + Module->ID;
		return State;
	}

	static void LogModuleError(IModule* Module, std::string_view What)
	{
		LoggertTwink.error(LogFormat("[{}] {}", Module ? Module->ID : "?", What));
	}

	static void WINAPI FiberMain(LPVOID Param)
	{
		ModuleCoroutine* Co = (ModuleCoroutine*)Param;
		try
		{
			Co->Function();
		}
		catch (const std::exception& Error)
		{
			LogModuleError(Co->Owner, std::format("A coroutine threw: {}", Error.what()));
		}
		catch (...)
		{
			LogModuleError(Co->Owner, "A coroutine threw an unknown exception");
		}
		Co->Running = false;
		SwitchToFiber(s_SchedulerFiber);
	}

	static void Resume(ModuleCoroutine& Co)
	{
		if (not s_SchedulerFiber) s_SchedulerFiber = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
		if (not s_SchedulerFiber) return;
		if (not Co.Fiber) Co.Fiber = CreateFiberEx(64 * 1024, 1024 * 1024, FIBER_FLAG_FLOAT_SWITCH, FiberMain, &Co);
		if (not Co.Fiber)
		{
			LogModuleError(Co.Owner, std::format("Couldn't create a coroutine: error {}", GetLastError()));
			Co.Running = false;
			return;
		}

		ModuleCoroutine* Previous = s_Running;
		CurrentScope Scope(Co.Owner);
		s_Running = &Co;
		SwitchToFiber(Co.Fiber);
		s_Running = Previous;

		if (not Co.Running)
		{
			DeleteFiber(Co.Fiber);
			Co.Fiber = nullptr;
			Co.Function = nullptr;
		}
	}

	static bool IsReady(ModuleCoroutine& Co)
	{
		if (Co.FramesLeft > 0) return false;
		if (Co.WakeAt > NowMs()) return false;
		if (Co.Awaiting.empty()) return true;

		size_t Running = (size_t)std::count_if(Co.Awaiting.begin(), Co.Awaiting.end(), [](const Awaitable& Other) { return Other and Other->Running; });
		bool Done = Co.WaitForAny ? Running < Co.Awaiting.size() : Running == 0;
		if (Done) Co.Awaiting.clear();
		return Done;
	}

	static void RunCoroutines(ModuleState& State, bool MainTick, Gecko::RunContext Context)
	{
		for (size_t Idx = 0; Idx < State.Coroutines.size(); Idx++)
		{
			Awaitable Co = State.Coroutines[Idx];
			if (not Co->Running) continue;

			Gecko::RunContext Wanted = (Gecko::RunContext)Co->Context;
			bool InContext = MainTick ? not Gecko::IsRunContextActive(Wanted) : Wanted == Context;
			if (not InContext) continue;
			if (MainTick and Co->FramesLeft > 0) Co->FramesLeft--;
			if (IsReady(*Co)) Resume(*Co);
		}
		std::erase_if(State.Coroutines, [](const Awaitable& Co) { return not Co->Running; });
	}

	static Awaitable Start(IModule* Owner, TwinkieX::RunContext Context, std::function<void()> Function)
	{
		if (not Owner)
		{
			LoggertTwink.warn(u8"A coroutine was started outside a module callback, so it won't run");
			return nullptr;
		}
		Awaitable Co = std::make_shared<ModuleCoroutine>();
		Co->Owner = Owner;
		Co->Function = std::move(Function);
		Co->Context = Context;
		StateOf(Owner).Coroutines.push_back(Co);
		return Co;
	}

	static void SuspendRunning()
	{
		if (not s_Running or not s_SchedulerFiber)
		{
			LoggertTwink.warn(u8"YieldFrame, Sleep and Await only work inside a module coroutine");
			return;
		}
		SwitchToFiber(s_SchedulerFiber);
	}

	static std::string SettingCategory(const Gecko::PluginSetting& Setting)
	{
		return Setting.Category.empty() ? "General" : Setting.Category;
	}

	static void RenderPage(IModule* Module)
	{
		ModuleState& State = StateOf(Module);
		CurrentScope Scope(Module);

		std::vector<std::string> Categories;
		for (const auto& Setting : State.Settings)
		{
			if (Setting->Hidden) continue;
			std::string Category = SettingCategory(*Setting);
			if (std::find(Categories.begin(), Categories.end(), Category) == Categories.end()) Categories.push_back(std::move(Category));
		}

		std::vector<ModuleTab> Tabs = State.Tabs;
		std::stable_sort(Tabs.begin(), Tabs.end(), [](const ModuleTab& Left, const ModuleTab& Right) { return Left.Order < Right.Order; });
		bool Callback = Module->RendersSettings;

		size_t PageCount = Categories.size() + Tabs.size() + (Callback ? 1 : 0);
		if (PageCount == 0) return;

		auto RenderCategory = [&](const std::string& Category)
		{
			std::vector<std::shared_ptr<Gecko::PluginSetting>> Settings = State.Settings;
			for (const auto& Setting : Settings)
			{
				if (not Setting->Hidden and SettingCategory(*Setting) == Category) Gecko::RenderSetting(*Setting);
			}

			ImGui::Separator();
			if (not ImGui::Button("Reset to default")) return;

			for (const auto& Setting : Settings)
			{
				if (Setting->Hidden or SettingCategory(*Setting) != Category or Setting->IsDefault()) continue;
				Setting->Reset();
				Gecko::NotifySettingChanged(*Setting);
			}
		};

		if (PageCount == 1)
		{
			if (not Categories.empty()) RenderCategory(Categories.front());
			else if (not Tabs.empty()) Tabs.front().Render();
			else Module->RenderSettings();
			return;
		}

		if (not ImGui::BeginTabBar("##ModuleSettingsTabs")) return;

		for (const std::string& Category : Categories)
		{
			if (not ImGui::BeginTabItem(Category.c_str())) continue;
			RenderCategory(Category);
			ImGui::EndTabItem();
		}

		for (size_t TabIdx = 0; TabIdx < Tabs.size(); TabIdx++)
		{
			std::string Label = (Tabs[TabIdx].Icon.empty() ? "" : Tabs[TabIdx].Icon + " ") + Tabs[TabIdx].Name + "###Tab" + std::to_string(TabIdx);
			if (not ImGui::BeginTabItem(Label.c_str())) continue;
			Tabs[TabIdx].Render();
			ImGui::EndTabItem();
		}

		if (Callback and ImGui::BeginTabItem("Settings###ModuleCallback"))
		{
			Module->RenderSettings();
			ImGui::EndTabItem();
		}

		ImGui::EndTabBar();
	}

	static void ProbeRenderSettings(IModule* Module)
	{
		ImGui::SetNextWindowPos(ImVec2(-100000.0f, -100000.0f));
		ImGui::SetNextWindowBgAlpha(0.0f);
		ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus;
		if (ImGui::Begin("##TwinkieXModuleSettingsProbe", nullptr, Flags))
		{
			CurrentScope Scope(Module);
			Module->RenderSettings();
		}
		ImGui::End();
	}

	static void FirstSeen(IModule* Module, ModuleState& State)
	{
		State.Seen = true;
		State.WasEnabled = Module->Enabled;
		ProbeRenderSettings(Module);

		Veridian::RegisterSection(State.Section.Name, Module->Name, [Module] { RenderPage(Module); }, [Module]
		{
			auto Found = s_States.find(Module);
			if (Found == s_States.end()) return false;
			bool AnySetting = std::any_of(Found->second.Settings.begin(), Found->second.Settings.end(), [](const auto& Setting) { return not Setting->Hidden; });
			return AnySetting or not Found->second.Tabs.empty() or Module->RendersSettings;
		});
		Veridian::SetSectionCategory(State.Section.Name, "Module");

		CurrentScope Scope(Module);
		Module->OnSettingsLoad(State.Section);
	}

	void Tick(float DeltaMs)
	{
		for (IModule* Module : AllModules())
		{
			if (not Module) continue;
			ModuleState& State = StateOf(Module);
			if (not State.Seen) FirstSeen(Module, State);

			if (Module->Enabled != State.WasEnabled)
			{
				State.WasEnabled = Module->Enabled;
				CurrentScope Scope(Module);
				if (Module->Enabled) Module->OnEnabled();
				else Module->OnDisabled();
			}
			if (not Module->Enabled) continue;

			if (not State.Started)
			{
				State.Started = true;
				Start(Module, TwinkieX::RunContext::Main, [Module] { Module->Main(); });
			}

			RunCoroutines(State, true, Gecko::RunContext::Main);

			CurrentScope Scope(Module);
			Module->Update(DeltaMs);
		}
	}

	template<typename Fn>
	static void ForEachEnabled(Fn&& Call)
	{
		for (IModule* Module : AllModules())
		{
			if (not Module or not Module->Enabled) continue;
			CurrentScope Scope(Module);
			Call(Module);
		}
	}

	template<typename Fn>
	static bool AnyBlocks(Fn&& Call)
	{
		bool Blocked = false;
		ForEachEnabled([&](IModule* Module) { if (Call(Module) == IModule::InputBlocking::Block) Blocked = true; });
		return Blocked;
	}

	void RenderEarly()
	{
		ForEachEnabled([](IModule* Module) { Module->RenderEarly(); });
	}

	void SimulationStep()
	{
		ForEachEnabled([](IModule* Module) { Module->SimulationStep(); });
	}

	void RunContextTick(Gecko::RunContext Context)
	{
		for (IModule* Module : AllModules())
		{
			if (not Module or not Module->Enabled) continue;
			auto Found = s_States.find(Module);
			if (Found != s_States.end()) RunCoroutines(Found->second, false, Context);
		}
	}

	bool KeyPress(bool Down, int Key)
	{
		return AnyBlocks([&](IModule* Module) { return Module->OnKeyPress(Down, Key); });
	}

	bool MouseButton(bool Down, int Button, int X, int Y)
	{
		return AnyBlocks([&](IModule* Module) { return Module->OnMouseButton(Down, Button, X, Y); });
	}

	void MouseMove(int X, int Y)
	{
		ForEachEnabled([&](IModule* Module) { Module->OnMouseMove(X, Y); });
	}

	bool MouseWheel(int X, int Y)
	{
		return AnyBlocks([&](IModule* Module) { return Module->OnMouseWheel(X, Y); });
	}

	void ProtocolUrl(const std::string& Path)
	{
		ForEachEnabled([&](IModule* Module) { Module->OnProtocolUrl(Path); });
	}

	void NodLoaded(CMwNod* Nod, uint32_t ClassId)
	{
		ForEachEnabled([&](IModule* Module)
		{
			auto Found = s_States.find(Module);
			if (Found == s_States.end()) return;
			const std::vector<uint32_t>& Ids = Found->second.LoadCallbackIds;
			if (std::find(Ids.begin(), Ids.end(), ClassId) != Ids.end()) Module->OnLoadCallback(Nod);
		});
	}

	void SaveSettings()
	{
		for (IModule* Module : AllModules())
		{
			if (not Module or not Module->Enabled) continue;
			ModuleState& State = StateOf(Module);
			CurrentScope Scope(Module);
			State.Section.Clear();
			Module->OnSettingsSave(State.Section);
		}
	}

	IModule* SetCurrent(IModule* Module)
	{
		IModule* Previous = s_Current;
		s_Current = Module;
		return Previous;
	}

	void Destroy()
	{
		for (IModule* Module : AllModules())
		{
			if (not Module) continue;
			CurrentScope Scope(Module);
			if (Module->Enabled) Module->OnDisabled();
			Module->OnDestroyed();
			TwinkieX::Dev::ResetInterceptProcs(*Module);
		}
	}

	static void AddSetting(IModule& Module, Gecko::SettingType Type, void* Address, const std::string& Name, const TwinkieX::Settings::Options& Options, const std::vector<std::pair<std::string, int32_t>>& EnumValues = {})
	{
		ModuleState& State = StateOf(&Module);
		auto Setting = std::make_shared<Gecko::PluginSetting>();
		Setting->ModuleOwner = &Module;
		Setting->VarName = Options.Key.empty() ? Name : Options.Key;
		Setting->Name = Name;
		Setting->Description = Options.Description;
		Setting->Category = Options.Category;
		Setting->Type = Type;
		Setting->Address = Address;
		Setting->EnumValues = EnumValues;
		Setting->Hidden = Options.Hidden;
		Setting->Drag = Options.Drag;
		Setting->Color = Options.Color;
		Setting->Multiline = Options.Multiline;
		Setting->Password = Options.Password;
		Setting->Min = Options.Min;
		Setting->Max = Options.Max;
		Setting->Step = Options.Step;
		if (Options.If) Setting->If = Gecko::SettingCondition{ nullptr, (void*)Options.If, std::nullopt, Options.NegateIf };
		if (Options.EnableIf) Setting->EnableIf = Gecko::SettingCondition{ nullptr, (void*)Options.EnableIf, std::nullopt, Options.NegateEnableIf };
		Setting->ModuleBeforeRender = Options.BeforeRender;
		Setting->ModuleAfterRender = Options.AfterRender;

		if (Type == Gecko::SettingType::String) Setting->DefaultString = *(const std::string*)Address;
		else
		{
			const uint8_t* Bytes = (const uint8_t*)Address;
			Setting->Default.assign(Bytes, Bytes + Gecko::SettingValueSize(Type));
		}

		std::erase_if(State.Settings, [&Setting](const auto& Existing) { return Existing->VarName == Setting->VarName; });
		State.Settings.push_back(Setting);

		if (not Veridian::VastVeridian) return;
		Gecko::PluginSetting* Raw = Setting.get();
		Veridian::VCustomFns Custom;
		Custom.ToString = [Raw] { return Raw->ToString(); };
		Custom.IsDefault = [Raw] { return Raw->IsDefault(); };
		Custom.FromString = [Raw, Id = std::string(Module.ID)](const std::string& Text)
		{
			if (Raw->FromString(Text)) return true;
			LoggertTwink.warn(LogFormat("[{}] {}: couldn't read the saved value {}", Id, Raw->Key(), Text));
			return false;
		};
		Veridian::Register(State.Section.Name, Setting->VarName, Setting->Name, Veridian::VSettingType::VCustom, Address, true, {}, Custom);
	}
}

namespace TwinkieX
{
	using namespace TwinkModules;

	IModule* CurrentModule()
	{
		return s_Current;
	}

	Awaitable StartNew(std::function<void()> Function)
	{
		return Start(s_Current, RunContext::Main, std::move(Function));
	}

	Awaitable StartWithRunContext(RunContext Context, std::function<void()> Function)
	{
		return Start(s_Current, Context, std::move(Function));
	}

	bool IsRunning(const Awaitable& Coroutine)
	{
		return Coroutine and Coroutine->Running;
	}

	Awaitable WithRunContext(const Awaitable& Coroutine, RunContext Context)
	{
		if (Coroutine) Coroutine->Context = Context;
		return Coroutine;
	}

	void YieldFrame()
	{
		SuspendRunning();
	}

	void YieldFrames(int32_t Frames)
	{
		if (s_Running) s_Running->FramesLeft = (std::max)(Frames - 1, 0);
		SuspendRunning();
	}

	void Sleep(uint64_t Ms)
	{
		if (s_Running) s_Running->WakeAt = NowMs() + (double)Ms;
		SuspendRunning();
	}

	void Await(const Awaitable& Coroutine)
	{
		Await(std::vector<Awaitable>{ Coroutine });
	}

	void Await(const std::vector<Awaitable>& Coroutines)
	{
		if (s_Running)
		{
			s_Running->Awaiting = Coroutines;
			s_Running->WaitForAny = false;
		}
		SuspendRunning();
	}

	void AwaitAny(const std::vector<Awaitable>& Coroutines)
	{
		if (s_Running)
		{
			s_Running->Awaiting = Coroutines;
			s_Running->WaitForAny = true;
		}
		SuspendRunning();
	}

	void RegisterLoadCallback(uint32_t ClassId)
	{
		if (not s_Current) return;
		std::vector<uint32_t>& Ids = StateOf(s_Current).LoadCallbackIds;
		if (std::find(Ids.begin(), Ids.end(), ClassId) == Ids.end()) Ids.push_back(ClassId);
	}

	void UnregisterLoadCallback(uint32_t ClassId)
	{
		if (s_Current) std::erase(StateOf(s_Current).LoadCallbackIds, ClassId);
	}
}

namespace TwinkieX::Settings
{
	using Gecko::SettingType;
	using TwinkModules::AddSetting;

	void Add(IModule& Module, bool& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Bool, &Value, Name, Setting); }
	void Add(IModule& Module, int8_t& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Int8, &Value, Name, Setting); }
	void Add(IModule& Module, int16_t& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Int16, &Value, Name, Setting); }
	void Add(IModule& Module, int32_t& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Int32, &Value, Name, Setting); }
	void Add(IModule& Module, uint8_t& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Uint8, &Value, Name, Setting); }
	void Add(IModule& Module, uint16_t& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Uint16, &Value, Name, Setting); }
	void Add(IModule& Module, uint32_t& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Uint32, &Value, Name, Setting); }
	void Add(IModule& Module, float& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Float, &Value, Name, Setting); }
	void Add(IModule& Module, double& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Double, &Value, Name, Setting); }
	void Add(IModule& Module, std::string& Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::String, &Value, Name, Setting); }
	void AddVec2(IModule& Module, float* Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Vec2, Value, Name, Setting); }
	void AddVec3(IModule& Module, float* Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Vec3, Value, Name, Setting); }
	void AddVec4(IModule& Module, float* Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Vec4, Value, Name, Setting); }
	void AddInt2(IModule& Module, int32_t* Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Int2, Value, Name, Setting); }
	void AddInt3(IModule& Module, int32_t* Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Int3, Value, Name, Setting); }
	void AddNat2(IModule& Module, uint32_t* Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Nat2, Value, Name, Setting); }
	void AddNat3(IModule& Module, uint32_t* Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Nat3, Value, Name, Setting); }
	void AddQuat(IModule& Module, float* Value, const std::string& Name, const Options& Setting) { AddSetting(Module, SettingType::Quat, Value, Name, Setting); }

	void AddEnum(IModule& Module, int32_t& Value, const std::string& Name, const std::vector<std::pair<std::string, int32_t>>& Values, const Options& Setting)
	{
		AddSetting(Module, SettingType::Enum, &Value, Name, Setting, Values);
	}

	void AddTab(IModule& Module, const std::string& Name, std::function<void()> Render, const std::string& Icon, int32_t Order)
	{
		TwinkModules::StateOf(&Module).Tabs.push_back({ Name, Icon, Order, std::move(Render) });
	}

	void Reset(IModule& Module, const std::string& Key)
	{
		for (const auto& Setting : TwinkModules::StateOf(&Module).Settings)
		{
			if (Setting->VarName != Key or Setting->IsDefault()) continue;
			Setting->Reset();
			Gecko::NotifySettingChanged(*Setting);
		}
	}

	Gecko::SettingsSection& Section(IModule& Module)
	{
		return TwinkModules::StateOf(&Module).Section;
	}

	void Save(IModule& Module)
	{
		TwinkModules::ModuleState& State = TwinkModules::StateOf(&Module);
		TwinkModules::CurrentScope Scope(&Module);
		State.Section.Clear();
		Module.OnSettingsSave(State.Section);
		if (Veridian::VastVeridian) Veridian::VastVeridian->Save();
	}

	void OpenSettings(IModule& Module)
	{
		if (not TwinkUiState::UiMgr) return;
		TwinkUiState::UiMgr->ShowSettings = true;
		Veridian::SetActiveSection(TwinkModules::StateOf(&Module).Section.Name);
	}
}
