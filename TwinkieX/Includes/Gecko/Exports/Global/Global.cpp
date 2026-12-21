
#include "pch.h"
#include "Global.h"
#include <Twinkie/Twinkie.h>
#include <Gecko/Exports/GeckoAutoExport.h>
#include "MemoryBuffer/MemoryBuffer.h"
#include <angelscript/sdk/add_on/scripthelper/scripthelper.h>
#include <angelscript/sdk/add_on/scriptdictionary/scriptdictionary.h>
#include <Gecko/Exports/Json/ExportJson.h>
#include <ModuleApi/Global.h>
#include <ModuleApi/Coroutines.h>
#include <Modules/IModule.h>
#include <shellapi.h>

namespace Gecko::Exports::Global
{
	static std::vector<GeckoExport> s_Exports;
#define GLOBAL_EXPORT(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "", Decl_, Fn_)
#define GLOBAL_MEMORYBUFFER_METHOD(Decl_, Ptr_, Conv_)          GECKO_EXPORT_METHOD(s_Exports, "", "MemoryBuffer", Decl_, Ptr_, Conv_)
#define GLOBAL_MEMORYBUFFER_BEHAVIOUR(Beh_, Decl_, Ptr_, Conv_) GECKO_EXPORT_BEHAVIOUR(s_Exports, "", "MemoryBuffer", Beh_, Decl_, Ptr_, Conv_)

	/*
	!CompatMeta
	for     Global
	with    void yield()
	as      void yield()
	being   function
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	void yield()
	{
		if (WaitState* Wait = SuspendCurrentContext()) Wait->Frames = 0;
	}
	GLOBAL_EXPORT("void yield()", yield);

	/*
	!CompatMeta
	for     Global
	with    void yield(uint frames)
	as      void yield(uint frames)
	being   function
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	void yieldFor(uint32_t For)
	{
		if (!For) return;
		if (WaitState* Wait = SuspendCurrentContext()) Wait->Frames = For - 1;
	}
	GLOBAL_EXPORT("void yield(uint)", yieldFor);

	/*
	!CompatMeta
	for     Global
	with    void trace(const string&in)
	as      void trace(const string&in)
	being   function
	declare full
	!CompatMeta
	*/
	void trace(std::u8string& Str)
	{
		LoggertAngelscript.trace((char8_t*)std::format("[{}] {}", (char*)Gecko::TheScriptManager->GetActiveScript()->Id.c_str(), (char*)Str.c_str()).c_str());
	}
	GLOBAL_EXPORT("void trace(const string &in)", trace);

	/*
	!CompatMeta
	for     Global
	with    void print(const string&in)
	as      void print(const string&in)
	being   function
	declare full
	!CompatMeta
	*/
	void print(std::u8string& Str)
	{
		LoggertAngelscript.print((char8_t*)std::format("[{}] {}", (char*)Gecko::TheScriptManager->GetActiveScript()->Id.c_str(), (char*)Str.c_str()).c_str());
	}
	GLOBAL_EXPORT("void print(const string &in)", print);

	/*
	!CompatMeta
	for     Global
	with    void warn(const string&in)
	as      void warn(const string&in)
	being   function
	declare full
	!CompatMeta
	*/
	void warn(std::u8string& Str)
	{
		LoggertAngelscript.warn((char8_t*)std::format("[{}] {}", (char*)Gecko::TheScriptManager->GetActiveScript()->Id.c_str(), (char*)Str.c_str()).c_str());
	}
	GLOBAL_EXPORT("void warn(const string &in)", warn);

	/*
	!CompatMeta
	for     Global
	with    void error(const string&in)
	as      void error(const string&in)
	being   function
	declare full
	!CompatMeta
	*/
	void error(std::u8string& Str)
	{
		LoggertAngelscript.error((char8_t*)std::format("[{}] {}", (char*)Gecko::TheScriptManager->GetActiveScript()->Id.c_str(), (char*)Str.c_str()).c_str());
	}
	GLOBAL_EXPORT("void error(const string &in)", error);

	/*
	!CompatMeta
	for     Global
	with    string GetLocalLogin()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string GetLocalLogin()
	{
		return {};
	}
	GLOBAL_EXPORT("string GetLocalLogin()", GetLocalLogin);

	static std::wstring Wide(const std::string& Utf8)
	{
		return std::filesystem::path((const char8_t*)Utf8.c_str()).wstring();
	}

	static bool OpenUrl(const std::string& Url)
	{
		if (not Url.starts_with("http://") and not Url.starts_with("https://")) return false;
		ShellExecuteW(nullptr, L"open", Wide(Url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
		return true;
	}

	static bool ExplorePath(const std::string& Path)
	{
		std::filesystem::path Target((const char8_t*)Path.c_str());
		std::error_code Error;
		std::wstring Arguments;
		if (std::filesystem::is_directory(Target, Error)) Arguments = L"\"" + Target.wstring() + L"\"";
		else if (std::filesystem::exists(Target, Error)) Arguments = L"/select,\"" + Target.wstring() + L"\"";
		else return false;
		ShellExecuteW(nullptr, L"open", L"explorer.exe", Arguments.c_str(), nullptr, SW_SHOWNORMAL);
		return true;
	}

	/*
	!CompatMeta
	for     Global
	with    void OpenBrowserURL(const string&in url)
	with    void OpenExplorerPath(const string&in path)
	with    void PrintActiveContextStack(bool error = false)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void OpenBrowserURL(const std::string& Url)
	{
		if (OpenUrl(Url)) return;
		if (auto Ctx = asGetActiveContext()) Ctx->SetException("OpenBrowserURL only opens http:// and https:// URLs");
	}
	GLOBAL_EXPORT("void OpenBrowserURL(const string&in url)", OpenBrowserURL);

	static void OpenExplorerPath(const std::string& Path)
	{
		if (ExplorePath(Path)) return;
		if (auto Ctx = asGetActiveContext()) Ctx->SetException(("There is nothing at " + Path).c_str());
	}
	GLOBAL_EXPORT("void OpenExplorerPath(const string&in path)", OpenExplorerPath);

	static void PrintActiveContextStack(bool Error)
	{
		asIScriptContext* Ctx = asGetActiveContext();
		if (not Ctx) return;

		std::string Stack = "Call stack:";
		for (asUINT Level = 0; Level < Ctx->GetCallstackSize(); Level++)
		{
			asIScriptFunction* Function = Ctx->GetFunction(Level);
			const char* Section = nullptr;
			int Line = Ctx->GetLineNumber(Level, nullptr, &Section);
			Stack += std::format("\n  {} ({}:{})", Function ? Function->GetDeclaration(true, true) : "?", Section ? Section : "?", Line);
		}

		const char* Id = TheScriptManager->GetActiveScript() ? (const char*)TheScriptManager->GetActiveScript()->Id.c_str() : "?";
		std::u8string Message = (const char8_t*)std::format("[{}] {}", Id, Stack).c_str();
		if (Error) LoggertAngelscript.error(Message.c_str());
		else LoggertAngelscript.print(Message.c_str());
	}
	GLOBAL_EXPORT("void PrintActiveContextStack(bool error = false)", PrintActiveContextStack);


	static bool OpenplanetHasPermissions()
	{
		return true;
	}
	GLOBAL_EXPORT("bool OpenplanetHasFullPermissions()", OpenplanetHasPermissions);
	GLOBAL_EXPORT("bool OpenplanetHasPaidPermissions()", OpenplanetHasPermissions);

	/*
	!CompatMeta
	for     Global
	with    void RegisterLoadCallback(uint id)
	with    void UnregisterLoadCallback(uint id)
	being   function
	declare full
	games   TMCN, TMU, ESWC, TMO, TMS, TMSX, TM1
	since   v1.0.0
	!CompatMeta
	*/
	static void RegisterLoadCallback(uint32_t Id)
	{
		if (TheScriptManager->ActiveScriptIdx < 0) return;
		std::vector<uint32_t>& Ids = TheScriptManager->GetActiveScript()->LoadCallbackIds;
		if (std::find(Ids.begin(), Ids.end(), Id) == Ids.end()) Ids.push_back(Id);
	}
	GLOBAL_EXPORT("void RegisterLoadCallback(uint id)", RegisterLoadCallback);

	static void UnregisterLoadCallback(uint32_t Id)
	{
		if (TheScriptManager->ActiveScriptIdx < 0) return;
		std::erase(TheScriptManager->GetActiveScript()->LoadCallbackIds, Id);
	}
	GLOBAL_EXPORT("void UnregisterLoadCallback(uint id)", UnregisterLoadCallback);

	static bool CallToString(asIScriptEngine* Engine, asIScriptFunction* Method, void* Object, std::string& Out)
	{
		asIScriptContext* Ctx = asGetActiveContext();
		bool Nested = Ctx and Ctx->GetEngine() == Engine and Ctx->PushState() >= 0;
		if (not Nested) Ctx = Engine->RequestContext();
		if (not Ctx) return false;

		bool Done = Ctx->Prepare(Method) >= 0 and Ctx->SetObject(Object) >= 0 and Ctx->Execute() == asEXECUTION_FINISHED;
		if (Done) Out = *(std::string*)Ctx->GetReturnObject();

		if (Nested) Ctx->PopState();
		else Engine->ReturnContext(Ctx);
		return Done;
	}

	static std::string TypeName(asITypeInfo* Type)
	{
		std::string Namespace = Type->GetNamespace() ? Type->GetNamespace() : "";
		return Namespace.empty() ? Type->GetName() : Namespace + "::" + Type->GetName();
	}

	static std::string ValueToString(asIScriptEngine* Engine, void* Ref, int TypeId)
	{
		switch (TypeId)
		{
		case asTYPEID_BOOL:   return *(const bool*)Ref ? "true" : "false";
		case asTYPEID_INT8:   return std::to_string(*(const int8_t*)Ref);
		case asTYPEID_INT16:  return std::to_string(*(const int16_t*)Ref);
		case asTYPEID_INT32:  return std::to_string(*(const int32_t*)Ref);
		case asTYPEID_INT64:  return std::to_string(*(const int64_t*)Ref);
		case asTYPEID_UINT8:  return std::to_string(*(const uint8_t*)Ref);
		case asTYPEID_UINT16: return std::to_string(*(const uint16_t*)Ref);
		case asTYPEID_UINT32: return std::to_string(*(const uint32_t*)Ref);
		case asTYPEID_UINT64: return std::to_string(*(const uint64_t*)Ref);
		case asTYPEID_FLOAT:  return std::format("{:g}", *(const float*)Ref);
		case asTYPEID_DOUBLE: return std::format("{:g}", *(const double*)Ref);
		default: break;
		}

		asITypeInfo* Type = Engine->GetTypeInfoById(TypeId);
		if (not Type) return {};

		if (Type->GetFlags() & asOBJ_ENUM)
		{
			int Value = *(const int*)Ref;
			for (asUINT i = 0; i < Type->GetEnumValueCount(); i++)
			{
				asINT64 EnumValue = 0;
				const char* Name = Type->GetEnumValueByIndex(i, &EnumValue);
				if (EnumValue == Value) return Name;
			}
			return std::to_string(Value);
		}

		void* Object = (TypeId & asTYPEID_OBJHANDLE) ? *(void**)Ref : Ref;
		if (not Object) return "null";

		if (std::strcmp(Type->GetName(), "string") == 0 and not (TypeId & asTYPEID_OBJHANDLE)) return *(const std::string*)Object;

		asIScriptFunction* Method = Type->GetMethodByDecl("string ToString() const");
		if (not Method) Method = Type->GetMethodByDecl("string ToString()");

		std::string Out;
		if (Method and CallToString(Engine, Method, Object, Out)) return Out;

		return TypeName(Type);
	}

	/*
	!CompatMeta
	for     Global
	with    string tostring(const ?&in)
	as      string tostring(const ?&in)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void tostring(asIScriptGeneric* Gen)
	{
		std::string Result = ValueToString(Gen->GetEngine(), Gen->GetArgAddress(0), Gen->GetArgTypeId(0));
		Gen->SetReturnObject(&Result);
	}
	GECKO_EXPORT_FN_EX(s_Exports, "", "string tostring(const ?&in)", asFUNCTION(tostring), asCALL_GENERIC);

	/*
	!CompatMeta
	for     Global
	with    void trace(?&in)
	as      void trace(?&in)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void traceAny(asIScriptGeneric* Gen)
	{
		std::string Message = ValueToString(Gen->GetEngine(), Gen->GetArgAddress(0), Gen->GetArgTypeId(0));
		std::u8string Str(Message.begin(), Message.end());
		trace(Str);
	}
	GECKO_EXPORT_FN_EX(s_Exports, "", "void trace(?&in)", asFUNCTION(traceAny), asCALL_GENERIC);

	/*
	!CompatMeta
	for     Global
	with    void print(?&in)
	as      void print(?&in)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void printAny(asIScriptGeneric* Gen)
	{
		std::string Message = ValueToString(Gen->GetEngine(), Gen->GetArgAddress(0), Gen->GetArgTypeId(0));
		std::u8string Str(Message.begin(), Message.end());
		print(Str);
	}
	GECKO_EXPORT_FN_EX(s_Exports, "", "void print(?&in)", asFUNCTION(printAny), asCALL_GENERIC);

	/*
	!CompatMeta
	for     Global
	with    void warn(?&in)
	as      void warn(?&in)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void warnAny(asIScriptGeneric* Gen)
	{
		std::string Message = ValueToString(Gen->GetEngine(), Gen->GetArgAddress(0), Gen->GetArgTypeId(0));
		std::u8string Str(Message.begin(), Message.end());
		warn(Str);
	}
	GECKO_EXPORT_FN_EX(s_Exports, "", "void warn(?&in)", asFUNCTION(warnAny), asCALL_GENERIC);

	/*
	!CompatMeta
	for     Global
	with    void error(?&in)
	as      void error(?&in)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void errorAny(asIScriptGeneric* Gen)
	{
		std::string Message = ValueToString(Gen->GetEngine(), Gen->GetArgAddress(0), Gen->GetArgTypeId(0));
		std::u8string Str(Message.begin(), Message.end());
		error(Str);
	}
	GECKO_EXPORT_FN_EX(s_Exports, "", "void error(?&in)", asFUNCTION(errorAny), asCALL_GENERIC);

	static void CopyMemoryBuffer(MemoryBuffer& Dst, const MemoryBuffer& Src)
	{
		if (&Dst == &Src) return;
		Dst.Resize(Src.GetSize());
		Dst.Seek(0);
		Dst.Write(Src, Src.GetSize());
		Dst.Seek(Src.GetPosition());
	}

	/*
	!CompatMeta
	for     Global
	with    MemoryBuffer@ MemoryBuffer()
	as      MemoryBuffer@ MemoryBuffer()
	being   behavior
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static MemoryBuffer* MemoryBuffer_Factory()
	{
		return new MemoryBuffer();
	}
	GLOBAL_MEMORYBUFFER_BEHAVIOUR(asBEHAVE_FACTORY, "MemoryBuffer@+ f()", asFUNCTION(MemoryBuffer_Factory), asCALL_CDECL);

	/*
	!CompatMeta
	for     Global
	with    MemoryBuffer@ MemoryBuffer(const MemoryBuffer&in)
	as      MemoryBuffer@ MemoryBuffer(const MemoryBuffer&in)
	being   behavior
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static MemoryBuffer* MemoryBuffer_FactoryCopy(const MemoryBuffer& Other)
	{
		MemoryBuffer* Buf = new MemoryBuffer();
		CopyMemoryBuffer(*Buf, Other);
		return Buf;
	}
	GLOBAL_MEMORYBUFFER_BEHAVIOUR(asBEHAVE_FACTORY, "MemoryBuffer@+ f(const MemoryBuffer&in)", asFUNCTION(MemoryBuffer_FactoryCopy), asCALL_CDECL);

	/*
	!CompatMeta
	for     Global
	with    MemoryBuffer@ MemoryBuffer(uint64 size)
	as      MemoryBuffer@ MemoryBuffer(uint64 size)
	being   behavior
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static MemoryBuffer* MemoryBuffer_FactorySize(uint64_t Size)
	{
		return new MemoryBuffer(Size);
	}
	GLOBAL_MEMORYBUFFER_BEHAVIOUR(asBEHAVE_FACTORY, "MemoryBuffer@+ f(uint64 size)", asFUNCTION(MemoryBuffer_FactorySize), asCALL_CDECL);

	/*
	!CompatMeta
	for     Global
	with    MemoryBuffer@ MemoryBuffer(uint64 size, uint8 init)
	as      MemoryBuffer@ MemoryBuffer(uint64 size, uint8 init)
	being   behavior
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static MemoryBuffer* MemoryBuffer_FactorySizeInit(uint64_t Size, uint8_t Init)
	{
		return new MemoryBuffer(Size, Init);
	}
	GLOBAL_MEMORYBUFFER_BEHAVIOUR(asBEHAVE_FACTORY, "MemoryBuffer@+ f(uint64 size, uint8 init)", asFUNCTION(MemoryBuffer_FactorySizeInit), asCALL_CDECL);

	/*
	!CompatMeta
	for     Global
	with    MemoryBuffer& opAssign(const MemoryBuffer&in)
	as      MemoryBuffer& opAssign(const MemoryBuffer&in)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static MemoryBuffer& MemoryBuffer_opAssign(const MemoryBuffer& Other, MemoryBuffer* Buf)
	{
		CopyMemoryBuffer(*Buf, Other);
		return *Buf;
	}
	GLOBAL_MEMORYBUFFER_METHOD("MemoryBuffer& opAssign(const MemoryBuffer&in)", asFUNCTION(MemoryBuffer_opAssign), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Global
	with    void Resize(uint64 size)
	as      void Resize(uint64 size)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Resize(uint64 size)", asMETHOD(MemoryBuffer, Resize), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    uint64 GetSize() const
	as      uint64 GetSize() const
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("uint64 GetSize()", asMETHOD(MemoryBuffer, GetSize), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    uint64 GetPosition() const
	as      uint64 GetPosition() const
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("uint64 GetPosition()", asMETHOD(MemoryBuffer, GetPosition), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Seek(uint64 pos, int dir = 0)
	as      void Seek(uint64 pos, int dir = 0)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void MemoryBuffer_Seek(uint64_t Pos, int Dir, MemoryBuffer* Buf)
	{
		Buf->Seek(Pos, (SeekingDirection)Dir);
	}
	GLOBAL_MEMORYBUFFER_METHOD("void Seek(uint64 pos, int dir = 0)", asFUNCTION(MemoryBuffer_Seek), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Global
	with    bool AtEnd() const
	as      bool AtEnd() const
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("bool AtEnd()", asMETHOD(MemoryBuffer, AtEnd), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const uint8&in i)
	as      void Write(const uint8&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const uint8&in i)", asMETHODPR(MemoryBuffer, Write, (const uint8_t&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const uint16&in i)
	as      void Write(const uint16&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const uint16&in i)", asMETHODPR(MemoryBuffer, Write, (const uint16_t&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const uint&in i)
	as      void Write(const uint&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const uint&in i)", asMETHODPR(MemoryBuffer, Write, (const uint32_t&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const uint64&in i)
	as      void Write(const uint64&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const uint64&in i)", asMETHODPR(MemoryBuffer, Write, (const uint64_t&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const int8&in i)
	as      void Write(const int8&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const int8&in i)", asMETHODPR(MemoryBuffer, Write, (const int8_t&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const int16&in i)
	as      void Write(const int16&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const int16&in i)", asMETHODPR(MemoryBuffer, Write, (const int16_t&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const int&in i)
	as      void Write(const int&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const int&in i)", asMETHODPR(MemoryBuffer, Write, (const int32_t&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const int64&in i)
	as      void Write(const int64&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const int64&in i)", asMETHODPR(MemoryBuffer, Write, (const int64_t&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const float&in i)
	as      void Write(const float&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const float&in i)", asMETHODPR(MemoryBuffer, Write, (const float&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const double&in i)
	as      void Write(const double&in i)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const double&in i)", asMETHODPR(MemoryBuffer, Write, (const double&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void Write(const string&in str)
	as      void Write(const string&in str)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void Write(const string&in str)", asMETHODPR(MemoryBuffer, Write, (const std::u8string&), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void WriteFromBuffer(const MemoryBuffer&in buf, uint64 size)
	as      void WriteFromBuffer(const MemoryBuffer&in buf, uint64 size)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void WriteFromBuffer(const MemoryBuffer&in buf, uint64 size)", asMETHODPR(MemoryBuffer, Write, (const MemoryBuffer&, uint64_t), void), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    uint8 ReadUInt8()
	as      uint8 ReadUInt8()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("uint8 ReadUInt8()", asMETHOD(MemoryBuffer, ReadUInt8), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    uint16 ReadUInt16()
	as      uint16 ReadUInt16()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("uint16 ReadUInt16()", asMETHOD(MemoryBuffer, ReadUInt16), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    uint ReadUInt32()
	as      uint ReadUInt32()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("uint ReadUInt32()", asMETHOD(MemoryBuffer, ReadUInt32), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    uint64 ReadUInt64()
	as      uint64 ReadUInt64()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("uint64 ReadUInt64()", asMETHOD(MemoryBuffer, ReadUInt64), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    int8 ReadInt8()
	as      int8 ReadInt8()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("int8 ReadInt8()", asMETHOD(MemoryBuffer, ReadInt8), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    int16 ReadInt16()
	as      int16 ReadInt16()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("int16 ReadInt16()", asMETHOD(MemoryBuffer, ReadInt16), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    int ReadInt32()
	as      int ReadInt32()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("int ReadInt32()", asMETHOD(MemoryBuffer, ReadInt32), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    int64 ReadInt64()
	as      int64 ReadInt64()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("int64 ReadInt64()", asMETHOD(MemoryBuffer, ReadInt64), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    float ReadFloat()
	as      float ReadFloat()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("float ReadFloat()", asMETHOD(MemoryBuffer, ReadFloat), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    double ReadDouble()
	as      double ReadDouble()
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("double ReadDouble()", asMETHOD(MemoryBuffer, ReadDouble), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    string ReadString(uint64 size)
	as      string ReadString(uint64 size)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("string ReadString(uint64 size)", asMETHOD(MemoryBuffer, ReadString), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    MemoryBuffer@ ReadBuffer(uint64 size)
	as      MemoryBuffer@ ReadBuffer(uint64 size)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static MemoryBuffer* MemoryBuffer_ReadBuffer(uint64_t Size, MemoryBuffer* Buf)
	{
		return new MemoryBuffer(Buf->ReadBuffer(Size));
	}
	GLOBAL_MEMORYBUFFER_METHOD("MemoryBuffer@+ ReadBuffer(uint64 size)", asFUNCTION(MemoryBuffer_ReadBuffer), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Global
	with    void WriteFromBase64(const string&in, bool url = false)
	as      void WriteFromBase64(const string&in, bool url = false)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void WriteFromBase64(const string&in, bool url = false)", asMETHOD(MemoryBuffer, WriteFromBase64), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    string ReadToBase64(uint64 size, bool url = false)
	as      string ReadToBase64(uint64 size, bool url = false)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("string ReadToBase64(uint64 size, bool url = false)", asMETHOD(MemoryBuffer, ReadToBase64), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    void WriteFromHex(const string&in)
	as      void WriteFromHex(const string&in)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("void WriteFromHex(const string&in)", asMETHOD(MemoryBuffer, WriteFromHex), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Global
	with    string ReadToHex(uint64 size, bool upper = false)
	as      string ReadToHex(uint64 size, bool upper = false)
	being   method
	of      MemoryBuffer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GLOBAL_MEMORYBUFFER_METHOD("string ReadToHex(uint64 size, bool upper = false)", asMETHOD(MemoryBuffer, ReadToHex), asCALL_THISCALL);

	void RegisterBaseTypes(asIScriptEngine* Engine)
	{
		/*
		!CompatMeta
		for     Global
		with    ~string()
		with    string()
		with    string(const string&in)
		being   behavior
		of      string
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    int opCmp(const string&in) const
		with    uint8& opIndex(uint)
		with    const uint8& opIndex(uint) const
		with    string& opAssign(const string&in)
		with    string& opAddAssign(const string&in)
		with    string opAdd(const string&in) const
		with    string opAdd(int64) const
		with    string opAdd_r(int64) const
		with    string opAdd(uint64) const
		with    string opAdd_r(uint64) const
		with    string opAdd(float) const
		with    string opAdd_r(float) const
		with    string opAdd(bool) const
		with    string opAdd_r(bool) const
		being   method
		of      string
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		RegisterStdString(Engine);
		/*
		!CompatMeta
		for     Global
		with    T[]@ array(int&in)
		with    T[]@ array(int&in, uint length)
		with    T[]@ array(int&in, uint length, const T&in value)
		with    void $beh5()
		with    void $beh6()
		with    int $beh9()
		with    void $beh10()
		with    bool $beh11()
		with    void $beh12(int&in)
		with    void $beh13(int&in)
		with    bool $beh8(int&in, bool&out)
		with    T[]@ $list(int&in type, int&in list) { repeat T }
		being   behavior
		of      array
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    T& opIndex(uint index)
		with    const T& opIndex(uint index) const
		with    uint opForBegin() const
		with    bool opForEnd(uint) const
		with    uint opForNext(uint) const
		with    const T& opForValue0(uint index) const
		with    uint opForValue1(uint index) const
		with    T[]& opAssign(const T[]&in)
		with    void InsertAt(uint index, const T&in value)
		with    void InsertAt(uint index, const T[]&inout arr)
		with    void InsertLast(const T&in value)
		with    void RemoveAt(uint index)
		with    void RemoveLast()
		with    void RemoveRange(uint start, uint count)
		with    void Reserve(uint length)
		with    void Resize(uint length)
		with    void SortAsc()
		with    void SortAsc(uint startAt, uint count)
		with    void SortDesc()
		with    void SortDesc(uint startAt, uint count)
		with    void Reverse()
		with    int Find(const T&in value) const
		with    int Find(uint startAt, const T&in value) const
		with    int FindByRef(const T&in value) const
		with    int FindByRef(uint startAt, const T&in value) const
		with    bool opEquals(const T[]&in) const
		with    bool IsEmpty() const
		with    void Sort(T[]::less&in, uint startAt = 0, uint count = uint(-1))
		with    uint get_Length() const
		being   method
		of      array
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    void set_Length(uint)
		with    void SortNonConst(T[]::less_nonconst&in, uint startAt = 0, uint count = uint(-1))
		being   method
		of      array
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    ~dictionaryValue()
		with    void $beh12(int&in)
		with    void $beh13(int&in)
		with    dictionaryValue()
		being   behavior
		of      dictionaryValue
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    dictionaryValue& opAssign(const dictionaryValue&in)
		with    dictionaryValue& opHndlAssign(const ?&in)
		with    dictionaryValue& opHndlAssign(const dictionaryValue&in)
		with    dictionaryValue& opAssign(const ?&in)
		with    dictionaryValue& opAssign(double)
		with    dictionaryValue& opAssign(int64)
		with    void opCast(?&out)
		with    void opConv(?&out)
		with    int64 opConv()
		with    double opConv()
		being   method
		of      dictionaryValue
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    dictionary@ dictionary()
		with    void $beh5()
		with    void $beh6()
		with    int $beh9()
		with    void $beh10()
		with    bool $beh11()
		with    void $beh12(int&in)
		with    void $beh13(int&in)
		with    dictionary@ $list(int&in) { repeat { string, ? } }
		being   behavior
		of      dictionary
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    dictionary& opAssign(const dictionary&in)
		with    void Set(const string&in, const ?&in)
		with    bool Get(const string&in, ?&out) const
		with    void Set(const string&in, const int64&in)
		with    bool Get(const string&in, int64&out) const
		with    void Set(const string&in, const double&in)
		with    bool Get(const string&in, double&out) const
		with    bool Exists(const string&in) const
		with    bool IsEmpty() const
		with    uint GetSize() const
		with    bool Delete(const string&in)
		with    void DeleteAll()
		with    string[]@ GetKeys() const
		with    dictionaryValue& opIndex(const string&in)
		with    const dictionaryValue& opIndex(const string&in) const
		with    dictionaryIter@ opForBegin() const
		with    bool opForEnd(dictionaryIter@) const
		with    dictionaryIter@ opForNext(dictionaryIter@) const
		with    const dictionaryValue& opForValue0(dictionaryIter@) const
		with    const string& opForValue1(dictionaryIter@) const
		being   method
		of      dictionary
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    void $beh5()
		with    void $beh6()
		being   behavior
		of      dictionaryIter
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    bool less_nonconst(T&in a, T&in b)
		being   funcdef
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Json::RegisterTypes(Engine);
		RegisterScriptArray(Engine, true);
		Json::RegisterArrayToJson(Engine);
		RegisterScriptDictionary(Engine);
		Json::RegisterDictionaryToJson(Engine);
		RegisterCoroutines(Engine);

		/*
		!CompatMeta
		for     Global
		with    void throw(const string&in)
		with    string getExceptionInfo()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		RegisterExceptionRoutines(Engine);
	}

	static void RegisterVirtualKey(asIScriptEngine* Engine)
	{
		static const std::pair<const char*, int> Keys[] =
		{
			{ "None", 0 },
			{ "LButton", 1 },
			{ "RButton", 2 },
			{ "Cancel", 3 },
			{ "Mbutton", 4 },
			{ "XButton1", 5 },
			{ "XButton2", 6 },
			{ "Back", 8 },
			{ "Tab", 9 },
			{ "Clear", 12 },
			{ "Return", 13 },
			{ "Shift", 16 },
			{ "Control", 17 },
			{ "Menu", 18 },
			{ "Pause", 19 },
			{ "Capital", 20 },
			{ "Kana", 21 },
			{ "Hanguel", 21 },
			{ "Hangul", 21 },
			{ "Junja", 23 },
			{ "Final", 24 },
			{ "Hanja", 25 },
			{ "Kanji", 25 },
			{ "Escape", 27 },
			{ "Convert", 28 },
			{ "NonConvert", 29 },
			{ "Accept", 30 },
			{ "ModeChange", 31 },
			{ "Space", 32 },
			{ "Prior", 33 },
			{ "Next", 34 },
			{ "End", 35 },
			{ "Home", 36 },
			{ "Left", 37 },
			{ "Up", 38 },
			{ "Right", 39 },
			{ "Down", 40 },
			{ "Select", 41 },
			{ "Print", 42 },
			{ "Execute", 43 },
			{ "Snapshot", 44 },
			{ "Insert", 45 },
			{ "Delete", 46 },
			{ "Help", 47 },
			{ "N0", 48 },
			{ "N1", 49 },
			{ "N2", 50 },
			{ "N3", 51 },
			{ "N4", 52 },
			{ "N5", 53 },
			{ "N6", 54 },
			{ "N7", 55 },
			{ "N8", 56 },
			{ "N9", 57 },
			{ "A", 65 },
			{ "B", 66 },
			{ "C", 67 },
			{ "D", 68 },
			{ "E", 69 },
			{ "F", 70 },
			{ "G", 71 },
			{ "H", 72 },
			{ "I", 73 },
			{ "J", 74 },
			{ "K", 75 },
			{ "L", 76 },
			{ "M", 77 },
			{ "N", 78 },
			{ "O", 79 },
			{ "P", 80 },
			{ "Q", 81 },
			{ "R", 82 },
			{ "S", 83 },
			{ "T", 84 },
			{ "U", 85 },
			{ "V", 86 },
			{ "W", 87 },
			{ "X", 88 },
			{ "Y", 89 },
			{ "Z", 90 },
			{ "Lwin", 91 },
			{ "Rwin", 92 },
			{ "Apps", 93 },
			{ "Sleep", 95 },
			{ "Numpad0", 96 },
			{ "Numpad1", 97 },
			{ "Numpad2", 98 },
			{ "Numpad3", 99 },
			{ "Numpad4", 100 },
			{ "Numpad5", 101 },
			{ "Numpad6", 102 },
			{ "Numpad7", 103 },
			{ "Numpad8", 104 },
			{ "Numpad9", 105 },
			{ "Multiply", 106 },
			{ "Add", 107 },
			{ "Separator", 108 },
			{ "Subtract", 109 },
			{ "Decimal", 110 },
			{ "Divide", 111 },
			{ "F1", 112 },
			{ "F2", 113 },
			{ "F3", 114 },
			{ "F4", 115 },
			{ "F5", 116 },
			{ "F6", 117 },
			{ "F7", 118 },
			{ "F8", 119 },
			{ "F9", 120 },
			{ "F10", 121 },
			{ "F11", 122 },
			{ "F12", 123 },
			{ "F13", 124 },
			{ "F14", 125 },
			{ "F15", 126 },
			{ "F16", 127 },
			{ "F17", 128 },
			{ "F18", 129 },
			{ "F19", 130 },
			{ "F20", 131 },
			{ "F21", 132 },
			{ "F22", 133 },
			{ "F23", 134 },
			{ "F24", 135 },
			{ "NumLock", 144 },
			{ "Scroll", 145 },
			{ "LShift", 160 },
			{ "RShift", 161 },
			{ "LControl", 162 },
			{ "RControl", 163 },
			{ "LMenu", 164 },
			{ "RMenu", 165 },
			{ "BrowserBack", 166 },
			{ "BrowserForward", 167 },
			{ "BrowserRefresh", 168 },
			{ "BrowserStop", 169 },
			{ "BrowserSearch", 170 },
			{ "BrowserFavorites", 171 },
			{ "BrowserHome", 172 },
			{ "VolumeMute", 173 },
			{ "VolumeDown", 174 },
			{ "VolumeUp", 175 },
			{ "MediaNextTrack", 176 },
			{ "MediaPrevTrack", 177 },
			{ "MediaStop", 178 },
			{ "MediaPlayPause", 179 },
			{ "LaunchMail", 180 },
			{ "LaunchMediaSelect", 181 },
			{ "LaunchApp1", 182 },
			{ "LaunchApp2", 183 },
			{ "Oem1", 186 },
			{ "OemPlus", 187 },
			{ "OemComma", 188 },
			{ "OemMinus", 189 },
			{ "OemPeriod", 190 },
			{ "Oem2", 191 },
			{ "Oem3", 192 },
			{ "Oem4", 219 },
			{ "Oem5", 220 },
			{ "Oem6", 221 },
			{ "Oem7", 222 },
			{ "Oem8", 223 },
			{ "Oem102", 226 },
			{ "ProcessKey", 229 },
			{ "Packet", 231 },
			{ "Attn", 246 },
			{ "Crsel", 247 },
			{ "Exsel", 248 },
			{ "Ereof", 249 },
			{ "Play", 250 },
			{ "Zoom", 251 },
			{ "Noname", 252 },
			{ "Pa1", 253 },
			{ "OemClear", 254 },
		};

		/*
		!CompatMeta
		for     Global
		with    VirtualKey
		as      VirtualKey
		being   enum
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterEnum("VirtualKey");
		for (auto& [Name, Value] : Keys) Engine->RegisterEnumValue("VirtualKey", Name, Value);
	}

	void Registrar(asIScriptEngine* Engine)
	{
		RegisterVirtualKey(Engine);
		Engine->RegisterObjectType("MemoryBuffer", sizeof(MemoryBuffer), asOBJ_REF);

		/*
		!CompatMeta
		for     Global
		with    void $beh5()
		as      void $beh5()
		being   behavior
		of      MemoryBuffer
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterObjectBehaviour("MemoryBuffer", asBEHAVE_ADDREF, "void f()", asMETHOD(MemoryBuffer, AddRef), asCALL_THISCALL);

		/*
		!CompatMeta
		for     Global
		with    void $beh6()
		as      void $beh6()
		being   behavior
		of      MemoryBuffer
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterObjectBehaviour("MemoryBuffer", asBEHAVE_RELEASE, "void f()", asMETHOD(MemoryBuffer, RemoveRef), asCALL_THISCALL);

		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX
{
	namespace GG = Gecko::Exports::Global;

	static std::u8string ModuleMessage(const std::string& Message)
	{
		IModule* Module = TwinkieX::CurrentModule();
		std::string Text = std::format("[{}] {}", Module ? Module->ID : "?", Message);
		return std::u8string(Text.begin(), Text.end());
	}

	void Trace(const std::string& Message) { LoggertAngelscript.trace(ModuleMessage(Message)); }
	void Print(const std::string& Message) { LoggertAngelscript.print(ModuleMessage(Message)); }
	void Warn(const std::string& Message) { LoggertAngelscript.warn(ModuleMessage(Message)); }
	void Error(const std::string& Message) { LoggertAngelscript.error(ModuleMessage(Message)); }

	std::string GetLocalLogin() { return GG::GetLocalLogin(); }
	bool OpenBrowserURL(const std::string& Url) { return GG::OpenUrl(Url); }
	bool OpenExplorerPath(const std::string& Path) { return GG::ExplorePath(Path); }
	bool OpenplanetHasFullPermissions() { return GG::OpenplanetHasPermissions(); }
	bool OpenplanetHasPaidPermissions() { return GG::OpenplanetHasPermissions(); }
}
