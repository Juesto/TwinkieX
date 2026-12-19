#include "pch.h"
#include "Dev.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/Exports/Trackmania/Trackmania.h>
#include <Twinkie/Twinkie.h>
#include <deque>

namespace Gecko::Exports::Dev
{
	using Gecko::Exports::Trackmania::ClassNameToInfo;

	static std::vector<GeckoExport> s_Exports;
#define STACK_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "", "CMwStack", Decl_, asFUNCTION(Fn_), asCALL_GENERIC)
#define INTERCEPT_FN(Decl_, Fn_) GECKO_EXPORT_FN_EX(s_Exports, "Dev", Decl_, asFUNCTION(Fn_), asCALL_GENERIC)

	struct Interceptor
	{
		asIScriptFunction* Function = nullptr;
		bool Ex = false;
		std::string Module;
	};

	struct InterceptedProc
	{
		CMwMemberInfoProc* Proc = nullptr;
		CMwMemberInfoProc::ProcFn* Slots[2] = {};
		CMwMemberInfoProc::ProcFn Originals[2] = {};
		std::vector<Interceptor> Interceptors;
	};

	static std::unordered_map<CMwMemberInfo*, InterceptedProc> s_Intercepted;

	static void Throw(const std::string& Message)
	{
		if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message.c_str());
	}

	static int StackCount(CMwStack* Stack)
	{
		return (int)Stack->Size;
	}

	static int StackIndex(CMwStack* Stack)
	{
		return (int)Stack->CurrentPos;
	}

	static CMwStack::Item* StackItemAt(CMwStack* Stack, int Idx)
	{
#ifdef X64
		if (Idx < 0 or Idx >= (int)Stack->Size) return nullptr;
		return Idx < 2 ? &Stack->ContainedItems[Idx] : (Stack->ExtraItems ? &Stack->ExtraItems[Idx - 2] : nullptr);
#else
		static thread_local CMwStack::Item Item;
		if (Idx < 0 or Idx >= (int)Stack->Size or !Stack->Items or !Stack->Types) return nullptr;
		Item = CMwStack::Item{ Stack->Items[Idx], Stack->Types[Idx] };
		return &Item;
#endif
	}

	static void* StackValue(CMwStack* Stack, int Offset)
	{
#ifdef X64
		CMwStack::Item* Item = StackItemAt(Stack, StackIndex(Stack) + Offset);
#else
		CMwStack::Item* Item = StackItemAt(Stack, StackIndex(Stack) - Offset);
#endif
		if (!Item or !Item->Value)
		{
			Throw(std::format("There's no stack item at offset {}", Offset));
			return nullptr;
		}
		return Item->Value;
	}

	static void StackReference(asIScriptGeneric* Gen)
	{
		Gen->SetReturnAddress(StackValue((CMwStack*)Gen->GetObject(), (int)Gen->GetArgDWord(0)));
	}

	struct StringCopy
	{
		void* Target = nullptr;
		bool Wide = false;
		std::string Text;
		std::wstring WideText;
		std::string OriginalText;
		std::wstring OriginalWideText;
	};

	static thread_local std::deque<StringCopy> s_StringCopies;
	static thread_local int s_InterceptDepth = 0;

	static StringCopy& NewStringCopy(void* Target, bool Wide)
	{
		if (s_InterceptDepth == 0 and s_StringCopies.size() > 256) s_StringCopies.clear();
		StringCopy& Copy = s_StringCopies.emplace_back();
		Copy.Target = Target;
		Copy.Wide = Wide;
		return Copy;
	}

	static void WriteBackStrings(size_t From)
	{
		for (size_t Idx = From; Idx < s_StringCopies.size(); Idx++)
		{
			StringCopy& Copy = s_StringCopies[Idx];
			if (!Copy.Wide and Copy.Text != Copy.OriginalText) Gecko::Exports::Trackmania::AssignGameString((CFastString*)Copy.Target, Copy.Text);
			if (Copy.Wide and Copy.WideText != Copy.OriginalWideText) Gecko::Exports::Trackmania::AssignGameWString((CFastStringInt*)Copy.Target, Copy.WideText);
		}
		while (s_StringCopies.size() > From) s_StringCopies.pop_back();
	}

	static void StackString(asIScriptGeneric* Gen)
	{
		void* Value = StackValue((CMwStack*)Gen->GetObject(), (int)Gen->GetArgDWord(0));
		if (!Value) return;
		StringCopy& Copy = NewStringCopy(Value, false);
		Copy.Text = Gecko::Exports::Trackmania::ReadGameString(*(const CFastString*)Value);
		Copy.OriginalText = Copy.Text;
		Gen->SetReturnAddress(&Copy.Text);
	}

	static void StackWString(asIScriptGeneric* Gen)
	{
		void* Value = StackValue((CMwStack*)Gen->GetObject(), (int)Gen->GetArgDWord(0));
		if (!Value) return;
		StringCopy& Copy = NewStringCopy(Value, true);
		Copy.WideText = Gecko::Exports::Trackmania::ReadGameWString(*(const CFastStringInt*)Value);
		Copy.OriginalWideText = Copy.WideText;
		Gen->SetReturnAddress(&Copy.WideText);
	}

	static void StackIndexFn(asIScriptGeneric* Gen)
	{
		Gen->SetReturnDWord((asDWORD)StackIndex((CMwStack*)Gen->GetObject()));
	}

	static void StackCountFn(asIScriptGeneric* Gen)
	{
		Gen->SetReturnDWord((asDWORD)StackCount((CMwStack*)Gen->GetObject()));
	}

	/*
	!CompatMeta
	for     Global
	with    bool& CurrentBool(int offset = 0)
	with    CMwNod@& CurrentNod(int offset = 0)
	with    int& CurrentEnum(int offset = 0)
	with    iso4& CurrentIso4(int offset = 0)
	with    vec2& CurrentVec2(int offset = 0)
	with    vec3& CurrentVec3(int offset = 0)
	with    int2& CurrentInt2(int offset = 0)
	with    int3& CurrentInt3(int offset = 0)
	with    nat3& CurrentNat3(int offset = 0)
	with    int& CurrentInt(int offset = 0)
	with    uint& CurrentUint(int offset = 0)
	with    float& CurrentFloat(int offset = 0)
	with    MwId& CurrentId(int offset = 0)
	with    MwFastBuffer<bool>& CurrentBufferBool(int offset = 0)
	with    MwFastBuffer<CMwNod@>& CurrentBufferNod(int offset = 0)
	with    MwFastBuffer<int>& CurrentBufferEnum(int offset = 0)
	with    MwFastBuffer<iso4>& CurrentBufferIso4(int offset = 0)
	with    MwFastBuffer<vec2>& CurrentBufferVec2(int offset = 0)
	with    MwFastBuffer<vec3>& CurrentBufferVec3(int offset = 0)
	with    MwFastBuffer<int2>& CurrentBufferInt2(int offset = 0)
	with    MwFastBuffer<int3>& CurrentBufferInt3(int offset = 0)
	with    MwFastBuffer<nat3>& CurrentBufferNat3(int offset = 0)
	with    MwFastBuffer<int>& CurrentBufferInt(int offset = 0)
	with    MwFastBuffer<uint>& CurrentBufferUint(int offset = 0)
	with    MwFastBuffer<float>& CurrentBufferFloat(int offset = 0)
	with    MwFastBuffer<string>& CurrentBufferString(int offset = 0)
	with    MwFastBuffer<wstring>& CurrentBufferWString(int offset = 0)
	with    MwFastBuffer<MwId>& CurrentBufferId(int offset = 0)
	with    int Index()
	with    int Count()
	being   method
	of      CMwStack
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	/*
	!CompatMeta
	for     Global
	with    string& CurrentString(int offset = 0)
	with    wstring& CurrentWString(int offset = 0)
	being   method
	of      CMwStack
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	STACK_METHOD("bool& CurrentBool(int offset = 0)", StackReference);
	STACK_METHOD("CMwNod@& CurrentNod(int offset = 0)", StackReference);
	STACK_METHOD("int& CurrentEnum(int offset = 0)", StackReference);
	STACK_METHOD("iso4& CurrentIso4(int offset = 0)", StackReference);
	STACK_METHOD("vec2& CurrentVec2(int offset = 0)", StackReference);
	STACK_METHOD("vec3& CurrentVec3(int offset = 0)", StackReference);
	STACK_METHOD("int2& CurrentInt2(int offset = 0)", StackReference);
	STACK_METHOD("int3& CurrentInt3(int offset = 0)", StackReference);
	STACK_METHOD("nat3& CurrentNat3(int offset = 0)", StackReference);
	STACK_METHOD("int& CurrentInt(int offset = 0)", StackReference);
	STACK_METHOD("uint& CurrentUint(int offset = 0)", StackReference);
	STACK_METHOD("float& CurrentFloat(int offset = 0)", StackReference);
	STACK_METHOD("string& CurrentString(int offset = 0)", StackString);
	STACK_METHOD("wstring& CurrentWString(int offset = 0)", StackWString);
	STACK_METHOD("MwId& CurrentId(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<bool>& CurrentBufferBool(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<CMwNod@>& CurrentBufferNod(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<int>& CurrentBufferEnum(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<iso4>& CurrentBufferIso4(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<vec2>& CurrentBufferVec2(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<vec3>& CurrentBufferVec3(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<int2>& CurrentBufferInt2(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<int3>& CurrentBufferInt3(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<nat3>& CurrentBufferNat3(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<int>& CurrentBufferInt(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<uint>& CurrentBufferUint(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<float>& CurrentBufferFloat(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<string>& CurrentBufferString(int offset = 0)", StackReference);
	STACK_METHOD("MwFastBuffer<MwId>& CurrentBufferId(int offset = 0)", StackReference);
	STACK_METHOD("int Index()", StackIndexFn);
	STACK_METHOD("int Count()", StackCountFn);

	static void StackConstruct(CMwStack* Self)
	{
#ifdef X64
		new (Self) CMwStack{};
#else
		new (Self) CMwStack();
#endif
	}

	static void StackCopy(const CMwStack& Other, CMwStack* Self)
	{
#ifdef X64
		new (Self) CMwStack(Other);
#else
		new (Self) CMwStack();
		if (Other.Size and Other.Items and Other.Types)
		{
			Self->Items = (void**)malloc(Other.Size * sizeof(void*));
			Self->Types = (CMwStack::ItemType*)malloc(Other.Size * sizeof(CMwStack::ItemType));
			if (Self->Items and Self->Types)
			{
				memcpy(Self->Items, Other.Items, Other.Size * sizeof(void*));
				memcpy(Self->Types, Other.Types, Other.Size * sizeof(CMwStack::ItemType));
				Self->Size = Other.Size;
				Self->Capacity = Other.Size;
				Self->CurrentPos = Other.CurrentPos;
			}
		}
#endif
	}

	static void StackDestruct(CMwStack* Self)
	{
		Self->~CMwStack();
	}

	/*
	!CompatMeta
	for     Global
	with    CMwStack()
	with    CMwStack(const CMwStack&in)
	with    ~CMwStack()
	being   behavior
	of      CMwStack
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "", "CMwStack", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(StackConstruct), asCALL_CDECL_OBJLAST);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "", "CMwStack", asBEHAVE_CONSTRUCT, "void f(const CMwStack&in)", asFUNCTION(StackCopy), asCALL_CDECL_OBJLAST);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "", "CMwStack", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(StackDestruct), asCALL_CDECL_OBJLAST);

	static Script* ScriptOfModule(std::string_view Module)
	{
		if (!TheScriptManager) return nullptr;
		for (Script& Candidate : TheScriptManager->AllScripts())
		{
			if (std::string_view((const char*)Candidate.Name.data(), Candidate.Name.size()) == Module) return &Candidate;
		}
		return nullptr;
	}

	static InterceptedProc* FindIntercepted(CMwStack* Stack)
	{
		for (int Idx = 0; Idx < (int)Stack->Size; Idx++)
		{
			CMwStack::Item* Item = StackItemAt(Stack, Idx);
			if (!Item or Item->Type != CMwStack::ITEM_MEMBER) continue;
			auto Found = s_Intercepted.find((CMwMemberInfo*)Item->Value);
			if (Found != s_Intercepted.end()) return &Found->second;
		}
		return nullptr;
	}

	static bool RunInterceptors(InterceptedProc& Target, CMwNod* Nod, CMwStack* Stack)
	{
		std::vector<Interceptor> Interceptors = Target.Interceptors;
		bool Allowed = true;
		for (const Interceptor& Entry : Interceptors)
		{
			Script* Owner = ScriptOfModule(Entry.Module);
			if (!Owner or !Owner->Enabled) continue;

			bool Result = true;
			bool Ex = Entry.Ex;
			size_t Copies = s_StringCopies.size();
			s_InterceptDepth++;
			TheScriptManager->CallFunction(*Owner, Entry.Function, CallbackType::Main, [Stack, Nod, Ex](asIScriptContext* Ctx)
			{
				Ctx->SetArgAddress(0, Stack);
				if (Ex) Ctx->SetArgObject(1, Nod);
			}, &Result);
			s_InterceptDepth--;
			WriteBackStrings(Copies);
			if (!Result) Allowed = false;
		}
		return Allowed;
	}

#ifdef X64
	static uint32_t ProcThunk(CMwNod* Nod, CMwStack* Stack)
	{
		InterceptedProc* Target = FindIntercepted(Stack);
		if (!Target) return 2;
		CMwMemberInfoProc::ProcFn Original = Target->Originals[0] ? Target->Originals[0] : Target->Originals[1];
		if (!RunInterceptors(*Target, Nod, Stack)) return 0;
		return Original ? Original(Nod, Stack) : 2;
	}
#else
	static void __fastcall ProcThunk(CMwNod* Nod, void*, CMwStack* Stack)
	{
		InterceptedProc* Target = FindIntercepted(Stack);
		if (!Target) return;
		CMwMemberInfoProc::ProcFn Original = Target->Originals[0];
		if (!RunInterceptors(*Target, Nod, Stack)) return;
		if (Original) Original(Nod, Stack);
	}
#endif

	static void WriteSlot(CMwMemberInfoProc::ProcFn* Slot, CMwMemberInfoProc::ProcFn Value)
	{
		DWORD Old = 0;
		if (!VirtualProtect(Slot, sizeof(*Slot), PAGE_READWRITE, &Old)) return;
		*Slot = Value;
		VirtualProtect(Slot, sizeof(*Slot), Old, &Old);
	}

	static void Restore(InterceptedProc& Target)
	{
		for (size_t Idx = 0; Idx < 2; Idx++)
		{
			if (Target.Slots[Idx]) WriteSlot(Target.Slots[Idx], Target.Originals[Idx]);
		}
		for (Interceptor& Entry : Target.Interceptors) Entry.Function->Release();
		Target.Interceptors.clear();
	}

	static CMwMemberInfoProc* FindProc(const std::string& ClassName, const std::string& ProcName)
	{
		auto Class = ClassNameToInfo.find(ClassName);
		if (Class == ClassNameToInfo.end())
		{
			Throw(std::format("There's no class named {}", ClassName));
			return nullptr;
		}

		for (CMwClassInfo* Info = Class->second; Info; Info = Info->ParentClassInfo)
		{
			for (CMwMemberInfo* Member : *Info)
			{
				if (!Member or Member->GetType() != CMwMemberInfo::PROC or !Member->MemberName) continue;
				if (ProcName == Member->MemberName or ProcName == Member->GetName()) return (CMwMemberInfoProc*)Member;
			}
		}

		Throw(std::format("{} has no PROC named {}", ClassName, ProcName));
		return nullptr;
	}

	static std::string CallingModule()
	{
		asIScriptContext* Ctx = asGetActiveContext();
		asIScriptFunction* Function = Ctx ? Ctx->GetFunction(0) : nullptr;
		const char* Module = Function ? Function->GetModuleName() : nullptr;
		return Module ? Module : "";
	}

	static void AddInterceptor(asIScriptGeneric* Gen, bool Ex)
	{
		const std::string& ClassName = *(const std::string*)Gen->GetArgObject(0);
		const std::string& ProcName = *(const std::string*)Gen->GetArgObject(1);
		auto Function = (asIScriptFunction*)Gen->GetArgObject(2);
		if (!Function)
		{
			Throw("The intercept function is null");
			return;
		}

		CMwMemberInfoProc* Proc = FindProc(ClassName, ProcName);
		if (!Proc) return;

		InterceptedProc& Target = s_Intercepted[Proc];
		if (!Target.Proc)
		{
			Target.Proc = Proc;
#ifdef X64
			Target.Slots[0] = &Proc->MethodItself;
			Target.Slots[1] = &Proc->MethodAlt;
			Target.Originals[0] = Proc->MethodItself;
			Target.Originals[1] = Proc->MethodAlt;
			if (!Target.Originals[0] and !Target.Originals[1])
#else
			Target.Slots[0] = Proc->GetMethodSlot();
			Target.Originals[0] = Proc->GetMethod();
			if (!Target.Originals[0])
#endif
			{
				s_Intercepted.erase(Proc);
				Throw(std::format("{}.{} is a virtual PROC, which can't be intercepted", ClassName, ProcName));
				return;
			}
			for (size_t Idx = 0; Idx < 2; Idx++)
			{
				if (Target.Slots[Idx] and Target.Originals[Idx]) WriteSlot(Target.Slots[Idx], (CMwMemberInfoProc::ProcFn)(uintptr_t)&ProcThunk);
			}
		}

		Function->AddRef();
		Target.Interceptors.push_back(Interceptor{ Function, Ex, CallingModule() });
	}

	static void InterceptProc(asIScriptGeneric* Gen) { AddInterceptor(Gen, false); }
	static void InterceptProcEx(asIScriptGeneric* Gen) { AddInterceptor(Gen, true); }

	static void ResetInterceptor(asIScriptGeneric* Gen, bool WithFunction)
	{
		const std::string& ClassName = *(const std::string*)Gen->GetArgObject(0);
		const std::string& ProcName = *(const std::string*)Gen->GetArgObject(1);
		asIScriptFunction* Function = WithFunction ? (asIScriptFunction*)Gen->GetArgObject(2) : nullptr;

		CMwMemberInfoProc* Proc = FindProc(ClassName, ProcName);
		if (!Proc) return;
		auto Found = s_Intercepted.find(Proc);
		if (Found == s_Intercepted.end()) return;

		std::string Module = CallingModule();
		InterceptedProc& Target = Found->second;
		std::erase_if(Target.Interceptors, [&](Interceptor& Entry)
		{
			bool Matches = WithFunction ? Entry.Function == Function : Entry.Module == Module;
			if (Matches) Entry.Function->Release();
			return Matches;
		});

		if (Target.Interceptors.empty())
		{
			Restore(Target);
			s_Intercepted.erase(Found);
		}
	}

	static void ResetInterceptProc(asIScriptGeneric* Gen) { ResetInterceptor(Gen, false); }
	static void ResetInterceptProcWith(asIScriptGeneric* Gen) { ResetInterceptor(Gen, true); }

	/*
	!CompatMeta
	for     Dev
	with    bool ProcIntercept(CMwStack&in)
	with    bool ProcInterceptEx(CMwStack&in, CMwNod@)
	being   funcdef
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	/*
	!CompatMeta
	for     Dev
	with    void InterceptProc(const string&in className, const string&in procName, ProcIntercept@ func)
	with    void InterceptProc(const string&in className, const string&in procName, ProcInterceptEx@ func)
	with    void ResetInterceptProc(const string&in className, const string&in procName)
	with    void ResetInterceptProc(const string&in className, const string&in procName, ProcIntercept@ func)
	with    void ResetInterceptProc(const string&in className, const string&in procName, ProcInterceptEx@ func)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	INTERCEPT_FN("void InterceptProc(const string&in className, const string&in procName, ProcIntercept@ func)", InterceptProc);
	INTERCEPT_FN("void InterceptProc(const string&in className, const string&in procName, ProcInterceptEx@ func)", InterceptProcEx);
	INTERCEPT_FN("void ResetInterceptProc(const string&in className, const string&in procName)", ResetInterceptProc);
	INTERCEPT_FN("void ResetInterceptProc(const string&in className, const string&in procName, ProcIntercept@ func)", ResetInterceptProcWith);
	INTERCEPT_FN("void ResetInterceptProc(const string&in className, const string&in procName, ProcInterceptEx@ func)", ResetInterceptProcWith);

	void RemoveProcIntercepts(std::string_view ModuleName)
	{
		for (auto It = s_Intercepted.begin(); It != s_Intercepted.end();)
		{
			InterceptedProc& Target = It->second;
			std::erase_if(Target.Interceptors, [&](Interceptor& Entry)
			{
				if (Entry.Module != ModuleName) return false;
				Entry.Function->Release();
				return true;
			});
			if (Target.Interceptors.empty())
			{
				Restore(Target);
				It = s_Intercepted.erase(It);
			}
			else
			{
				++It;
			}
		}
	}

	void RemoveAllProcIntercepts()
	{
		for (auto& [Proc, Target] : s_Intercepted) Restore(Target);
		s_Intercepted.clear();
	}

	void RegisterProcIntercepts(asIScriptEngine* Engine)
	{
		Engine->RegisterObjectType("CMwStack", sizeof(CMwStack), asOBJ_VALUE | asOBJ_APP_CLASS_CDK);
		Engine->SetDefaultNamespace("Dev");
		Engine->RegisterFuncdef("bool ProcIntercept(CMwStack&in)");
		Engine->RegisterFuncdef("bool ProcInterceptEx(CMwStack&in, CMwNod@)");
		Engine->SetDefaultNamespace("");
		RegisterAll(Engine, s_Exports);
		if (!IsGame(EGame::Trackmania1))
		{
			Engine->RegisterObjectMethod("CMwStack", "MwFastBuffer<wstring>& CurrentBufferWString(int offset = 0)", asFUNCTION(StackReference), asCALL_GENERIC);
		}
	}
}
