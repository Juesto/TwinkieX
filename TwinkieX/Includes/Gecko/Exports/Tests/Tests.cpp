#include "pch.h"
#include "Tests.h"
#include <Twinkie/Twinkie.h>
#include <angelscript/sdk/add_on/scripthandle/scripthandle.h>
#include <Gecko/Exports/Math/Math.h>
#include <imgui/imgui.h>
#include <chrono>
#include <cmath>

namespace Gecko::Exports::Tests
{
	struct Assertion
	{
		bool Passed = false;
		bool Final = false;
		std::string Message;
		std::string Expected;
		std::string Actual;
		std::string Section;
		int Line = 0;
	};

	struct TestRun
	{
		std::string Name;
		double Ms = 0;
		std::vector<Assertion> Assertions;

		bool Passed() const
		{
			return std::all_of(Assertions.begin(), Assertions.end(), [](const Assertion& Entry) { return Entry.Passed; });
		}
	};

	struct PluginRun
	{
		std::u8string Id;
		std::string Name;
		std::vector<TestRun> Tests;
	};

	struct Context
	{
		TestRun* Run = nullptr;
	};

	static std::vector<PluginRun> s_Runs;
	static bool s_ResultsOpen = false;

	static void LogError(const std::string& Text)
	{
		LoggertAngelscript.error((const char8_t*)Text.c_str());
	}

	static void LogInfo(const std::string& Text)
	{
		LoggertAngelscript.print((const char8_t*)Text.c_str());
	}

	static void Record(Context* Self, bool Passed, const std::string& Message, const std::string& Expected, const std::string& Actual)
	{
		Assertion Entry{ Passed, false, Message, Expected, Actual };
		std::string FunctionName;
		if (asIScriptContext* Ctx = asGetActiveContext())
		{
			const char* Section = nullptr;
			Entry.Line = Ctx->GetLineNumber(0, nullptr, &Section);
			if (Section) Entry.Section = Section;
			if (asIScriptFunction* Function = Ctx->GetFunction(0)) FunctionName = Function->GetName();
		}
		if (Self and Self->Run) Self->Run->Assertions.push_back(Entry);
		if (Passed) return;

		if (Message.empty()) LogError(std::format("Test failed in [{}]: {} - {} ({} line {})", FunctionName, Expected, Actual, Entry.Section, Entry.Line));
		else LogError(std::format("Test failed in [{}]: {} - {} - {} ({} line {})", FunctionName, Message, Expected, Actual, Entry.Section, Entry.Line));
	}

	template<typename T>
	static std::string Show(T Value)
	{
		if constexpr (std::is_floating_point_v<T>) return std::format("{:f}", (double)Value);
		else if constexpr (std::is_same_v<T, int8_t>) return std::to_string((int)Value);
		else if constexpr (std::is_same_v<T, uint8_t>) return std::to_string((unsigned)Value);
		else return std::to_string(Value);
	}

	static std::string Quote(const std::string& Value)
	{
		return "\"" + Value + "\"";
	}

	template<typename V>
	static constexpr int Components()
	{
		if constexpr (std::is_same_v<V, Math::vec2>) return 2;
		else if constexpr (std::is_same_v<V, Math::vec3>) return 3;
		else return 4;
	}

	template<typename V>
	static std::string ShowVec(const V& Value)
	{
		const float* Parts = &Value.x;
		std::string Out = "<";
		for (int Idx = 0; Idx < Components<V>(); Idx++)
		{
			if (Idx) Out += ", ";
			Out += std::format("{:f}", Parts[Idx]);
		}
		return Out + ">";
	}

	template<typename V>
	static bool VecEqual(const V& Actual, const V& Expected, bool Approx)
	{
		const float* A = &Actual.x;
		const float* B = &Expected.x;
		for (int Idx = 0; Idx < Components<V>(); Idx++)
		{
			if (Approx ? std::abs(A[Idx] - B[Idx]) > 0.001f : A[Idx] != B[Idx]) return false;
		}
		return true;
	}

	template<typename V>
	static void AssertSameVec(const V& Actual, const V& Expected, const std::string& Message, Context* Self)
	{
		Record(Self, VecEqual(Actual, Expected, false), Message, "should be " + ShowVec(Expected), "is " + ShowVec(Actual));
	}

	template<typename V>
	static void AssertNotSameVec(const V& Actual, const V& NotExpected, const std::string& Message, Context* Self)
	{
		Record(Self, not VecEqual(Actual, NotExpected, false), Message, "should not be " + ShowVec(NotExpected), "is " + ShowVec(Actual));
	}

	template<typename V>
	static void AssertSameApproxVec(const V& Actual, const V& Expected, const std::string& Message, Context* Self)
	{
		Record(Self, VecEqual(Actual, Expected, true), Message, "should be ~" + ShowVec(Expected), "is " + ShowVec(Actual));
	}

	template<typename V>
	static void AssertNotSameApproxVec(const V& Actual, const V& NotExpected, const std::string& Message, Context* Self)
	{
		Record(Self, not VecEqual(Actual, NotExpected, true), Message, "should not be ~" + ShowVec(NotExpected), "is " + ShowVec(Actual));
	}

	template<typename V>
	static void RegisterVec(asIScriptEngine* Engine, const char* Type)
	{
		Engine->RegisterObjectMethod("Context", std::format("void AssertSame(const {0}&in actual, const {0}&in expected, const string&in message = \"\")", Type).c_str(), asFUNCTION(AssertSameVec<V>), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", std::format("void AssertNotSame(const {0}&in actual, const {0}&in notExpected, const string&in message = \"\")", Type).c_str(), asFUNCTION(AssertNotSameVec<V>), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", std::format("void AssertSameApprox(const {0}&in actual, const {0}&in expected, const string&in message = \"\")", Type).c_str(), asFUNCTION(AssertSameApproxVec<V>), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", std::format("void AssertNotSameApprox(const {0}&in actual, const {0}&in notExpected, const string&in message = \"\")", Type).c_str(), asFUNCTION(AssertNotSameApproxVec<V>), asCALL_CDECL_OBJLAST);
	}

	static void AssertEmpty(const std::string& Actual, const std::string& Message, Context* Self)
	{
		Record(Self, Actual.empty(), Message, "should be empty", "is " + Quote(Actual));
	}

	static void AssertNotEmpty(const std::string& Actual, const std::string& Message, Context* Self)
	{
		Record(Self, not Actual.empty(), Message, "should not be empty", "is empty");
	}

	static void AssertStartsWith(const std::string& Actual, const std::string& Expected, const std::string& Message, Context* Self)
	{
		Record(Self, Actual.starts_with(Expected), Message, "should start with " + Quote(Expected), "is " + Quote(Actual));
	}

	static void AssertNotStartsWith(const std::string& Actual, const std::string& NotExpected, const std::string& Message, Context* Self)
	{
		Record(Self, not Actual.starts_with(NotExpected), Message, "should not start with " + Quote(NotExpected), "is " + Quote(Actual));
	}

	static void AssertContains(const std::string& Actual, const std::string& Expected, const std::string& Message, Context* Self)
	{
		Record(Self, Actual.find(Expected) != std::string::npos, Message, "should contain " + Quote(Expected), "is " + Quote(Actual));
	}

	static void AssertNotContains(const std::string& Actual, const std::string& NotExpected, const std::string& Message, Context* Self)
	{
		Record(Self, Actual.find(NotExpected) == std::string::npos, Message, "should not contain " + Quote(NotExpected), "is " + Quote(Actual));
	}

	static void AssertEndsWith(const std::string& Actual, const std::string& Expected, const std::string& Message, Context* Self)
	{
		Record(Self, Actual.ends_with(Expected), Message, "should end with " + Quote(Expected), "is " + Quote(Actual));
	}

	static void AssertNotEndsWith(const std::string& Actual, const std::string& NotExpected, const std::string& Message, Context* Self)
	{
		Record(Self, not Actual.ends_with(NotExpected), Message, "should not end with " + Quote(NotExpected), "is " + Quote(Actual));
	}

	static void RunCurrentPluginTests()
	{
		if (not TheScriptManager) return;
		Script* Target = TheScriptManager->GetActiveScript();
		if (Target) RunTests(*Target);
	}

	static void AssertTrue(bool Condition, const std::string& Message, Context* Self)
	{
		Record(Self, Condition, Message, "should be true", Condition ? "is true" : "is false");
	}

	static void AssertFalse(bool Condition, const std::string& Message, Context* Self)
	{
		Record(Self, !Condition, Message, "should be false", Condition ? "is true" : "is false");
	}

	static void Fail(const std::string& Message, Context* Self)
	{
		Record(Self, false, Message, "should not fail", "failed");
	}

	static void AssertNullCheck(asIScriptGeneric* Gen, bool WantNull)
	{
		auto Handle = (CScriptHandle*)Gen->GetArgObject(0);
		bool IsNull = !Handle or !Handle->GetRef();
		Record((Context*)Gen->GetObject(), IsNull == WantNull, *(const std::string*)Gen->GetArgObject(1), WantNull ? "should be null" : "should be not null", IsNull ? "is null" : "is not null");
	}

	static void AssertNull(asIScriptGeneric* Gen) { AssertNullCheck(Gen, true); }
	static void AssertNotNull(asIScriptGeneric* Gen) { AssertNullCheck(Gen, false); }

	static void AssertHandleCheck(asIScriptGeneric* Gen, bool WantSame)
	{
		auto Actual = (CScriptHandle*)Gen->GetArgObject(0);
		auto Expected = (CScriptHandle*)Gen->GetArgObject(1);
		void* ActualRef = Actual ? Actual->GetRef() : nullptr;
		void* ExpectedRef = Expected ? Expected->GetRef() : nullptr;
		bool Same = ActualRef == ExpectedRef;
		Record((Context*)Gen->GetObject(), Same == WantSame, *(const std::string*)Gen->GetArgObject(2), WantSame ? "should be the same handle" : "should not be the same handle", Same ? "is the same handle" : "is a different handle");
	}

	static void AssertSameHandle(asIScriptGeneric* Gen) { AssertHandleCheck(Gen, true); }
	static void AssertNotSameHandle(asIScriptGeneric* Gen) { AssertHandleCheck(Gen, false); }

	template<typename T>
	static void AssertSame(T Actual, T Expected, const std::string& Message, Context* Self)
	{
		Record(Self, Actual == Expected, Message, "should be " + Show(Expected), "is " + Show(Actual));
	}

	template<typename T>
	static void AssertNotSame(T Actual, T NotExpected, const std::string& Message, Context* Self)
	{
		Record(Self, Actual != NotExpected, Message, "should not be " + Show(NotExpected), "is " + Show(Actual));
	}

	template<typename T>
	static bool Near(T Actual, T Expected)
	{
		return std::abs(Actual - Expected) <= (T)0.001;
	}

	template<typename T>
	static void AssertSameApprox(T Actual, T Expected, const std::string& Message, Context* Self)
	{
		Record(Self, Near(Actual, Expected), Message, "should be ~" + Show(Expected), "is " + Show(Actual));
	}

	template<typename T>
	static void AssertNotSameApprox(T Actual, T NotExpected, const std::string& Message, Context* Self)
	{
		Record(Self, !Near(Actual, NotExpected), Message, "should not be ~" + Show(NotExpected), "is " + Show(Actual));
	}

	static void AssertSameString(const std::string& Actual, const std::string& Expected, const std::string& Message, Context* Self)
	{
		Record(Self, Actual == Expected, Message, "should be " + Quote(Expected), "is " + Quote(Actual));
	}

	static void AssertNotSameString(const std::string& Actual, const std::string& NotExpected, const std::string& Message, Context* Self)
	{
		Record(Self, Actual != NotExpected, Message, "should not be " + Quote(NotExpected), "is " + Quote(Actual));
	}

	template<typename T>
	static void RegisterSame(asIScriptEngine* Engine, const char* Type)
	{
		Engine->RegisterObjectMethod("Context", std::format("void AssertSame({0} actual, {0} expected, const string&in message = \"\")", Type).c_str(), asFUNCTION(AssertSame<T>), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", std::format("void AssertNotSame({0} actual, {0} notExpected, const string&in message = \"\")", Type).c_str(), asFUNCTION(AssertNotSame<T>), asCALL_CDECL_OBJLAST);
	}

	template<typename T>
	static void RegisterApprox(asIScriptEngine* Engine, const char* Type)
	{
		Engine->RegisterObjectMethod("Context", std::format("void AssertSameApprox({0} actual, {0} expected, const string&in message = \"\")", Type).c_str(), asFUNCTION(AssertSameApprox<T>), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", std::format("void AssertNotSameApprox({0} actual, {0} notExpected, const string&in message = \"\")", Type).c_str(), asFUNCTION(AssertNotSameApprox<T>), asCALL_CDECL_OBJLAST);
	}

	void Registrar(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("Tests");
		Engine->RegisterObjectType("Context", 0, asOBJ_REF | asOBJ_NOCOUNT);

		/*
		!CompatMeta
		for     Tests
		with    void Fail(const string&in message = "")
		with    void AssertTrue(bool condition, const string&in message = "")
		with    void AssertFalse(bool condition, const string&in message = "")
		with    void AssertNull(ref&in actual, const string&in message = "")
		with    void AssertNotNull(ref&in actual, const string&in message = "")
		with    void AssertSame(ref&in actual, ref&in expected, const string&in message = "")
		with    void AssertNotSame(ref&in actual, ref&in notExpected, const string&in message = "")
		with    void AssertSame(const vec2&in actual, const vec2&in expected, const string&in message = "")
		with    void AssertSame(const vec3&in actual, const vec3&in expected, const string&in message = "")
		with    void AssertSame(const vec4&in actual, const vec4&in expected, const string&in message = "")
		with    void AssertSameApprox(const vec2&in actual, const vec2&in expected, const string&in message = "")
		with    void AssertSameApprox(const vec3&in actual, const vec3&in expected, const string&in message = "")
		with    void AssertSameApprox(const vec4&in actual, const vec4&in expected, const string&in message = "")
		with    void AssertNotSame(const vec2&in actual, const vec2&in notExpected, const string&in message = "")
		with    void AssertNotSame(const vec3&in actual, const vec3&in notExpected, const string&in message = "")
		with    void AssertNotSame(const vec4&in actual, const vec4&in notExpected, const string&in message = "")
		with    void AssertNotSameApprox(const vec2&in actual, const vec2&in notExpected, const string&in message = "")
		with    void AssertNotSameApprox(const vec3&in actual, const vec3&in notExpected, const string&in message = "")
		with    void AssertNotSameApprox(const vec4&in actual, const vec4&in notExpected, const string&in message = "")
		with    void AssertEmpty(const string&in actual, const string&in message = "")
		with    void AssertNotEmpty(const string&in actual, const string&in message = "")
		with    void AssertStartsWith(const string&in actual, const string&in expected, const string&in message = "")
		with    void AssertNotStartsWith(const string&in actual, const string&in notExpected, const string&in message = "")
		with    void AssertContains(const string&in actual, const string&in expected, const string&in message = "")
		with    void AssertNotContains(const string&in actual, const string&in notExpected, const string&in message = "")
		with    void AssertEndsWith(const string&in actual, const string&in expected, const string&in message = "")
		with    void AssertNotEndsWith(const string&in actual, const string&in notExpected, const string&in message = "")
		with    void AssertSame(int8 actual, int8 expected, const string&in message = "")
		with    void AssertSame(int16 actual, int16 expected, const string&in message = "")
		with    void AssertSame(int actual, int expected, const string&in message = "")
		with    void AssertSame(int64 actual, int64 expected, const string&in message = "")
		with    void AssertSame(uint8 actual, uint8 expected, const string&in message = "")
		with    void AssertSame(uint16 actual, uint16 expected, const string&in message = "")
		with    void AssertSame(uint actual, uint expected, const string&in message = "")
		with    void AssertSame(uint64 actual, uint64 expected, const string&in message = "")
		with    void AssertSame(float actual, float expected, const string&in message = "")
		with    void AssertSameApprox(float actual, float expected, const string&in message = "")
		with    void AssertSame(double actual, double expected, const string&in message = "")
		with    void AssertSameApprox(double actual, double expected, const string&in message = "")
		with    void AssertSame(const string&in actual, const string&in expected, const string&in message = "")
		with    void AssertNotSame(int8 actual, int8 notExpected, const string&in message = "")
		with    void AssertNotSame(int16 actual, int16 notExpected, const string&in message = "")
		with    void AssertNotSame(int actual, int notExpected, const string&in message = "")
		with    void AssertNotSame(int64 actual, int64 notExpected, const string&in message = "")
		with    void AssertNotSame(uint8 actual, uint8 notExpected, const string&in message = "")
		with    void AssertNotSame(uint16 actual, uint16 notExpected, const string&in message = "")
		with    void AssertNotSame(uint actual, uint notExpected, const string&in message = "")
		with    void AssertNotSame(uint64 actual, uint64 notExpected, const string&in message = "")
		with    void AssertNotSame(float actual, float notExpected, const string&in message = "")
		with    void AssertNotSameApprox(float actual, float notExpected, const string&in message = "")
		with    void AssertNotSame(double actual, double notExpected, const string&in message = "")
		with    void AssertNotSameApprox(double actual, double notExpected, const string&in message = "")
		with    void AssertNotSame(const string&in actual, const string&in notExpected, const string&in message = "")
		being   method
		of      Context
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterObjectMethod("Context", "void AssertTrue(bool condition, const string&in message = \"\")", asFUNCTION(AssertTrue), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertFalse(bool condition, const string&in message = \"\")", asFUNCTION(AssertFalse), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void Fail(const string&in message = \"\")", asFUNCTION(Fail), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertNull(ref&in actual, const string&in message = \"\")", asFUNCTION(AssertNull), asCALL_GENERIC);
		Engine->RegisterObjectMethod("Context", "void AssertNotNull(ref&in actual, const string&in message = \"\")", asFUNCTION(AssertNotNull), asCALL_GENERIC);
		Engine->RegisterObjectMethod("Context", "void AssertSame(ref&in actual, ref&in expected, const string&in message = \"\")", asFUNCTION(AssertSameHandle), asCALL_GENERIC);
		Engine->RegisterObjectMethod("Context", "void AssertNotSame(ref&in actual, ref&in notExpected, const string&in message = \"\")", asFUNCTION(AssertNotSameHandle), asCALL_GENERIC);
		RegisterVec<Math::vec2>(Engine, "vec2");
		RegisterVec<Math::vec3>(Engine, "vec3");
		RegisterVec<Math::vec4>(Engine, "vec4");
		RegisterSame<int8_t>(Engine, "int8");
		RegisterSame<int16_t>(Engine, "int16");
		RegisterSame<int32_t>(Engine, "int");
		RegisterSame<int64_t>(Engine, "int64");
		RegisterSame<uint8_t>(Engine, "uint8");
		RegisterSame<uint16_t>(Engine, "uint16");
		RegisterSame<uint32_t>(Engine, "uint");
		RegisterSame<uint64_t>(Engine, "uint64");
		RegisterSame<float>(Engine, "float");
		RegisterApprox<float>(Engine, "float");
		RegisterSame<double>(Engine, "double");
		RegisterApprox<double>(Engine, "double");
		Engine->RegisterObjectMethod("Context", "void AssertSame(const string&in actual, const string&in expected, const string&in message = \"\")", asFUNCTION(AssertSameString), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertNotSame(const string&in actual, const string&in notExpected, const string&in message = \"\")", asFUNCTION(AssertNotSameString), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertEmpty(const string&in actual, const string&in message = \"\")", asFUNCTION(AssertEmpty), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertNotEmpty(const string&in actual, const string&in message = \"\")", asFUNCTION(AssertNotEmpty), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertStartsWith(const string&in actual, const string&in expected, const string&in message = \"\")", asFUNCTION(AssertStartsWith), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertNotStartsWith(const string&in actual, const string&in notExpected, const string&in message = \"\")", asFUNCTION(AssertNotStartsWith), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertContains(const string&in actual, const string&in expected, const string&in message = \"\")", asFUNCTION(AssertContains), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertNotContains(const string&in actual, const string&in notExpected, const string&in message = \"\")", asFUNCTION(AssertNotContains), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertEndsWith(const string&in actual, const string&in expected, const string&in message = \"\")", asFUNCTION(AssertEndsWith), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Context", "void AssertNotEndsWith(const string&in actual, const string&in notExpected, const string&in message = \"\")", asFUNCTION(AssertNotEndsWith), asCALL_CDECL_OBJLAST);

		/*
		!CompatMeta
		for     Tests
		with    void RunTests()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterGlobalFunction("void RunTests()", asFUNCTION(RunCurrentPluginTests), asCALL_CDECL);

		Engine->SetDefaultNamespace("");
	}

	bool AcceptTestFunction(asIScriptFunction* Function)
	{
		if (Function->GetReturnTypeId() != asTYPEID_VOID)
		{
			LogError("Return type for test function is not of type \"void\"");
			return false;
		}
		if (Function->GetParamCount() == 0)
		{
			LogError("Test function must have a context parameter");
			return false;
		}

		int TypeId = 0;
		Function->GetParam(0, &TypeId);
		if (Function->GetParamCount() != 1 or TypeId != Function->GetEngine()->GetTypeIdByDecl("Tests::Context@"))
		{
			LogError("Parameter type for test function is not of type \"Tests::Context@\"");
			return false;
		}
		return true;
	}

	static PluginRun& RunFor(Script& Target)
	{
		for (PluginRun& Run : s_Runs)
			if (Run.Id == Target.Id) return Run;
		PluginRun& Run = s_Runs.emplace_back();
		Run.Id = Target.Id;
		return Run;
	}

	void RunTests(Script& Target)
	{
		if (!TheScriptManager) return;

		PluginRun& Run = RunFor(Target);
		Run.Name = (const char*)Target.DisplayName.c_str();
		Run.Tests.clear();
		Run.Tests.reserve(Target.Tests.size());
		s_ResultsOpen = true;

		LogInfo(std::format("Running {} test(s) for \"{}\"", Target.Tests.size(), (const char*)Target.Name.c_str()));

		std::vector<asIScriptFunction*> Functions = Target.Tests;
		for (asIScriptFunction* Function : Functions)
		{
			TestRun& Test = Run.Tests.emplace_back();
			Test.Name = Function->GetName();
			Context Ctx{ &Test };

			auto Start = std::chrono::steady_clock::now();
			bool Finished = TheScriptManager->CallFunction(Target, Function, CallbackType::Main, [&Ctx](asIScriptContext* ScriptCtx) { ScriptCtx->SetArgObject(0, &Ctx); });
			Test.Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();

			Assertion Final{ Finished, true, "successful test execution" };
			Test.Assertions.push_back(Final);
			if (!Finished) LogError(std::format("Test failed in [{}]: {}", Test.Name, Final.Message));

			LogInfo(std::format("- [{}] {:.2f} ms", Test.Name, Test.Ms));
		}
	}

	void RunAllTests()
	{
		if (!TheScriptManager) return;
		for (Script& Target : TheScriptManager->AllScripts())
			if (!Target.Tests.empty()) RunTests(Target);
	}

	void RenderMenu()
	{
		using namespace ImGui;

		if (MenuItem("Run all plugin tests")) RunAllTests();
		if (BeginMenu("Plugin tests"))
		{
			bool Any = false;
			for (Script& Target : TheScriptManager->AllScripts())
			{
				if (Target.Tests.empty()) continue;
				Any = true;
				if (MenuItem(std::format("{} ({})", (const char*)Target.DisplayName.c_str(), Target.Tests.size()).c_str())) RunTests(Target);
			}
			if (!Any) TextDisabled("No plugins have tests");
			ImGui::EndMenu();
		}
		if (MenuItem("Test results", nullptr, s_ResultsOpen)) s_ResultsOpen = !s_ResultsOpen;
	}

	void RenderResults()
	{
		using namespace ImGui;
		if (!s_ResultsOpen) return;

		SetNextWindowSize(ImVec2(600, 400), ImGuiCond_FirstUseEver);
		if (Begin("Test Results###Test Results", &s_ResultsOpen))
		{
			if (s_Runs.empty()) TextDisabled("No tests have been run yet");
			for (const PluginRun& Run : s_Runs)
			{
				size_t Passed = (size_t)std::count_if(Run.Tests.begin(), Run.Tests.end(), [](const TestRun& Test) { return Test.Passed(); });
				ImVec4 PluginColor = Passed == Run.Tests.size() ? ImVec4(0.5f, 1.0f, 0.5f, 1.0f) : ImVec4(1.0f, 0.5f, 0.5f, 1.0f);
				PushStyleColor(ImGuiCol_Text, PluginColor);
				bool Open = TreeNodeEx((const char*)Run.Id.c_str(), ImGuiTreeNodeFlags_DefaultOpen, "%s (%zu/%zu)", Run.Name.c_str(), Passed, Run.Tests.size());
				PopStyleColor();
				if (!Open) continue;

				for (const TestRun& Test : Run.Tests)
				{
					TextColored(Test.Passed() ? ImVec4(0.5f, 1.0f, 0.5f, 1.0f) : ImVec4(1.0f, 0.5f, 0.5f, 1.0f), "%s %s", Test.Passed() ? "PASS" : "FAIL", Test.Name.c_str());
					SameLine();
					TextDisabled("%.2f ms", Test.Ms);

					Indent();
					for (const Assertion& Entry : Test.Assertions)
					{
						if (Entry.Passed) continue;
						if (Entry.Final) TextColored(ImVec4(1.0f, 0.5f, 0.5f, 1.0f), "%s", Entry.Message.c_str());
						else if (Entry.Message.empty()) TextColored(ImVec4(1.0f, 0.5f, 0.5f, 1.0f), "%s - %s (%s line %d)", Entry.Expected.c_str(), Entry.Actual.c_str(), Entry.Section.c_str(), Entry.Line);
						else TextColored(ImVec4(1.0f, 0.5f, 0.5f, 1.0f), "%s - %s - %s (%s line %d)", Entry.Message.c_str(), Entry.Expected.c_str(), Entry.Actual.c_str(), Entry.Section.c_str(), Entry.Line);
					}
					Unindent();
				}
				TreePop();
			}
		}
		End();
	}
}
