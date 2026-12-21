#include "pch.h"
#include "ScriptManager.h"
#include <Twinkie/TwinkModules/TwinkModules.h>

#define CCPP_IMPL
#include <ccpp.h>

#include <fstream>
#include <unordered_set>

#include "Exports/Global/Global.h"
#include "Exports/Math/Math.h"
#include "Exports/Text/ExportText.h"
#include "Exports/String/ExportString.h"
#include "Exports/Time/ExportTime.h"
#include "Exports/IO/ExportIO.h"
#include "Exports/Icons/Icons.h"
#include "Exports/Trackmania/Trackmania.h"
#include "Exports/imgui/ExportImgui.h"
#include "Exports/Json/ExportJson.h"
#include "Exports/Extras/ExportExtras.h"
#include "Exports/Nvg/ExportNvg.h"
#include "Exports/Reflection/Reflection.h"
#include "Exports/Fids/Fids.h"
#include "Exports/Import/Import.h"
#include "Exports/Tests/Tests.h"
#include "Exports/Xml/Xml.h"
#include "Exports/Net/Socket.h"
#include "Exports/SQLite/SQLite.h"
#include "Exports/Audio/Audio.h"
#include "Exports/Discord/Discord.h"
#include "Exports/Net/Net.h"
#include "Exports/Dev/Dev.h"
#include "Exports/Meta/Meta.h"
#include "Exports/Settings/ExportSettings.h"
#include "GameCallbacks.h"
#include <Twinkie/TwinkSettings/TwinkSettings.h>
#include <Utils/Folders.h>

namespace Gecko
{
	ScriptManager* TheScriptManager = nullptr;

	/*
	!CompatMeta
	for     Global
	with    void Main()
	with    void Render()
	with    void RenderInterface()
	with    void RenderMenu()
	with    void RenderMenuMain()
	with    void RenderSettings()
	with    void RenderEarly()
	being   callback
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	/*
	!CompatMeta
	for     Global
	with    void Update(float dt)
	with    void OnDisabled()
	with    void OnEnabled()
	with    void OnDestroyed()
	with    void OnSettingsChanged()
	with    void OnSettingsSave(Settings::Section& section)
	with    void OnSettingsLoad(Settings::Section& section)
	with    void OnKeyPress(bool down, VirtualKey key)
	with    UI::InputBlocking OnKeyPress(bool down, VirtualKey key)
	with    void OnMouseButton(bool down, int button, int x, int y)
	with    UI::InputBlocking OnMouseButton(bool down, int button, int x, int y)
	with    void OnMouseMove(int x, int y)
	with    void OnMouseWheel(int x, int y)
	with    UI::InputBlocking OnMouseWheel(int x, int y)
	being   callback
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	/*
	!CompatMeta
	for     Global
	with    void OnLoadCallback(CMwNod@ nod)
	being   callback
	declare full
	games   TMCN, TMU, ESWC, TMO, TMS, TMSX, TM1
	since   v1.0.0
	!CompatMeta
	*/
	/*
	!CompatMeta
	for     Global
	with    void SimulationStep()
	being   callback
	declare added
	games   TMCN, TMU, ESWC, TMO, TMS, TMSX, TM1
	since   v1.0.0
	!CompatMeta
	*/
	// Must be synced with CallbackType
	const char* CallbackTypeSignatures[] =
	{
		"void Main()",
		"void Render()",
		"void RenderInterface()",
		"void RenderMenu()",
		"void RenderMenuMain()",
		"void RenderSettings()",
		"void RenderEarly()",
		"void Update(float dt)",
		"void SimulationStep()",
		"void OnDisabled()",
		"void OnEnabled()",
		"void OnDestroyed()",
		"void OnSettingsChanged()",
		"void OnSettingsSave(Settings::Section& section)",
		"void OnSettingsLoad(Settings::Section& section)",
		"void OnKeyPress(bool down, VirtualKey key)",
		"UI::InputBlocking OnKeyPress(bool down, VirtualKey key)",
		"void OnMouseButton(bool down, int button, int x, int y)",
		"UI::InputBlocking OnMouseButton(bool down, int button, int x, int y)",
		"void OnMouseMove(int x, int y)",
		"void OnMouseWheel(int x, int y)",
		"UI::InputBlocking OnMouseWheel(int x, int y)",
		"void OnProtocolUrl(const string &in path)",
		"void OnLoadCallback(CMwNod@ nod)"
	};

	void ScriptCtxLineCallback(asIScriptContext* Ctx, std::chrono::time_point<std::chrono::system_clock>* Timeout)
	{
		if (std::chrono::system_clock::now() >= *Timeout)
		{
			Ctx->Suspend();
			Script* Active = TheScriptManager->GetActiveScript();
			if (!Active) return;
			Active->Enabled = false;
			LoggertAngelscript.error(LogFormat("[{}] Disabled: a callback ran past its time limit without yielding", (const char*)Active->Id.c_str()));
		}
	}

	static std::u8string FromStr(const std::string& that)
	{
		return (char8_t*)that.c_str();
	}

	void MessageCallback(const asSMessageInfo* msg, void* param)
	{
		const char* type = "ERR ";
		if (msg->type == asMSGTYPE_WARNING)
			type = "WARN";
		else if (msg->type == asMSGTYPE_INFORMATION)
			type = "INFO";
#ifdef _DEBUG
		printf("%s (%d, %d) : %s : %s\n", msg->section, msg->row, msg->col, type, msg->message);
#endif
		auto message = FromStr(std::format("{} ({}, {}) : {} : {}", msg->section, msg->row, msg->col, type, msg->message));
		if (msg->type == asMSGTYPE_WARNING)
			LoggertAngelscript.warn (message);
		else if (msg->type == asMSGTYPE_INFORMATION and TheScriptManager and TheScriptManager->VerboseCompileLog)
			LoggertAngelscript.print(message);
		else if (msg->type == asMSGTYPE_INFORMATION)
			LoggertAngelscript.trace(message);
		else
			LoggertAngelscript.error(message);
	}

	static void LogException(const Script& Script, asIScriptContext* Ctx)
	{
		const char* Section = nullptr;
		int Line = Ctx->GetExceptionLineNumber(nullptr, &Section);
		asIScriptFunction* Function = Ctx->GetExceptionFunction();
		LoggertAngelscript.error(FromStr(std::format("[{}] Exception '{}' in {} ({}, line {})", (const char*)Script.Id.c_str(), Ctx->GetExceptionString(), Function ? Function->GetDeclaration() : "?", Section ? Section : "?", Line)));
	}

	static std::u8string ToU8(std::string_view Str)
	{
		return std::u8string((const char8_t*)Str.data(), Str.size());
	}

	static bool IsSameIdentifier(std::u8string_view Identifier, std::string_view Other)
	{
		if (Identifier.size() != Other.size()) return false;
		for (size_t Idx = 0; Idx < Identifier.size(); Idx++)
		{
			if (std::tolower((uint8_t)Identifier[Idx]) != std::tolower((uint8_t)Other[Idx])) return false;
		}
		return true;
	}

	static std::u8string NormalizeScriptPath(std::string_view Path)
	{
		std::u8string Normal = ToU8(Path);
		std::replace(Normal.begin(), Normal.end(), u8'\\', u8'/');
		while (Normal.starts_with(u8"./")) Normal.erase(0, 2);
		return Normal;
	}

	static std::string DependencyDefine(std::u8string_view Identifier)
	{
		std::string Define = "DEPENDENCY_";
		for (char8_t Char : Identifier)
		{
			Define += std::isalnum((uint8_t)Char) ? (char)std::toupper((uint8_t)Char) : '_';
		}
		return Define;
	}

	static void LogCompiling(const std::u8string& Name)
	{
		std::u8string Message = FromStr(std::format("Compiling {}", (const char*)Name.c_str()));
		if (TheScriptManager and TheScriptManager->VerboseCompileLog) LoggertAngelscript.print(Message);
		else LoggertAngelscript.trace(Message);
	}

	static std::chrono::milliseconds ScriptTimeout(const Script& Script, std::chrono::milliseconds Default)
	{
		return Script.Manifest.TimeoutMs ? std::chrono::milliseconds(*Script.Manifest.TimeoutMs) : Default;
	}

	static int ExecuteContext(Script& Script, asIScriptContext* Ctx, [[maybe_unused]] std::chrono::milliseconds Timeout)
	{
#ifndef _DEBUG
		static std::chrono::time_point<std::chrono::system_clock> When;
		When = std::chrono::system_clock::now() + Timeout;

		if (Timeout.count() > 0) Ctx->SetLineCallback(asFUNCTION(ScriptCtxLineCallback), &When, asCALL_CDECL);
		else Ctx->ClearLineCallback();
#endif
		TwinkSettings::SetExecutingPlugin(Script.DisplayName);
		auto Started = std::chrono::steady_clock::now();
		int r = Ctx->Execute();
		Script.FrameTimeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Started).count();
		TwinkSettings::SetExecutingPlugin(u8"");
		if (r == asEXECUTION_EXCEPTION) LogException(Script, Ctx);
		return r;
	}

	ScriptManager::ScriptManager()
	{
		Engine->SetEngineProperty(asEP_PROPERTY_ACCESSOR_MODE, 2);
		Engine->SetEngineProperty(asEP_DISALLOW_EMPTY_LIST_ELEMENTS, true);
		Engine->SetMessageCallback(asFUNCTION(MessageCallback), nullptr, asCALL_CDECL);

		auto Register = [this](const char* Name, void (*Registrar)(asIScriptEngine*))
		{
			auto Start = std::chrono::steady_clock::now();
			asUINT Functions = Engine->GetGlobalFunctionCount();
			asUINT Types = Engine->GetObjectTypeCount();
			Registrar(Engine);
			LoggertAngelscript.verbose(LogFormat("Registered {} in {} ms: {} functions, {} types", Name, LogMsSince(Start), Engine->GetGlobalFunctionCount() - Functions, Engine->GetObjectTypeCount() - Types));
		};

		// The math types come first, since the game's classes have members of those types
		Register("math types", Exports::Math::RegisterTypes);
		Register("base types", Exports::Global::RegisterBaseTypes);
		Register("wstring", Exports::String::RegisterWString);
		Register("game classes", Exports::Trackmania::Registrar);
		Register("globals", Exports::Global::Registrar);
		Register("Json", Exports::Json::Registrar);
		Register("Regex, Crypto, Display, Math::Randomizer", Exports::Extras::Registrar);
		Register("string", Exports::String::Registrar);
		Register("Time", Exports::Time::Registrar);
		Register("IO", Exports::IO::Registrar);
		Register("Math", Exports::Math::Registrar);
		Register("Text", Exports::Text::Registrar);
		Register("Icons", Exports::Icons::Registrar);
		Register("Reflection", Exports::Reflection::Registrar);
		Register("Fids", Exports::Fids::Registrar);
		Register("UI", Exports::ImGui::Registrar);
		Register("nvg", Exports::Nvg::Registrar);
		Register("Net", Exports::Net::Registrar);
		Register("Dev", Exports::Dev::Registrar);
		Register("Import", Exports::Import::Registrar);
		Register("Tests", Exports::Tests::Registrar);
		Register("XML", Exports::Xml::Registrar);
		Register("Net::Socket", Exports::NetSocket::Registrar);
		Register("SQLite", Exports::SQLite::Registrar);
		Register("Audio", Exports::Audio::Registrar);
		Register("Discord", Exports::Discord::Registrar);
		Register("Settings", Exports::Settings::Registrar);
		Register("Meta", Exports::Meta::Registrar);

		LoggertAngelscript.print(LogFormat("Registered {} functions, {} types, {} enums and {} funcdefs", Engine->GetGlobalFunctionCount(), Engine->GetObjectTypeCount(), Engine->GetEnumCount(), Engine->GetFuncdefCount()));	}

	ScriptManager::~ScriptManager()
	{
		UninstallGameCallbacks();
		UnregisterPluginStates();
		Exports::Dev::RemoveAllProcIntercepts();

		for (size_t Idx = 0; Idx < Scripts.size(); Idx++)
		{
			UnloadScriptSettings(*Scripts[Idx]);
			RunCallback(Idx, CallbackType::OnDestroyed);
			StopCoroutines(*Scripts[Idx]);
			Scripts[Idx]->Ctxs.ReleaseAll();
		}

		Engine->ShutDownAndRelease();

		Exports::Audio::Shutdown();
		Exports::Discord::Cleanup();

		Exports::Trackmania::Cleanup();
	}

	Script* ScriptManager::GetActiveScript()
	{
		return Scripts[ActiveScriptIdx].get();
	}

	asIScriptContext* ScriptManager::GetActiveContext()
	{
		return Scripts[ActiveScriptIdx]->Ctxs[(size_t)ActiveCallbackType];
	}

	void ScriptManager::BuildScriptByCallback(Script& Script, CallbackType CallbackType)
	{
		asIScriptContext*& Ctx = Script.Ctxs[(size_t)CallbackType];
		if (Ctx)
		{
			Ctx->Release();
			Ctx = nullptr;
		}

		auto Module = Engine->GetModule((const char*)Script.Name.c_str());
		auto CallbackFn = Module ? Module->GetFunctionByDecl(CallbackTypeSignatures[(size_t)CallbackType]) : nullptr;
		if (!CallbackFn) return;

		Ctx = Engine->CreateContext();
		if (Ctx->Prepare(CallbackFn) < 0)
		{
			Ctx->Release();
			Ctx = nullptr;
		}
	}

	bool ScriptManager::IsExecutingRenderCallback()
	{
		switch (ActiveCallbackType)
		{
		case CallbackType::Render:
		case CallbackType::RenderInterface:
		case CallbackType::RenderMenu:
		case CallbackType::RenderMenuMain:
		case CallbackType::RenderSettings:
		case CallbackType::RenderEarly:
			return true;
		default:
			return false;
		}
	}

	WaitState* ScriptManager::CurrentWaitState()
	{
		asIScriptContext* Ctx = asGetActiveContext();
		if (!Ctx || Ctx->IsNested() || ActiveCallbackType != CallbackType::Main) return nullptr;
		if (ActiveScriptIdx < 0 || ActiveScriptIdx >= (intmax_t)Scripts.size()) return nullptr;

		Script& Current = *Scripts[ActiveScriptIdx];
		if (Ctx == Current.Ctxs[(size_t)CallbackType::Main]) return &Current.MainWait;
		for (Coroutine* Co : Current.Coroutines)
		{
			if (Co->Ctx == Ctx) return &Co->Wait;
		}
		return nullptr;
	}

	void ScriptManager::StopCoroutines(Script& Script)
	{
		for (Coroutine* Co : Script.Coroutines)
		{
			Co->Stop();
			Co->Release();
		}
		Script.Coroutines.clear();
		Script.MainWait.Clear();
		Script.LoadCallbackIds.clear();
	}

	void ScriptManager::RunMainTick(Script& Script)
	{
		asIScriptContext*& Main = Script.Ctxs[(size_t)CallbackType::Main];
		if (Main && Script.MainWait.Ready())
		{
			if (ExecuteContext(Script, Main, ScriptTimeout(Script, TimeoutDurationMs)) != asEXECUTION_SUSPENDED)
			{
				Main->Release();
				Main = nullptr;
				Script.MainWait.Clear();
			}
		}

		RunCoroutines(Script, true, RunContext::Main);
	}

	void ScriptManager::RunCoroutines(Script& Script, bool MainTick, RunContext Context)
	{
		for (size_t Idx = 0; Idx < Script.Coroutines.size() && Script.Enabled; Idx++)
		{
			Coroutine* Co = Script.Coroutines[Idx];
			bool InContext = MainTick ? !IsRunContextActive(Co->Context) : Co->Context == Context;
			if (!InContext || !Co->Ctx || !Co->Wait.Ready()) continue;
			if (ExecuteContext(Script, Co->Ctx, ScriptTimeout(Script, TimeoutDurationMs)) != asEXECUTION_SUSPENDED) Co->Stop();
		}

		std::erase_if(Script.Coroutines, [](Coroutine* Co)
		{
			if (Co->Running) return false;
			Co->Release();
			return true;
		});
	}

	void ScriptManager::RunContextTick(RunContext Context)
	{
		if (Running) return;

		for (size_t Idx = 0; Idx < Scripts.size(); Idx++)
		{
			Script& Script = *Scripts[Idx];
			if (!Script.Enabled || Script.Unstable || Script.Coroutines.empty()) continue;

			Running = true;
			ActiveScriptIdx = (intmax_t)Idx;
			ActiveCallbackType = CallbackType::Main;

			RunCoroutines(Script, false, Context);

			ActiveScriptIdx = -1;
			Running = false;
		}
	}

	void ScriptManager::InvokeLoadCallbacks(CMwNod* Nod, uint32_t ClassId)
	{
		for (size_t Idx = 0; Idx < Scripts.size(); Idx++)
		{
			Script& Target = *Scripts[Idx];
			if (!Target.Enabled || std::find(Target.LoadCallbackIds.begin(), Target.LoadCallbackIds.end(), ClassId) == Target.LoadCallbackIds.end()) continue;

			asIScriptModule* Module = Engine->GetModule((const char*)Target.Name.c_str());
			asIScriptFunction* Callback = Module ? Module->GetFunctionByDecl(CallbackTypeSignatures[(size_t)CallbackType::OnLoadCallback]) : nullptr;
			CallFunction(Target, Callback, CallbackType::OnLoadCallback, [Nod](asIScriptContext* Ctx) { Ctx->SetArgObject(0, Nod); });
		}
	}

	size_t ScriptManager::IndexOf(const Script* Target) const
	{
		for (size_t Idx = 0; Idx < Scripts.size(); Idx++)
		{
			if (Scripts[Idx].get() == Target) return Idx;
		}
		return Scripts.size();
	}

	Script* ScriptManager::FindScript(std::string_view Identifier)
	{
		Script* Unloaded = nullptr;
		for (auto& Script : AllScripts())
		{
			if (!IsSameIdentifier(Script.Id, Identifier)) continue;
			if (Script.LoadError.empty()) return &Script;
			if (!Unloaded) Unloaded = &Script;
		}
		return Unloaded;
	}

	bool ScriptManager::BuildScript(Script& Script)
	{
		UnloadScriptSettings(Script);
		Script.Settings.clear();
		Script.SettingsTabs.clear();
		Script.Tests.clear();
		if (!Script.LoadError.empty())
		{
			LoggertAngelscript.verbose(LogFormat("[{}] Not building it: {}", (const char*)Script.Id.c_str(), Script.LoadError));
			return false;
		}

		auto Start = std::chrono::steady_clock::now();

		LogCompiling(Script.Id);

		if (size_t ScriptIdx = IndexOf(&Script); ScriptIdx < Scripts.size())
		{
			RunCallback(ScriptIdx, CallbackType::OnDestroyed);
		}

		StopCoroutines(Script);

		Exports::Dev::RemoveProcIntercepts((const char*)Script.Name.c_str());
		if (Engine->GetModule((const char*)Script.Name.c_str()))
		{
			Engine->DiscardModule((const char*)Script.Name.c_str());
		}

		std::vector<std::string> Defines = Script.Manifest.Defines;
		std::vector<::Gecko::Script*> ExportSources;
		std::unordered_set<::Gecko::Script*> Visited;

		std::function<void(::Gecko::Script*)> AddExports = [&](::Gecko::Script* Dependency)
		{
			if (!Dependency or !Dependency->LoadError.empty() or Visited.contains(Dependency)) return;
			Visited.insert(Dependency);
			ExportSources.push_back(Dependency);
			for (const std::string& Exported : Dependency->Manifest.ExportDependencies) AddExports(FindScript(Exported));
		};

		for (const std::vector<std::string>* List : { &Script.Manifest.Dependencies, &Script.Manifest.OptionalDependencies })
		{
			for (const std::string& Identifier : *List)
			{
				::Gecko::Script* Dependency = FindScript(Identifier);
				if (!Dependency or !Dependency->LoadError.empty()) continue;

				Defines.push_back(DependencyDefine(Dependency->Id));
				AddExports(Dependency);
			}
		}

		ScriptBuilder.StartNewModule(Engine, (const char*)Script.Name.c_str());
		for (size_t SourceIdx = 0; SourceIdx < Script.SourceCodes.size(); SourceIdx++)
		{
			// The builder skips sections whose name was already added, so every source needs its own name
			const std::u8string& SectionName = SourceIdx < Script.SourceNames.size() ? Script.SourceNames[SourceIdx] : Script.Name;
			LogCompiling(SectionName);

			std::u8string SourceCode = Script.SourceCodes[SourceIdx];
			Preprocess(SourceCode, Defines);
			ScriptBuilder.AddSectionFromMemory((const char*)SectionName.c_str(), (const char*)SourceCode.c_str());
		}
		for (::Gecko::Script* Dependency : ExportSources)
		{
			for (size_t ExportIdx = 0; ExportIdx < Dependency->ExportCodes.size(); ExportIdx++)
			{
				std::u8string SectionName = Dependency->Id + u8"/" + Dependency->ExportNames[ExportIdx];
				LogCompiling(SectionName);

				std::u8string SourceCode = Dependency->ExportCodes[ExportIdx];
				Preprocess(SourceCode, Defines);
				ScriptBuilder.AddSectionFromMemory((const char*)SectionName.c_str(), (const char*)SourceCode.c_str());
			}
		}
		int BuildResult = ScriptBuilder.BuildModule();
		CollectSettings(Script, Engine->GetModule((const char*)Script.Name.c_str()), ScriptBuilder);

		CallbackType CallbackType = CallbackType::Main;
		for ([[maybe_unused]] auto& _ : CallbackTypeSignatures)
		{
			BuildScriptByCallback(Script, CallbackType);
			(*(uint32_t*)&CallbackType)++;
		}

		if (BuildResult < 0)
		{
			LoggertAngelscript.error(LogFormat("[{}] Build failed after {} ms", (const char*)Script.Id.c_str(), LogMsSince(Start)));
			return false;
		}

		if constexpr (ILoggert::VerboseEnabled)
		{
			std::string Callbacks;
			for (size_t Idx = 0; Idx < std::size(CallbackTypeSignatures); Idx++)
			{
				if (!Script.Ctxs[Idx]) continue;
				if (!Callbacks.empty()) Callbacks += ", ";
				Callbacks += CallbackTypeSignatures[Idx];
			}
			LoggertAngelscript.verbose(LogFormat("[{}] Callbacks: {}", (const char*)Script.Id.c_str(), Callbacks.empty() ? "none" : Callbacks));
			LoggertAngelscript.verbose(LogFormat("[{}] {} defines, {} exports from dependencies, {} settings", (const char*)Script.Id.c_str(), Defines.size(), ExportSources.size(), Script.Settings.size()));
		}
		LoggertAngelscript.print(LogFormat("[{}] Built {} sources in {} ms", (const char*)Script.Id.c_str(), Script.SourceCodes.size(), LogMsSince(Start)));
		return true;
	}

	static void FailPlugin(Script& Script, std::string Error)
	{
		if (!Script.LoadError.empty()) return;
		LoggertAngelscript.error(FromStr(std::format("[{}] Not loaded: {}", (const char*)Script.Id.c_str(), Error)));
		Script.LoadError = std::move(Error);
		Script.Enabled = false;
	}

	static bool SupportsGame(const Script& Script)
	{
		const std::vector<std::string>& Games = Script.Manifest.SupportedGames;
		return Games.empty() or std::any_of(Games.begin(), Games.end(), [](const std::string& Game)
		{
			return IsSameIdentifier(std::u8string((const char8_t*)GetGameName()), Game)
#ifdef X64
				or IsSameIdentifier(u8"TMNEXT", Game)
#endif
				;
		});
	}

	void ScriptManager::ResolvePlugins()
	{
		auto Fail = FailPlugin;

		for (size_t Idx = 0; Idx < Scripts.size(); Idx++)
		{
			for (size_t Other = 0; Other < Idx; Other++)
			{
				if (Scripts[Other]->Id == Scripts[Idx]->Id) Fail(*Scripts[Idx], std::format("another plugin already uses the identifier {}", (const char*)Scripts[Idx]->Id.c_str()));
				else if (Scripts[Other]->Name == Scripts[Idx]->Name) Fail(*Scripts[Idx], std::format("another plugin already uses the module name {}", (const char*)Scripts[Idx]->Name.c_str()));
			}
		}

		for (auto& Script : AllScripts())
		{
			if (!SupportsGame(Script)) Fail(Script, std::format("{} isn't in its supported games", GetGameName()));
			std::string SignatureError = SignatureModeError(Script);
			if (!SignatureError.empty()) Fail(Script, SignatureError);
		}

		for (auto& Script : AllScripts())
		{
			if (!Script.LoadError.empty()) continue;
			for (const std::string& Blocked : Script.Manifest.Blocks)
			{
				::Gecko::Script* Target = FindScript(Blocked);
				if (Target and Target != &Script) Fail(*Target, std::format("blocked by {}", (const char*)Script.Id.c_str()));
			}
		}

		auto FailMissingDependencies = [&]
		{
			for (bool Changed = true; Changed;)
			{
				Changed = false;
				for (auto& Script : AllScripts())
				{
					if (!Script.LoadError.empty()) continue;
					for (const std::string& Identifier : Script.Manifest.Dependencies)
					{
						::Gecko::Script* Dependency = FindScript(Identifier);
						if (Dependency and Dependency->LoadError.empty()) continue;

						Fail(Script, Dependency ? std::format("its dependency {} isn't loaded", Identifier) : std::format("its dependency {} is missing", Identifier));
						Changed = true;
						break;
					}
				}
			}
		};
		FailMissingDependencies();

		std::vector<size_t> Order;
		std::vector<uint8_t> State(Scripts.size(), 0);
		std::function<bool(size_t)> Visit = [&](size_t Idx) -> bool
		{
			if (State[Idx] == 2) return true;
			if (State[Idx] == 1) return false;
			State[Idx] = 1;

			bool Acyclic = true;
			for (const std::vector<std::string>* List : { &Scripts[Idx]->Manifest.Dependencies, &Scripts[Idx]->Manifest.OptionalDependencies, &Scripts[Idx]->Manifest.ExportDependencies })
			{
				for (const std::string& Identifier : *List)
				{
					::Gecko::Script* Dependency = FindScript(Identifier);
					if (!Dependency or Dependency == Scripts[Idx].get()) continue;
					if (!Visit(IndexOf(Dependency))) Acyclic = false;
				}
			}

			State[Idx] = 2;
			Order.push_back(Idx);
			if (!Acyclic) Fail(*Scripts[Idx], "its dependencies form a cycle");
			return Acyclic;
		};
		for (size_t Idx = 0; Idx < Scripts.size(); Idx++) Visit(Idx);
		FailMissingDependencies();

		std::vector<std::unique_ptr<Script>> Sorted;
		Sorted.reserve(Scripts.size());
		for (size_t Idx : Order) Sorted.push_back(std::move(Scripts[Idx]));
		Scripts = std::move(Sorted);
	}

	void ScriptManager::BindImports()
	{
		for (auto& Script : AllScripts())
		{
			if (!Script.LoadError.empty()) continue;

			asIScriptModule* Module = Engine->GetModule((const char*)Script.Name.c_str());
			if (!Module) continue;

			for (asUINT Idx = 0; Idx < Module->GetImportedFunctionCount(); Idx++)
			{
				const char* Source = Module->GetImportedFunctionSourceModule(Idx);
				asIScriptModule* SourceModule = Source ? Engine->GetModule(Source) : nullptr;
				asIScriptFunction* Function = SourceModule ? SourceModule->GetFunctionByDecl(Module->GetImportedFunctionDeclaration(Idx)) : nullptr;

				if (!Function or Module->BindImportedFunction(Idx, Function) < 0)
				{
					LoggertAngelscript.error(FromStr(std::format("[{}] Couldn't import {} from {}", (const char*)Script.Id.c_str(), Module->GetImportedFunctionDeclaration(Idx), Source ? Source : "?")));
				}
			}
		}
	}

	void ScriptManager::BuildAll()
	{
		auto Start = std::chrono::steady_clock::now();
		ResolvePlugins();

		if constexpr (ILoggert::VerboseEnabled)
		{
			std::string Order;
			for (auto& Script : AllScripts())
			{
				if (!Order.empty()) Order += ", ";
				Order += (const char*)Script.Id.c_str();
			}
			LoggertAngelscript.verbose(LogFormat("Build order: {}", Order.empty() ? "no plugins" : Order));
		}

		size_t Built = 0;
		for (auto& Script : AllScripts())
		{
			if (BuildScript(Script)) Built++;
		}

		LoggertAngelscript.verbose(u8"Binding imports between plugins");
		BindImports();

		for (auto& Script : AllScripts())
		{
			LoadScriptSettings(Script);
		}
		RegisterPluginStates();

		LoggertAngelscript.print(LogFormat("Built {} of {} plugins in {} ms", Built, Scripts.size(), LogMsSince(Start)));	}

	static std::string PluginSectionName(const Script& Script)
	{
		return "Plugin_" + std::string((const char*)Script.Id.c_str());
	}

	void ScriptManager::LoadScriptSettings(Script& Script)
	{
		if (!Script.LoadError.empty()) return;

		Script.SettingsStore.Name = PluginSectionName(Script);
		RegisterSettings(Script, Script.SettingsStore);

		size_t ScriptIdx = IndexOf(&Script);
		Veridian::RegisterSection(Script.SettingsStore.Name, (const char*)Script.DisplayName.c_str(),
			[this, ScriptIdx] { RenderScriptSettings(ScriptIdx); },
			[this, ScriptIdx] { return ScriptIdx < Scripts.size() && HasSettingsUi(*Scripts[ScriptIdx]); });
		Veridian::SetSectionCategory(Script.SettingsStore.Name, Script.Manifest.Category);

		asIScriptModule* Module = Engine->GetModule((const char*)Script.Name.c_str());
		asIScriptFunction* Load = Module ? Module->GetFunctionByDecl(CallbackTypeSignatures[(size_t)CallbackType::OnSettingsLoad]) : nullptr;
		SettingsSection* Section = &Script.SettingsStore;
		if (Load) CallFunction(Script, Load, CallbackType::OnSettingsLoad, [Section](asIScriptContext* Ctx) { Ctx->SetArgAddress(0, Section); });
	}

	void ScriptManager::UnloadScriptSettings(Script& Script)
	{
		if (Script.SettingsStore.Name.empty()) return;
		UnregisterSettings(Script.SettingsStore);
	}

	void ScriptManager::SaveScriptSettings(Script& Script)
	{
		if (!Script.LoadError.empty() || Script.SettingsStore.Name.empty()) return;

		asIScriptModule* Module = Engine->GetModule((const char*)Script.Name.c_str());
		asIScriptFunction* Save = Module ? Module->GetFunctionByDecl(CallbackTypeSignatures[(size_t)CallbackType::OnSettingsSave]) : nullptr;
		if (!Save || !Script.Enabled) return;

		SettingsSection* Section = &Script.SettingsStore;
		Section->Clear();
		CallFunction(Script, Save, CallbackType::OnSettingsSave, [Section](asIScriptContext* Ctx) { Ctx->SetArgAddress(0, Section); });
	}

	void ScriptManager::SaveSettings()
	{
		for (auto& Script : AllScripts())
		{
			SaveScriptSettings(Script);
		}
		TwinkModules::SaveSettings();

		if (Veridian::VastVeridian) Veridian::VastVeridian->Save();
	}

	void ScriptManager::RegisterPluginStates()
	{
		if (!Veridian::VastVeridian) return;

		for (auto& Script : AllScripts())
		{
			RegisterPluginState(Script);
		}
	}

	void ScriptManager::RegisterPluginState(Script& Script)
	{
		if (!Veridian::VastVeridian) return;

		std::string Id((const char*)Script.Id.c_str());
		std::string Name((const char*)Script.DisplayName.c_str());

		Veridian::Register("PluginsFavorited", Id, Name, Veridian::VSettingType::VBool, &Script.Favorite, true);

		if (!Script.LoadError.empty()) return;

		Veridian::Register("PluginsEnabled", Id, Name, Veridian::VSettingType::VBool, &Script.Enabled, true);
		if (Script.Manifest.Essential) Script.Enabled = true;
	}

	void ScriptManager::UnregisterPluginStates()
	{
		for (auto& Script : AllScripts())
		{
			std::string Id((const char*)Script.Id.c_str());
			Veridian::Unregister("PluginsFavorited", Id);
			Veridian::Unregister("PluginsEnabled", Id);
		}
	}

	void ScriptManager::OpenSettings(const Script* Target)
	{
		SettingsOpenRequested = true;
		if (Target) Veridian::SetActiveSection(PluginSectionName(*Target));
	}

	void ScriptManager::SetFavorite(Script& Target, bool Favorite)
	{
		Target.Favorite = Favorite;
	}

	bool ScriptManager::CallFunction(Script& Target, asIScriptFunction* Function, CallbackType Type, const std::function<void(asIScriptContext*)>& SetArgs, bool* Result)
	{
		if (!Function || !Target.Enabled || Target.Unstable) return false;
		size_t TargetIdx = IndexOf(&Target);
		if (TargetIdx >= Scripts.size()) return false;

		asIScriptContext* Active = asGetActiveContext();
		bool Nested = Active && Active->GetEngine() == Engine && Active->PushState() >= 0;
		asIScriptContext* Ctx = Nested ? Active : Engine->RequestContext();
		if (!Ctx) return false;

		intmax_t PreviousScriptIdx = ActiveScriptIdx;
		CallbackType PreviousCallbackType = ActiveCallbackType;
		bool PreviousRunning = Running;

		ActiveScriptIdx = (intmax_t)TargetIdx;
		ActiveCallbackType = Type;
		Running = true;
		bool RenderCallback = not Nested and IsExecutingRenderCallback();
		if (RenderCallback) Exports::ImGui::CaptureStackBase();

		int r = Ctx->Prepare(Function);
		if (r >= 0)
		{
			if (SetArgs) SetArgs(Ctx);
			r = Nested ? Ctx->Execute() : ExecuteContext(Target, Ctx, ScriptTimeout(Target, TimeoutDurationMs));
			if (Nested && r == asEXECUTION_EXCEPTION) LogException(Target, Ctx);
		}

		bool Finished = r == asEXECUTION_FINISHED;
		if (Finished && Result) *Result = Ctx->GetReturnByte() != 0;
		if (RenderCallback && Exports::ImGui::RecoverStack()) MarkUnstable(Target);

		ActiveScriptIdx = PreviousScriptIdx;
		ActiveCallbackType = PreviousCallbackType;
		Running = PreviousRunning;

		if (Nested)
		{
			Ctx->PopState();
		}
		else
		{
			Ctx->ClearLineCallback();
			Engine->ReturnContext(Ctx);
		}
		return Finished;
	}

	static bool ReturnsInputBlocking(CallbackType CallbackType)
	{
		return CallbackType == CallbackType::OnKeyPress_InputBlockingReturn
			|| CallbackType == CallbackType::OnMouseButton_InputBlockingReturn
			|| CallbackType == CallbackType::OnMouseWheel_InputBlockingReturn;
	}

	bool ScriptManager::RunAll(CallbackType CallbackType, const std::function<void(asIScriptContext*)>& SetArgs)
	{
		if (CallbackType == CallbackType::Main)
		{
			MainThreadId = GetCurrentThreadId();
			if (!GameCallbacksInstalled)
			{
				LoggertAngelscript.print(LogFormat("First Main tick, on thread {}", MainThreadId));
				InstallGameCallbacks();
				GameCallbacksInstalled = true;
			}
		}

		bool Blocked = false;
		for (size_t Idx = 0; Idx < Scripts.size(); Idx++)
		{
			if (RunCallback(Idx, CallbackType, SetArgs)) Blocked = true;
		}
		return Blocked;
	}

	bool ScriptManager::RunCallback(size_t ScriptIdx, CallbackType CallbackType, const std::function<void(asIScriptContext*)>& SetArgs)
	{
		if (Running || ScriptIdx >= Scripts.size()) return false;

		Script& Script = *Scripts[ScriptIdx];
		if (!Script.Enabled || Script.Unstable) return false;
		if (CallbackType != CallbackType::Main && !Script.Ctxs[(size_t)CallbackType]) return false;

		Running = true;
		ActiveScriptIdx = (intmax_t)ScriptIdx;
		ActiveCallbackType = CallbackType;
		bool RenderCallback = IsExecutingRenderCallback();
		if (RenderCallback) Exports::ImGui::CaptureStackBase();

		bool Blocked = false;
		if (CallbackType == CallbackType::Main)
		{
			RunMainTick(Script);
		}
		else
		{
			asIScriptContext*& Ctx = Script.Ctxs[(size_t)CallbackType];
			if (SetArgs && Ctx->GetState() == asEXECUTION_PREPARED) SetArgs(Ctx);

			int r = ExecuteContext(Script, Ctx, ScriptTimeout(Script, TimeoutDurationMs));
			if (r != asEXECUTION_SUSPENDED)
			{
				if (r == asEXECUTION_FINISHED && ReturnsInputBlocking(CallbackType)) Blocked = Ctx->GetReturnDWord() == 1;

				auto Module = Engine->GetModule((const char*)Script.Name.c_str());
				auto CallbackFn = Module ? Module->GetFunctionByDecl(CallbackTypeSignatures[(size_t)CallbackType]) : nullptr;
				if (!CallbackFn || Ctx->Prepare(CallbackFn) < 0)
				{
					Ctx->Release();
					Ctx = nullptr;
				}
			}
		}

		if (RenderCallback && Exports::ImGui::RecoverStack()) MarkUnstable(Script);

		ActiveCallbackType = CallbackType::Main;
		ActiveScriptIdx = -1;
		Running = false;
		return Blocked;
	}

	void ScriptManager::SetEnabled(size_t ScriptIdx, bool Enabled)
	{
		if (ScriptIdx >= Scripts.size() || Scripts[ScriptIdx]->Enabled == Enabled) return;
		if (Enabled && !Scripts[ScriptIdx]->LoadError.empty()) return;
		if (!Enabled && Scripts[ScriptIdx]->Manifest.Essential) return;

		if (Enabled)
		{
			Scripts[ScriptIdx]->Enabled = true;
			RunCallback(ScriptIdx, CallbackType::OnEnabled);
		}
		else
		{
			RunCallback(ScriptIdx, CallbackType::OnDisabled);
			Scripts[ScriptIdx]->Enabled = false;
		}
	}

	bool ScriptManager::HasSettingsUi(const Script& Current)
	{
		if (!Current.Enabled || !Current.LoadError.empty()) return false;

		bool HasVisibleSettings = std::any_of(Current.Settings.begin(), Current.Settings.end(), [](const std::shared_ptr<PluginSetting>& Setting) { return !Setting->Hidden; });
		return HasVisibleSettings || !Current.SettingsTabs.empty() || Current.Ctxs[(size_t)CallbackType::RenderSettings];
	}

	static std::string SettingCategory(const PluginSetting& Setting)
	{
		return Setting.Category.empty() ? "General" : Setting.Category;
	}

	void ScriptManager::RenderScriptSettings(size_t ScriptIdx)
	{
		if (ScriptIdx >= Scripts.size() || !HasSettingsUi(*Scripts[ScriptIdx])) return;

		Script& Current = *Scripts[ScriptIdx];

		std::vector<std::string> Categories;
		for (const auto& Setting : Current.Settings)
		{
			if (Setting->Hidden) continue;
			std::string Category = SettingCategory(*Setting);
			if (std::find(Categories.begin(), Categories.end(), Category) == Categories.end()) Categories.push_back(std::move(Category));
		}

		asIScriptModule* Module = Engine->GetModule((const char*)Current.Name.c_str());
		asIScriptFunction* Callback = Module && Current.Ctxs[(size_t)CallbackType::RenderSettings] ? Module->GetFunctionByDecl(CallbackTypeSignatures[(size_t)CallbackType::RenderSettings]) : nullptr;
		if (std::any_of(Current.SettingsTabs.begin(), Current.SettingsTabs.end(), [Callback](const SettingsTab& Tab) { return Tab.Function == Callback; })) Callback = nullptr;

		size_t PageCount = Categories.size() + Current.SettingsTabs.size() + (Callback ? 1 : 0);
		if (PageCount == 0) return;

		auto RenderCategory = [&](const std::string& Category)
		{
			std::vector<std::shared_ptr<PluginSetting>> Settings = Current.Settings;
			for (const auto& Setting : Settings)
			{
				if (!Setting->Hidden && SettingCategory(*Setting) == Category) RenderSetting(*Setting);
			}

			ImGui::Separator();
			if (!ImGui::Button("Reset to default")) return;

			for (const auto& Setting : Settings)
			{
				if (Setting->Hidden || SettingCategory(*Setting) != Category || Setting->IsDefault()) continue;
				Setting->Reset();
				NotifySettingChanged(*Setting);
			}
		};
		auto RenderTab = [&](size_t TabIdx)
		{
			CallFunction(Current, Current.SettingsTabs[TabIdx].Function, CallbackType::RenderSettings);
		};
		auto RenderCallback = [&]
		{
			RunCallback(ScriptIdx, CallbackType::RenderSettings);
		};

		if (PageCount == 1)
		{
			if (!Categories.empty()) RenderCategory(Categories.front());
			else if (!Current.SettingsTabs.empty()) RenderTab(0);
			else RenderCallback();
			return;
		}

		if (!ImGui::BeginTabBar("##SettingsTabs")) return;

		for (const std::string& Category : Categories)
		{
			if (!ImGui::BeginTabItem(Category.c_str())) continue;
			RenderCategory(Category);
			ImGui::EndTabItem();
		}

		for (size_t TabIdx = 0; TabIdx < Current.SettingsTabs.size(); TabIdx++)
		{
			const SettingsTab& Tab = Current.SettingsTabs[TabIdx];

			std::string Label = Tab.Name;
			int IconIdx = Tab.Icon.empty() ? -1 : Engine->GetGlobalPropertyIndexByName(("Icons::" + Tab.Icon).c_str());
			int IconTypeId = 0;
			void* IconAddress = nullptr;
			if (IconIdx >= 0 && Engine->GetGlobalPropertyByIndex((asUINT)IconIdx, nullptr, nullptr, &IconTypeId, nullptr, nullptr, &IconAddress) >= 0
				&& IconAddress && IconTypeId == Engine->GetTypeIdByDecl("string"))
			{
				Label = *(const std::string*)IconAddress + " " + Label;
			}
			Label += "###Tab" + std::to_string(TabIdx);

			if (!ImGui::BeginTabItem(Label.c_str())) continue;
			RenderTab(TabIdx);
			ImGui::EndTabItem();
		}

		if (Callback && ImGui::BeginTabItem("Script###Callback"))
		{
			RenderCallback();
			ImGui::EndTabItem();
		}

		ImGui::EndTabBar();
	}

	Script* ScriptManager::GetScriptFromCtx(asIScriptContext* Ctx)
	{
		for (auto& Script : AllScripts())
		{
			size_t Idx = 0;
			for ([[maybe_unused]] auto& _ : CallbackTypeSignatures)
			{
				if (Script.Ctxs[Idx] == Ctx)
				{
					return &Script;
				}
				Idx++;
			}
		}
		return nullptr;
	}

	void ScriptManager::Preprocess(std::u8string& Src, const std::vector<std::string>& Defines)
	{
		ccpp::processor Preprocessor;

		for (const std::string& Define : Defines) Preprocessor.add_define(Define.c_str());

		{
			Preprocessor.add_define("TWINKIEX");
			Preprocessor.add_define(GetGameName());
#ifdef X64
			Preprocessor.add_define("TMNEXT");
#endif
#ifdef _DEBUG
			Preprocessor.add_define("DEVELOPER");
#endif
#ifdef X86
			Preprocessor.add_define("MANIA32");
#else
			Preprocessor.add_define("MANIA64");
#endif
			// TODO: Maybe add a signature toggle?
			Preprocessor.add_define("SIG_DEVELOPER");

			auto NtDll = LoadLibrary(L"ntdll.dll");
			if (NtDll && GetProcAddress(NtDll, "wine_get_version"))
				Preprocessor.add_define("WINDOWS_WINE");

			Preprocessor.add_define("WINDOWS");
		}

		// ...ugh
		char* Buffer = new char[Src.size() + 1];
		strcpy_s(Buffer, Src.size() + 1, (const char*)Src.c_str());

		Preprocessor.process(Buffer, Src.size());
		Src = (char8_t*)Buffer;

		delete[] Buffer;
	}

	static std::u8string ReadWholeFile(const std::filesystem::path& Path)
	{
		std::ifstream Stream(Path, std::ios::binary);
		std::string Contents((std::istreambuf_iterator<char>(Stream)), std::istreambuf_iterator<char>());
		return std::u8string((const char8_t*)Contents.data(), Contents.size());
	}

	void ScriptManager::LoadSources(Script& Script)
	{
		Script.SourceCodes.clear();
		Script.SourceNames.clear();
		Script.ExportCodes.clear();
		Script.ExportNames.clear();
		Script.Manifest = {};
		Script.LoadError.clear();

		std::vector<std::pair<std::u8string, std::u8string>> Files;
		std::optional<std::string> ManifestSource;

		if (std::filesystem::is_directory(Script.ScriptPath))
		{
			try
			{
				for (auto& Entry : std::filesystem::recursive_directory_iterator(Script.ScriptPath, std::filesystem::directory_options::skip_permission_denied))
				{
					if (!Entry.is_regular_file()) continue;

					std::u8string Relative = std::filesystem::relative(Entry.path(), Script.ScriptPath).generic_u8string();
					if (Relative == u8"info.toml")
					{
						std::u8string Contents = ReadWholeFile(Entry.path());
						ManifestSource = std::string((const char*)Contents.data(), Contents.size());
					}
					else if (Entry.path().extension() == ".as")
					{
						Files.emplace_back(Relative, ReadWholeFile(Entry.path()));
					}
				}
			}
			catch (const std::filesystem::filesystem_error& Error)
			{
				LoggertAngelscript.error(FromStr(std::format("Couldn't read the folder of {}: {}", (const char*)Script.Id.c_str(), Error.what())));
			}
		}
		else
		{
			ZipArchive Archive(Script.ScriptPath);
			for (auto& File : Archive)
			{
				std::u8string Name = File.Filename;
				std::replace(Name.begin(), Name.end(), u8'\\', u8'/');

				if (Name == u8"info.toml") ManifestSource = std::string((const char*)File.Data.data(), File.Data.size());
				else if (std::filesystem::path(Name).extension() == ".as") Files.emplace_back(Name, std::u8string(File.Data.begin(), File.Data.end()));
			}
		}

		// Sorted so the build doesn't depend on the order the file system or archive lists files in
		std::sort(Files.begin(), Files.end());

		if (ManifestSource)
		{
			std::string Error;
			if (!ParsePluginManifest(*ManifestSource, Script.Manifest, Error))
			{
				Script.LoadError = "invalid info.toml: " + Error;
				LoggertAngelscript.error(FromStr(std::format("[{}] Not loaded: {}", (const char*)Script.Id.c_str(), Script.LoadError)));
			}
		}

		auto IsListed = [](const std::vector<std::string>& List, const std::u8string& Name)
		{
			return std::any_of(List.begin(), List.end(), [&Name](const std::string& Entry) { return NormalizeScriptPath(Entry) == Name; });
		};

		for (auto& [Name, Code] : Files)
		{
			bool Exported = IsListed(Script.Manifest.Exports, Name);
			if (Exported or IsListed(Script.Manifest.SharedExports, Name))
			{
				Script.ExportNames.push_back(Name);
				Script.ExportCodes.push_back(Code);
			}
			if (Exported) continue;

			Script.SourceNames.push_back(Name);
			Script.SourceCodes.push_back(Code);
		}

		for (const std::string& Import : Script.Manifest.Imports)
		{
			std::u8string Normal = NormalizeScriptPath(Import);
			std::filesystem::path Path = Folders::Ensure(ImportsPath) / std::filesystem::path(Normal);
			if (!std::filesystem::is_regular_file(Path))
			{
				LoggertAngelscript.error(FromStr(std::format("[{}] Import {} wasn't found in {}", (const char*)Script.Id.c_str(), Import, (const char*)ImportsPath.u8string().c_str())));
				continue;
			}

			Script.SourceNames.push_back(u8"Imports/" + Normal);
			Script.SourceCodes.push_back(ReadWholeFile(Path));
		}

		if (!Script.Manifest.Module.empty()) Script.Name = ToU8(Script.Manifest.Module);
		else if (Script.Name.empty()) Script.Name = Script.Id;

		Script.DisplayName = Script.Manifest.Name.empty() ? Script.Id : ToU8(Script.Manifest.Name);
		if (!Script.LoadError.empty()) Script.Enabled = false;
	}

	void ScriptManager::AddFromFile(const std::filesystem::path& FilePath, const std::u8string& ScriptName, bool FromApplicationFolder)
	{
		auto NewScript = std::make_unique<Script>();
		NewScript->ScriptPath = FilePath;
		NewScript->FromApplicationFolder = FromApplicationFolder;
		NewScript->Name = ScriptName;
		NewScript->Id = std::filesystem::is_directory(FilePath) ? FilePath.filename().u8string() : FilePath.stem().u8string();

		LoadSources(*NewScript);

		Scripts.push_back(std::move(NewScript));
	}

	bool ScriptManager::CheckLoadedPlugin(Script& Target)
	{
		for (auto& Other : AllScripts())
		{
			if (&Other == &Target or !Other.LoadError.empty()) continue;

			bool Blocked = std::any_of(Other.Manifest.Blocks.begin(), Other.Manifest.Blocks.end(), [&Target](const std::string& Identifier) { return IsSameIdentifier(Target.Id, Identifier); });
			if (Other.Id == Target.Id) FailPlugin(Target, std::format("another plugin already uses the identifier {}", (const char*)Target.Id.c_str()));
			else if (Other.Name == Target.Name) FailPlugin(Target, std::format("another plugin already uses the module name {}", (const char*)Target.Name.c_str()));
			else if (Blocked and !AllowScriptConflicts) FailPlugin(Target, std::format("blocked by {}", (const char*)Other.Id.c_str()));
		}

		if (!SupportsGame(Target)) FailPlugin(Target, std::format("{} isn't in its supported games", GetGameName()));
		std::string SignatureError = SignatureModeError(Target);
		if (!SignatureError.empty()) FailPlugin(Target, SignatureError);

		for (const std::string& Identifier : Target.Manifest.Dependencies)
		{
			Script* Dependency = FindScript(Identifier);
			if (Dependency and Dependency->LoadError.empty()) continue;
			FailPlugin(Target, Dependency ? std::format("its dependency {} isn't loaded", Identifier) : std::format("its dependency {} is missing", Identifier));
		}

		return Target.LoadError.empty();
	}

	Script* ScriptManager::LoadPlugin(const std::filesystem::path& FilePath, bool FromApplicationFolder, std::string_view Reason)
	{
		std::error_code Error;
		bool IsFolder = std::filesystem::is_directory(FilePath, Error);
		if (not IsFolder and (not std::filesystem::is_regular_file(FilePath, Error) or FilePath.extension() != ".op")) return nullptr;

		Script* Target = nullptr;
		for (auto& Existing : AllScripts())
		{
			if (std::filesystem::equivalent(Existing.ScriptPath, FilePath, Error)) Target = &Existing;
		}
		if (Target and Target->LoadError.empty()) return Target;

		if (Target)
		{
			Target->FromApplicationFolder = FromApplicationFolder;
			LoadSources(*Target);
		}
		else
		{
			AddFromFile(FilePath, u8"", FromApplicationFolder);
			Target = Scripts.back().get();
		}

		bool Built = CheckLoadedPlugin(*Target) and BuildScript(*Target);
		if (Built) BindImports();
		LoadScriptSettings(*Target);
		RegisterPluginState(*Target);
		if (Built) Target->Enabled = true;

		LoggertAngelscript.print(LogFormat("[{}] {} {}", (const char*)Target->Id.c_str(), Built ? "Loaded" : "Couldn't be loaded", Reason));
		return Built ? Target : nullptr;
	}

	void ScriptManager::ReloadScript(Script& Script)
	{
		LoadSources(Script);
	}

	void ScriptManager::MarkUnstable(Script& Target)
	{
		if (Target.Unstable) return;
		Target.Unstable = true;
		LoggertAngelscript.error(LogFormat("[{}] Plugin has become unstable, so it has been stopped! Check the log for details.", (const char*)Target.Id.c_str()));
	}

	void ScriptManager::RebuildScript(Script& Script)
	{
		SaveScriptSettings(Script);
		Script.Unstable = false;

		ReloadScript(Script);
		BuildScript(Script);
		BindImports();
		LoadScriptSettings(Script);
	}

	void ScriptManager::ProcessPendingPluginChanges()
	{
		std::vector<std::u8string> Reloads = std::move(PendingReloads);
		std::vector<std::u8string> Unloads = std::move(PendingUnloads);
		PendingReloads.clear();
		PendingUnloads.clear();

		for (const std::u8string& Id : Reloads)
		{
			if (Script* Target = FindScript(std::string_view((const char*)Id.c_str(), Id.size()))) RebuildScript(*Target);
		}

		for (const std::u8string& Id : Unloads)
		{
			Script* Target = FindScript(std::string_view((const char*)Id.c_str(), Id.size()));
			if (not Target or Target->Manifest.Essential) continue;
			UnloadScript(*Target);
			LoggertAngelscript.print(LogFormat("[{}] Unloaded by a plugin", (const char*)Id.c_str()));
		}
	}

	void ScriptManager::UnloadScript(Script& Target)
	{
		SaveScriptSettings(Target);
		Veridian::Unregister("PluginsEnabled", std::string((const char*)Target.Id.c_str()));

		size_t ScriptIdx = IndexOf(&Target);
		if (ScriptIdx < Scripts.size() and Target.Enabled)
		{
			RunCallback(ScriptIdx, CallbackType::OnDisabled);
			RunCallback(ScriptIdx, CallbackType::OnDestroyed);
		}
		Target.Enabled = false;

		StopCoroutines(Target);
		Exports::Dev::RemoveProcIntercepts((const char*)Target.Name.c_str());
		UnloadScriptSettings(Target);
		Target.Settings.clear();
		Target.SettingsTabs.clear();

		for (size_t Idx = 0; Idx < std::size(CallbackTypeSignatures); Idx++)
		{
			asIScriptContext*& Ctx = Target.Ctxs[Idx];
			if (not Ctx) continue;
			Ctx->Release();
			Ctx = nullptr;
		}

		if (Engine->GetModule((const char*)Target.Name.c_str())) Engine->DiscardModule((const char*)Target.Name.c_str());
		Target.LoadError = "Unloaded by a plugin";
	}

	std::string ScriptManager::SignatureModeError(const Script& Target) const
	{
		std::error_code Error;
		if (SignatureMode == 0 and !Target.FromApplicationFolder) return "only plugins shipped with TwinkieX load in the Official signature mode";
		if (SignatureMode == 1 and std::filesystem::is_directory(Target.ScriptPath, Error)) return "plugin folders only load in the Developer signature mode";
		return {};
	}

	void ScriptManager::StopEngine()
	{
		for (size_t Idx = Scripts.size(); Idx-- > 0;)
		{
			Script& Target = *Scripts[Idx];
			if (!Target.LoadError.empty()) continue;
			UnloadScript(Target);
			Target.LoadError = "The script engine is stopped";
		}

		if (Veridian::VastVeridian) Veridian::VastVeridian->Save();
		EngineStopped = true;
		LoggertAngelscript.print(u8"The script engine is stopped");
	}

	void ScriptManager::ClearScripts()
	{
		UnregisterPluginStates();
		for (auto& Target : AllScripts()) UnloadScriptSettings(Target);
		Scripts.clear();
		ActiveScriptIdx = -1;
		PendingReloads.clear();
		PendingUnloads.clear();
		Engine->GarbageCollect();
		EngineStopped = false;
	}
}