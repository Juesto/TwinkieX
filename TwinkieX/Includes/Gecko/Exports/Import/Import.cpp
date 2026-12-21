#include "pch.h"
#include "Import.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/ScriptFiles.h>
#include <Gecko/Exports/Global/MemoryBuffer/MemoryBuffer.h>
#include <ModuleApi/Import.h>
#include <ModuleApi/Coroutines.h>
#include <Modules/IModule.h>
#include <fstream>

namespace Gecko::Exports::Import
{
	static std::vector<GeckoExport> s_Exports;
#define IMPORT_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Import", Decl_, Fn_)
#define LIBRARY_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Import", "Library", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define FUNCTION_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Import", "Function", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)

	enum class CallConvention : int32_t
	{
		Cdecl,
		Stdcall
	};

	class Library;

	class Function
	{
	public:
		Library* Owner = nullptr;
		uintptr_t Address = 0;
		CallConvention Convention = CallConvention::Cdecl;
	};

	class Library
	{
		size_t RefCount = 1;

	public:
		HMODULE Module = nullptr;
		std::string Path;
		std::map<std::string, std::unique_ptr<Function>> Functions;

		Library(HMODULE Module_, std::string Path_) : Module(Module_), Path(std::move(Path_)) {}
		void AddRef() { RefCount++; }
		void Release();
	};

	static std::map<HMODULE, Library*> s_Libraries;

	class Ref
	{
		size_t RefCount = 1;

	public:
		void* Address = nullptr;
		int TypeId = 0;

		Ref(void* Address_, int TypeId_) : Address(Address_), TypeId(TypeId_) {}
		void AddRef() { RefCount++; }
		void Release() { if (!--RefCount) delete this; }
	};

	static int s_RefTypeId = 0;

	void Library::Release()
	{
		if (--RefCount) return;
		s_Libraries.erase(Module);
		FreeLibrary(Module);
		delete this;
	}

	static void Warn(const std::string& Message)
	{
		LoggertAngelscript.warn(std::u8string(Message.begin(), Message.end()));
	}

	static std::filesystem::path FromUtf8Path(const std::string& Path)
	{
		return std::filesystem::path(std::u8string((const char8_t*)Path.data(), Path.size()));
	}

	static std::string ToUtf8Path(const std::filesystem::path& Path)
	{
		std::u8string Text = Path.u8string();
		return std::string((const char*)Text.data(), Text.size());
	}

	static std::filesystem::path PluginLibraryPath(const std::filesystem::path& Relative)
	{
		Script* Plugin = Gecko::CallingScript();
		if (!Plugin) return {};

		std::error_code Error;
		if (std::filesystem::is_directory(Plugin->ScriptPath, Error))
		{
			std::filesystem::path Path = Plugin->ScriptPath / Relative;
			return std::filesystem::is_regular_file(Path, Error) ? Path : std::filesystem::path();
		}

		std::vector<uint8_t> Data;
		if (not Gecko::ReadScriptFile(Relative, Data) or Data.empty()) return {};

		wchar_t Temp[MAX_PATH] = {};
		if (!GetTempPathW(MAX_PATH, Temp)) return {};

		std::filesystem::path Path = std::filesystem::path(Temp) / L"TwinkieX" / L"Libraries" / std::filesystem::path(Plugin->Id) / Relative;
		bool Exists = std::filesystem::is_regular_file(Path, Error);
		if (Exists and std::filesystem::file_size(Path, Error) == Data.size()) return Path;

		std::filesystem::create_directories(Path.parent_path(), Error);
		std::ofstream File(Path, std::ios::binary | std::ios::trunc);
		if (File) File.write((const char*)Data.data(), (std::streamsize)Data.size());
		File.close();
		return std::filesystem::is_regular_file(Path, Error) ? Path : std::filesystem::path();
	}

	static Library* OpenLibrary(const std::string& PathText, const std::filesystem::path& Wanted, const std::filesystem::path& Found)
	{
		HMODULE Module = nullptr;
		if (!Found.empty()) Module = LoadLibraryExW(Found.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
		if (!Module and !Wanted.is_absolute()) Module = LoadLibraryW(Wanted.c_str());
		if (!Module)
		{
			Warn(std::format("Library \"{}\" couldn't be loaded (error {})", PathText, GetLastError()));
			return nullptr;
		}

		if (auto It = s_Libraries.find(Module); It != s_Libraries.end())
		{
			FreeLibrary(Module);
			It->second->AddRef();
			return It->second;
		}

		wchar_t Loaded[MAX_PATH] = {};
		GetModuleFileNameW(Module, Loaded, MAX_PATH);
		auto Lib = new Library(Module, ToUtf8Path(Loaded));
		s_Libraries[Module] = Lib;
		return Lib;
	}

	/*
	!CompatMeta
	for     Import
	with    CallConvention
	being   enum
	declare full
	since   v1.0.0
	!CompatMeta
	*/

	/*
	!CompatMeta
	for     Import
	with    Library@ GetLibrary(const string&in path)
	with    bool IsModuleLoaded(const string&in name)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Library* GetLibrary(const std::string& PathText)
	{
		std::filesystem::path Wanted = FromUtf8Path(PathText).lexically_normal();
		return OpenLibrary(PathText, Wanted, Wanted.is_absolute() ? Wanted : PluginLibraryPath(Wanted));
	}
	IMPORT_FN("Library@ GetLibrary(const string&in path)", GetLibrary);

	static bool IsModuleLoaded(const std::string& Name)
	{
		return GetModuleHandleW(FromUtf8Path(Name).c_str()) != nullptr;
	}
	IMPORT_FN("bool IsModuleLoaded(const string&in name)", IsModuleLoaded);

	/*
	!CompatMeta
	for     Import
	with    string GetPath() const
	with    Import::Function@ GetFunction(const string&in symbol)
	being   method
	of      Library
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string LibraryGetPath(const Library* Self)
	{
		return Self->Path;
	}
	LIBRARY_METHOD("string GetPath() const", LibraryGetPath);

	static Function* LibraryGetFunction(const std::string& Symbol, Library* Self)
	{
		if (auto It = Self->Functions.find(Symbol); It != Self->Functions.end()) return It->second.get();

		FARPROC Proc = GetProcAddress(Self->Module, Symbol.c_str());
		if (!Proc) return nullptr;

		auto Fn = std::make_unique<Function>();
		Fn->Owner = Self;
		Fn->Address = reinterpret_cast<uintptr_t>(Proc);
		return (Self->Functions[Symbol] = std::move(Fn)).get();
	}
	LIBRARY_METHOD("Function@ GetFunction(const string&in symbol)", LibraryGetFunction);

	/*
	!CompatMeta
	for     Import
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      Library
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Import", "Library", asBEHAVE_ADDREF, "void f()", asMETHOD(Library, AddRef), asCALL_THISCALL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Import", "Library", asBEHAVE_RELEASE, "void f()", asMETHOD(Library, Release), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Import
	with    Import::Library@ GetLibrary()
	with    void SetConvention(Import::CallConvention convention)
	being   method
	of      Function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Library* FunctionGetLibrary(Function* Self)
	{
		Self->Owner->AddRef();
		return Self->Owner;
	}
	FUNCTION_METHOD("Library@ GetLibrary()", FunctionGetLibrary);

	static void FunctionSetConvention(CallConvention Convention, Function* Self)
	{
		Self->Convention = Convention;
	}
	FUNCTION_METHOD("void SetConvention(CallConvention convention)", FunctionSetConvention);

	/*
	!CompatMeta
	for     Import
	with    Import::Ref@ Ref(const string&in name)
	with    Import::Ref@ Ref(?&in obj, const string&in name)
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      Ref
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Ref* RefFactory(const std::string& Name)
	{
		asIScriptContext* Ctx = asGetActiveContext();
		if (!Ctx) return nullptr;

		int Count = Ctx->GetVarCount(0);
		for (int Idx = 0; Idx < Count; Idx++)
		{
			const char* VarName = nullptr;
			int TypeId = 0;
			if (Ctx->GetVar((asUINT)Idx, 0, &VarName, &TypeId) < 0 or !VarName or Name != VarName) continue;
			return new Ref(Ctx->GetAddressOfVar((asUINT)Idx, 0, false, false), TypeId);
		}
		return nullptr;
	}
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Import", "Ref", asBEHAVE_FACTORY, "Ref@ f(const string&in name)", asFUNCTION(RefFactory), asCALL_CDECL);

	static Ref* RefFactoryObject(void* Object, int TypeId, const std::string& Name)
	{
		if (!(TypeId & asTYPEID_SCRIPTOBJECT) or !Object) return nullptr;

		auto Instance = (TypeId & asTYPEID_OBJHANDLE) ? *(asIScriptObject**)Object : (asIScriptObject*)Object;
		if (!Instance) return nullptr;

		for (asUINT Idx = 0; Idx < Instance->GetPropertyCount(); Idx++)
		{
			const char* PropName = Instance->GetPropertyName(Idx);
			if (PropName and Name == PropName) return new Ref(Instance->GetAddressOfProperty(Idx), Instance->GetPropertyTypeId(Idx));
		}
		return nullptr;
	}
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Import", "Ref", asBEHAVE_FACTORY, "Ref@ f(?&in obj, const string&in name)", asFUNCTION(RefFactoryObject), asCALL_CDECL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Import", "Ref", asBEHAVE_ADDREF, "void f()", asMETHOD(Ref, AddRef), asCALL_THISCALL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Import", "Ref", asBEHAVE_RELEASE, "void f()", asMETHOD(Ref, Release), asCALL_THISCALL);

	struct CallArg
	{
		uint64_t Bits = 0;
		bool Wide = false;
	};

	template<typename T>
	static CallArg MakeArg(T Value)
	{
		CallArg Arg;
		memcpy(&Arg.Bits, &Value, sizeof(T));
		Arg.Wide = sizeof(T) == 8;
		return Arg;
	}

	static CallArg ToArg(asIScriptEngine* Engine, void* Ref, int TypeId)
	{
		switch (TypeId)
		{
		case asTYPEID_VOID: return MakeArg<uintptr_t>(0);
		case asTYPEID_BOOL: return MakeArg<uint32_t>(*(bool*)Ref ? 1u : 0u);
		case asTYPEID_INT8: return MakeArg<int32_t>(*(int8_t*)Ref);
		case asTYPEID_INT16: return MakeArg<int32_t>(*(int16_t*)Ref);
		case asTYPEID_INT32: return MakeArg<int32_t>(*(int32_t*)Ref);
		case asTYPEID_INT64: return MakeArg<int64_t>(*(int64_t*)Ref);
		case asTYPEID_UINT8: return MakeArg<uint32_t>(*(uint8_t*)Ref);
		case asTYPEID_UINT16: return MakeArg<uint32_t>(*(uint16_t*)Ref);
		case asTYPEID_UINT32: return MakeArg<uint32_t>(*(uint32_t*)Ref);
		case asTYPEID_UINT64: return MakeArg<uint64_t>(*(uint64_t*)Ref);
		case asTYPEID_FLOAT: return MakeArg<float>(*(float*)Ref);
		case asTYPEID_DOUBLE: return MakeArg<double>(*(double*)Ref);
		default: break;
		}

		if (!(TypeId & (asTYPEID_MASK_OBJECT | asTYPEID_OBJHANDLE))) return MakeArg<int32_t>(*(int32_t*)Ref);

		void* Object = (TypeId & asTYPEID_OBJHANDLE) ? *(void**)Ref : Ref;
		if ((TypeId & ~(asTYPEID_OBJHANDLE | asTYPEID_HANDLETOCONST)) == s_RefTypeId)
		{
			if (Object) return MakeArg<uintptr_t>((uintptr_t)((Import::Ref*)Object)->Address);
			if (auto Ctx = asGetActiveContext()) Ctx->SetException("Null pointer access");
			return MakeArg<uintptr_t>(0);
		}
		asITypeInfo* Type = Engine->GetTypeInfoById(TypeId);
		std::string_view Name = Type ? Type->GetName() : "";
		if (Object and Name == "string") Object = (void*)((std::string*)Object)->c_str();
		else if (Object and Name == "wstring") Object = (void*)((std::wstring*)Object)->c_str();
		else if (Object and Name == "MemoryBuffer") Object = (void*)((MemoryBuffer*)Object)->GetData();
		return MakeArg<uintptr_t>((uintptr_t)Object);
	}

	struct CallResult
	{
		uint64_t Bits = 0;
		double Real = 0;
	};

#ifdef X64
	using IntegerProc = uint64_t(*)(...);
	using RealProc = double(*)(...);

	static CallResult Invoke(const Function* Fn, const std::vector<CallArg>& Args, bool Floating)
	{
		double Values[9] = {};
		for (size_t Idx = 0; Idx < Args.size() and Idx < 9; Idx++) memcpy(&Values[Idx], &Args[Idx].Bits, sizeof(double));

		CallResult Result;
		if (Floating)
		{
			Result.Real = reinterpret_cast<RealProc>(Fn->Address)(Values[0], Values[1], Values[2], Values[3], Values[4], Values[5], Values[6], Values[7], Values[8]);
			memcpy(&Result.Bits, &Result.Real, sizeof(double));
		}
		else
		{
			Result.Bits = reinterpret_cast<IntegerProc>(Fn->Address)(Values[0], Values[1], Values[2], Values[3], Values[4], Values[5], Values[6], Values[7], Values[8]);
		}
		return Result;
	}
#else
	static CallResult Invoke(const Function* Fn, const std::vector<CallArg>& Args, bool Floating)
	{
		std::vector<uint32_t> Stack;
		for (const CallArg& Arg : Args)
		{
			Stack.push_back((uint32_t)Arg.Bits);
			if (Arg.Wide) Stack.push_back((uint32_t)(Arg.Bits >> 32));
		}
		Stack.push_back(0);

		const uint32_t* Data = Stack.data();
		uint32_t Count = (uint32_t)Stack.size() - 1;
		uintptr_t Address = Fn->Address;
		uint32_t ReturnLow = 0;
		uint32_t ReturnHigh = 0;
		double Real = 0;
		uint32_t PopReal = Floating ? 1u : 0u;

		__asm
		{
			mov ecx, Count
			mov edx, Data
			mov ebx, esp
		PushArgs:
			test ecx, ecx
			jz CallProc
			dec ecx
			push dword ptr [edx + ecx * 4]
			jmp PushArgs
		CallProc:
			mov eax, Address
			call eax
			mov esp, ebx
			mov ReturnLow, eax
			mov ReturnHigh, edx
			cmp PopReal, 0
			je Finished
			fstp Real
		Finished:
		}

		CallResult Result;
		Result.Bits = ((uint64_t)ReturnHigh << 32) | ReturnLow;
		Result.Real = Real;
		return Result;
	}
#endif

	enum class Returns
	{
		Void,
		Bool,
		Int8,
		Int16,
		Int32,
		Int64,
		UInt8,
		UInt16,
		UInt32,
		UInt64,
		Float,
		Double,
		Pointer,
		Nod,
		String,
		WString
	};

	template<Returns Kind>
	static void CallGeneric(asIScriptGeneric* Gen)
	{
		auto Self = (const Function*)Gen->GetObject();
		std::vector<CallArg> Args;
		for (asUINT Idx = 0; Idx < (asUINT)Gen->GetArgCount(); Idx++)
		{
			Args.push_back(ToArg(Gen->GetEngine(), Gen->GetArgAddress(Idx), Gen->GetArgTypeId(Idx)));
		}

		CallResult Result = Invoke(Self, Args, Kind == Returns::Float or Kind == Returns::Double);
		auto Pointer = (uintptr_t)Result.Bits;

		if constexpr (Kind == Returns::Bool) Gen->SetReturnByte((uint8_t)Result.Bits ? 1 : 0);
		else if constexpr (Kind == Returns::Int8 or Kind == Returns::UInt8) Gen->SetReturnByte((asBYTE)Result.Bits);
		else if constexpr (Kind == Returns::Int16 or Kind == Returns::UInt16) Gen->SetReturnWord((asWORD)Result.Bits);
		else if constexpr (Kind == Returns::Int32 or Kind == Returns::UInt32) Gen->SetReturnDWord((asDWORD)Result.Bits);
		else if constexpr (Kind == Returns::Int64 or Kind == Returns::UInt64) Gen->SetReturnQWord(Result.Bits);
		else if constexpr (Kind == Returns::Pointer) Gen->SetReturnQWord((uint64_t)Pointer);
		else if constexpr (Kind == Returns::Double) Gen->SetReturnDouble(Result.Real);
		else if constexpr (Kind == Returns::Float)
		{
#ifdef X64
			float Value = 0;
			memcpy(&Value, &Result.Bits, sizeof(float));
			Gen->SetReturnFloat(Value);
#else
			Gen->SetReturnFloat((float)Result.Real);
#endif
		}
		else if constexpr (Kind == Returns::Nod) Gen->SetReturnAddress((void*)Pointer);
		else if constexpr (Kind == Returns::String)
		{
			auto Text = (const char*)Pointer;
			new (Gen->GetAddressOfReturnLocation()) std::string(Text ? Text : "");
		}
		else if constexpr (Kind == Returns::WString)
		{
			auto Text = (const wchar_t*)Pointer;
			new (Gen->GetAddressOfReturnLocation()) std::wstring(Text ? Text : L"");
		}
	}

	struct CallKind
	{
		const char* Name;
		const char* Type;
		asGENFUNC_t Fn;
	};

	/*
	!CompatMeta
	for     Import
	with    void Call()
	with    void Call(const ?&in)
	with    void Call(const ?&in, const ?&in)
	with    void Call(const ?&in, const ?&in, const ?&in)
	with    void Call(const ?&in, const ?&in, const ?&in, const ?&in)
	with    void Call(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    void Call(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    void Call(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    void Call(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    void Call(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    bool CallBool()
	with    bool CallBool(const ?&in)
	with    bool CallBool(const ?&in, const ?&in)
	with    bool CallBool(const ?&in, const ?&in, const ?&in)
	with    bool CallBool(const ?&in, const ?&in, const ?&in, const ?&in)
	with    bool CallBool(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    bool CallBool(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    bool CallBool(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    bool CallBool(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    bool CallBool(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int8 CallInt8()
	with    int8 CallInt8(const ?&in)
	with    int8 CallInt8(const ?&in, const ?&in)
	with    int8 CallInt8(const ?&in, const ?&in, const ?&in)
	with    int8 CallInt8(const ?&in, const ?&in, const ?&in, const ?&in)
	with    int8 CallInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int8 CallInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int8 CallInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int8 CallInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int8 CallInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int16 CallInt16()
	with    int16 CallInt16(const ?&in)
	with    int16 CallInt16(const ?&in, const ?&in)
	with    int16 CallInt16(const ?&in, const ?&in, const ?&in)
	with    int16 CallInt16(const ?&in, const ?&in, const ?&in, const ?&in)
	with    int16 CallInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int16 CallInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int16 CallInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int16 CallInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int16 CallInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int CallInt32()
	with    int CallInt32(const ?&in)
	with    int CallInt32(const ?&in, const ?&in)
	with    int CallInt32(const ?&in, const ?&in, const ?&in)
	with    int CallInt32(const ?&in, const ?&in, const ?&in, const ?&in)
	with    int CallInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int CallInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int CallInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int CallInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int CallInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int64 CallInt64()
	with    int64 CallInt64(const ?&in)
	with    int64 CallInt64(const ?&in, const ?&in)
	with    int64 CallInt64(const ?&in, const ?&in, const ?&in)
	with    int64 CallInt64(const ?&in, const ?&in, const ?&in, const ?&in)
	with    int64 CallInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int64 CallInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int64 CallInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int64 CallInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    int64 CallInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint8 CallUInt8()
	with    uint8 CallUInt8(const ?&in)
	with    uint8 CallUInt8(const ?&in, const ?&in)
	with    uint8 CallUInt8(const ?&in, const ?&in, const ?&in)
	with    uint8 CallUInt8(const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint8 CallUInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint8 CallUInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint8 CallUInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint8 CallUInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint8 CallUInt8(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint16 CallUInt16()
	with    uint16 CallUInt16(const ?&in)
	with    uint16 CallUInt16(const ?&in, const ?&in)
	with    uint16 CallUInt16(const ?&in, const ?&in, const ?&in)
	with    uint16 CallUInt16(const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint16 CallUInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint16 CallUInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint16 CallUInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint16 CallUInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint16 CallUInt16(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint CallUInt32()
	with    uint CallUInt32(const ?&in)
	with    uint CallUInt32(const ?&in, const ?&in)
	with    uint CallUInt32(const ?&in, const ?&in, const ?&in)
	with    uint CallUInt32(const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint CallUInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint CallUInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint CallUInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint CallUInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint CallUInt32(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallUInt64()
	with    uint64 CallUInt64(const ?&in)
	with    uint64 CallUInt64(const ?&in, const ?&in)
	with    uint64 CallUInt64(const ?&in, const ?&in, const ?&in)
	with    uint64 CallUInt64(const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallUInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallUInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallUInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallUInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallUInt64(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    float CallFloat()
	with    float CallFloat(const ?&in)
	with    float CallFloat(const ?&in, const ?&in)
	with    float CallFloat(const ?&in, const ?&in, const ?&in)
	with    float CallFloat(const ?&in, const ?&in, const ?&in, const ?&in)
	with    float CallFloat(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    float CallFloat(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    float CallFloat(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    float CallFloat(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    float CallFloat(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    double CallDouble()
	with    double CallDouble(const ?&in)
	with    double CallDouble(const ?&in, const ?&in)
	with    double CallDouble(const ?&in, const ?&in, const ?&in)
	with    double CallDouble(const ?&in, const ?&in, const ?&in, const ?&in)
	with    double CallDouble(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    double CallDouble(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    double CallDouble(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    double CallDouble(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    double CallDouble(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallPointer()
	with    uint64 CallPointer(const ?&in)
	with    uint64 CallPointer(const ?&in, const ?&in)
	with    uint64 CallPointer(const ?&in, const ?&in, const ?&in)
	with    uint64 CallPointer(const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallPointer(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallPointer(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallPointer(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallPointer(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    uint64 CallPointer(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    CMwNod@ CallNod()
	with    CMwNod@ CallNod(const ?&in)
	with    CMwNod@ CallNod(const ?&in, const ?&in)
	with    CMwNod@ CallNod(const ?&in, const ?&in, const ?&in)
	with    CMwNod@ CallNod(const ?&in, const ?&in, const ?&in, const ?&in)
	with    CMwNod@ CallNod(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    CMwNod@ CallNod(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    CMwNod@ CallNod(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    CMwNod@ CallNod(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    CMwNod@ CallNod(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    string CallString()
	with    string CallString(const ?&in)
	with    string CallString(const ?&in, const ?&in)
	with    string CallString(const ?&in, const ?&in, const ?&in)
	with    string CallString(const ?&in, const ?&in, const ?&in, const ?&in)
	with    string CallString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    string CallString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    string CallString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    string CallString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    string CallString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    wstring CallWString()
	with    wstring CallWString(const ?&in)
	with    wstring CallWString(const ?&in, const ?&in)
	with    wstring CallWString(const ?&in, const ?&in, const ?&in)
	with    wstring CallWString(const ?&in, const ?&in, const ?&in, const ?&in)
	with    wstring CallWString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    wstring CallWString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    wstring CallWString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    wstring CallWString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	with    wstring CallWString(const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in, const ?&in)
	being   method
	of      Function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static const CallKind s_CallKinds[] =
	{
		{ "Call", "void", CallGeneric<Returns::Void> },
		{ "CallBool", "bool", CallGeneric<Returns::Bool> },
		{ "CallInt8", "int8", CallGeneric<Returns::Int8> },
		{ "CallInt16", "int16", CallGeneric<Returns::Int16> },
		{ "CallInt32", "int", CallGeneric<Returns::Int32> },
		{ "CallInt64", "int64", CallGeneric<Returns::Int64> },
		{ "CallUInt8", "uint8", CallGeneric<Returns::UInt8> },
		{ "CallUInt16", "uint16", CallGeneric<Returns::UInt16> },
		{ "CallUInt32", "uint", CallGeneric<Returns::UInt32> },
		{ "CallUInt64", "uint64", CallGeneric<Returns::UInt64> },
		{ "CallFloat", "float", CallGeneric<Returns::Float> },
		{ "CallDouble", "double", CallGeneric<Returns::Double> },
		{ "CallPointer", "uint64", CallGeneric<Returns::Pointer> },
		{ "CallNod", "CMwNod@", CallGeneric<Returns::Nod> },
		{ "CallString", "string", CallGeneric<Returns::String> },
		{ "CallWString", "wstring", CallGeneric<Returns::WString> },
	};

	void Registrar(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("Import");

		Engine->RegisterEnum("CallConvention");
		Engine->RegisterEnumValue("CallConvention", "cdecl", (int)CallConvention::Cdecl);
		Engine->RegisterEnumValue("CallConvention", "stdcall", (int)CallConvention::Stdcall);

		Engine->RegisterObjectType("Library", 0, asOBJ_REF);
		Engine->RegisterObjectType("Function", 0, asOBJ_REF | asOBJ_NOCOUNT);
		s_RefTypeId = Engine->RegisterObjectType("Ref", 0, asOBJ_REF);

		for (const CallKind& Kind : s_CallKinds)
		{
			for (int Count = 0; Count <= 9; Count++)
			{
				std::string Decl = std::format("{} {}(", Kind.Type, Kind.Name);
				for (int Idx = 0; Idx < Count; Idx++) Decl += Idx ? ", const ?&in" : "const ?&in";
				Decl += ")";
				Engine->RegisterObjectMethod("Function", Decl.c_str(), asFUNCTION(Kind.Fn), asCALL_GENERIC);
			}
		}

		Engine->SetDefaultNamespace("");
		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX::Import
{
	namespace GI = Gecko::Exports::Import;

	static_assert((int32_t)CallConvention::Cdecl == (int32_t)GI::CallConvention::Cdecl);
	static_assert((int32_t)CallConvention::Stdcall == (int32_t)GI::CallConvention::Stdcall);

	static std::filesystem::path ModuleLibraryPath(const std::filesystem::path& Relative)
	{
		IModule* Module = TwinkieX::CurrentModule();
		if (not Module) return {};

		HMODULE Image = nullptr;
		if (not GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)*(void**)Module, &Image)) return {};

		wchar_t Buffer[MAX_PATH] = {};
		if (not GetModuleFileNameW(Image, Buffer, MAX_PATH)) return {};

		std::error_code Error;
		std::filesystem::path Path = std::filesystem::path(Buffer).parent_path() / Relative;
		return std::filesystem::is_regular_file(Path, Error) ? Path : std::filesystem::path();
	}

	Library* GetLibrary(const std::string& Path)
	{
		std::filesystem::path Wanted = GI::FromUtf8Path(Path).lexically_normal();
		return GI::OpenLibrary(Path, Wanted, Wanted.is_absolute() ? Wanted : ModuleLibraryPath(Wanted));
	}

	void AddRef(Library* Target) { if (Target) Target->AddRef(); }
	void Release(Library* Target) { if (Target) Target->Release(); }
	bool IsModuleLoaded(const std::string& Name) { return GI::IsModuleLoaded(Name); }
	std::string GetPath(Library* Target) { return Target ? GI::LibraryGetPath(Target) : std::string(); }
	Function* GetFunction(Library* Target, const std::string& Symbol) { return Target ? GI::LibraryGetFunction(Symbol, Target) : nullptr; }
	Library* GetLibrary(Function* Target) { return Target and Target->Owner ? GI::FunctionGetLibrary(Target) : nullptr; }
	void SetConvention(Function* Target, CallConvention Convention) { if (Target) GI::FunctionSetConvention((GI::CallConvention)Convention, Target); }
	CallConvention GetConvention(Function* Target) { return Target ? (CallConvention)Target->Convention : CallConvention::Cdecl; }
	uintptr_t GetAddress(Function* Target) { return Target ? Target->Address : 0; }
}
