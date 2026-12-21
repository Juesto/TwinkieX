
#include "pch.h"
#include "Reflection.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/Exports/Trackmania/Trackmania.h>
#include <Twinkie/Twinkie.h>
#include <Twinkie/TwinkUi/TwinkUi.h>
#include <Modules/NodExplorerModule/NodExplorerModule.h>
#include <ModuleApi/Reflection.h>

namespace Gecko::Exports::Reflection
{
	using Gecko::Exports::Trackmania::ClassIDToInfo;
	using Gecko::Exports::Trackmania::ClassNameToInfo;

	static std::vector<GeckoExport> s_Exports;
#define REFLECTION_FN(Decl_, Fn_)                     GECKO_EXPORT_FN(s_Exports, "Reflection", Decl_, Fn_)
#define REFLECTION_METHOD(Class_, Decl_, Ptr_, Conv_) GECKO_EXPORT_METHOD(s_Exports, "Reflection", Class_, Decl_, Ptr_, Conv_)
#define REFLECTION_PROP(Class_, Decl_, Offset_)       GECKO_EXPORT_PROP(s_Exports, "Reflection", Class_, Decl_, Offset_)

	// MwMemberInfo
	/*
	!CompatMeta
	for     Reflection
	with    uint ID
	as      const uint ID
	being   prop
	of      MwMemberInfo
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	REFLECTION_PROP("MwMemberInfo", "const uint ID", asOFFSET(CMwMemberInfo, MemberID));
	/*
	!CompatMeta
	for     Reflection
	with    uint16 Offset
	as      const uint16 Offset
	being   prop
	of      MwMemberInfo
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	REFLECTION_PROP("MwMemberInfo", "const uint16 Offset", asOFFSET(CMwMemberInfo, MemberOffset));

	/*
	!CompatMeta
	for     Reflection
	with    const string get_Name() const
	as      string get_Name() const
	being   method
	of      MwMemberInfo
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string Reflection_MwMemberInfo_get_Name(CMwMemberInfo* Member)
	{
		return Member->MemberName ? Member->MemberName : "";
	}
	REFLECTION_METHOD("MwMemberInfo", "string get_Name() const property", asFUNCTION(Reflection_MwMemberInfo_get_Name), asCALL_CDECL_OBJFIRST);

	/*
	!CompatMeta
	for     Reflection
	with    const string get_NameDescriptive() const
	as      string get_NameDescriptive() const
	being   method
	of      MwMemberInfo
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string Reflection_MwMemberInfo_get_NameDescriptive(CMwMemberInfo* Member)
	{
#ifdef X86
		if (!IsGame(EGame::TrackmaniaUnited))
		{
			auto Descriptive = (uintptr_t)Member->MemberFlags2;
			if (Descriptive and TwinkTrackmania::IsReadable(Descriptive, 1))
			{
				std::string_view Text((const char*)Descriptive, strnlen((const char*)Descriptive, 256));
				if (!Text.empty() and Text.size() < 256 and TwinkTrackmania::IsReadable(Descriptive, Text.size() + 1)) return std::string(Text);
			}
		}
#endif
		return Reflection_MwMemberInfo_get_Name(Member);
	}
	REFLECTION_METHOD("MwMemberInfo", "string get_NameDescriptive() const property", asFUNCTION(Reflection_MwMemberInfo_get_NameDescriptive), asCALL_CDECL_OBJFIRST);

	// MwClassInfo

	/*
	!CompatMeta
	for     Reflection
	with    uint ID
	as      uint ID
	being   prop
	of      MwClassInfo
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	REFLECTION_PROP("MwClassInfo", "const uint ID", asOFFSET(CMwClassInfo, ClassID));

	/*
	!CompatMeta
	for     Reflection
	with    const Reflection::MwClassInfo@ BaseType
	as      const Reflection::MwClassInfo@ BaseType
	being   prop
	of      MwClassInfo
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	REFLECTION_PROP("MwClassInfo", "const MwClassInfo@ BaseType", asOFFSET(CMwClassInfo, ParentClassInfo));

	/*
	!CompatMeta
	for     Reflection
	with    const string get_Name() const
	as      string get_Name() const
	being   method
	of      MwClassInfo
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	REFLECTION_METHOD("MwClassInfo", "string get_Name() const property", asMETHOD(CMwClassInfo, GetName), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Reflection
	with    const string get_UserName() const
	as      string get_UserName() const
	being   method
	of      MwClassInfo
	declare deleted
	reason  No game has user-facing class names: classes are registered with only their C++ name, so this is the class's name
	since   v1.0.0
	!CompatMeta
	*/
	REFLECTION_METHOD("MwClassInfo", "string get_UserName() const property", asMETHOD(CMwClassInfo, GetName), asCALL_THISCALL);
#ifdef X64
	/*
	!CompatMeta
	for     Reflection
	with    uint Size
	as      uint Size
	being   prop
	of      MwClassInfo
	declare full
	since   v0.1.0
	games   TMCN
	!CompatMeta
	*/
	REFLECTION_PROP("MwClassInfo", "const uint Size", asOFFSET(CMwClassInfo, Size));
#endif

	static CMwMemberInfo* FindMember(CMwClassInfo* ClassInfo, const std::string& Name)
	{
		for (CMwClassInfo* Class = ClassInfo; Class; Class = Class->ParentClassInfo)
		{
			for (auto& Member : *Class)
			{
				if (Member->GetName() == Name) return Member;
			}
		}
		return nullptr;
	}

	/*
	!CompatMeta
	for     Reflection
	with    const Reflection::MwMemberInfo@ GetMember(const string&in name) const
	being   method
	of      MwClassInfo
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	void Reflection_MwClassInfo_GetMember(asIScriptGeneric* Script)
	{
		CMwClassInfo* ClassInfo = (CMwClassInfo*)Script->GetObject();
		const std::string& Name = *(const std::string*)Script->GetArgObject(0);
		Script->SetReturnAddress(FindMember(ClassInfo, Name));
	}
	REFLECTION_METHOD("MwClassInfo", "const MwMemberInfo@ GetMember(const string&in name) const", asFUNCTION(Reflection_MwClassInfo_GetMember), asCALL_GENERIC);

	static std::vector<CMwMemberInfo*> MembersOf(CMwClassInfo* ClassInfo)
	{
		std::vector<CMwMemberInfo*> Members;
		if (!ClassInfo->GetMembers()) return Members;
		for (auto& Member : *ClassInfo) Members.push_back(Member);
		return Members;
	}

	/*
	!CompatMeta
	for     Reflection
	with    const Reflection::MwMemberInfo@[]@ get_Members() const
	being   method
	of      MwClassInfo
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	void Reflection_MwClassInfo_get_Members(asIScriptGeneric* Script)
	{
		asIScriptEngine* Engine = Script->GetEngine();
		CMwClassInfo* ClassInfo = (CMwClassInfo*)Script->GetObject();

		asIScriptFunction* Function = Script->GetFunction();

		asITypeInfo* ArrayType = Engine->GetTypeInfoById(Function->GetReturnTypeId());

		std::vector<CMwMemberInfo*> Members = MembersOf(ClassInfo);
		CScriptArray* Array = CScriptArray::Create(ArrayType, (asUINT)Members.size());

		for (asUINT Idx = 0; Idx < (asUINT)Members.size(); Idx++)
		{
			Array->SetValue(Idx, &Members[Idx]);
		}

		Script->SetReturnObject(Array);
		Array->Release();
	}
	REFLECTION_METHOD("MwClassInfo", "const MwMemberInfo@[]@ get_Members() const property", asFUNCTION(Reflection_MwClassInfo_get_Members), asCALL_GENERIC);

#ifdef X64
	/*
	!CompatMeta
	for     Reflection
	with    const string get_FileExtension() const
	as      string get_FileExtension() const
	being   method
	of      MwClassInfo
	declare full
	since   v0.1.0
	games   TMCN
	!CompatMeta
	*/
	std::string Reflection_MwClassInfo_get_FileExtension(CMwClassInfo* Class)
	{
		return Class->FileExtName ? Class->FileExtName : "";
	}
	REFLECTION_METHOD("MwClassInfo", "string get_FileExtension() const property", asFUNCTION(Reflection_MwClassInfo_get_FileExtension), asCALL_CDECL_OBJFIRST);

	/*
	!CompatMeta
	for     Reflection
	with    const string get_Description() const
	as      string get_Description() const
	being   method
	of      MwClassInfo
	declare full
	since   v0.1.0
	games   TMCN
	!CompatMeta
	*/
	std::string Reflection_MwClassInfo_get_Description(CMwClassInfo* Class)
	{
		if (Class->Description)
		{
			if (*Class->Description)
			{
				return *Class->Description;
			}
			return "";
		}
		else
		{
			return "";
		}
	}
	REFLECTION_METHOD("MwClassInfo", "string get_Description() const property", asFUNCTION(Reflection_MwClassInfo_get_Description), asCALL_CDECL_OBJFIRST);
#endif

	/*
	!CompatMeta
	for     Reflection
	with    const MwClassInfo@ GetType(uint id)
	as      const MwClassInfo@ GetType(uint id)
	being   function
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	CMwClassInfo* Reflection_GetType_ById(uint32_t id)
	{
		return ClassIDToInfo[id];
	}
	REFLECTION_FN("const MwClassInfo@ GetType(uint id)", Reflection_GetType_ById);

	/*
	!CompatMeta
	for     Reflection
	with    const MwClassInfo@ GetType(const string&in name)
	as      const MwClassInfo@ GetType(const string&in name)
	being   function
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	CMwClassInfo* Reflection_GetType_ByName(const std::string& name)
	{
		return ClassNameToInfo[name];
	}
	REFLECTION_FN("const MwClassInfo@ GetType(const string&in name)", Reflection_GetType_ByName);

	/*
	!CompatMeta
	for     Reflection
	with    const MwClassInfo@ TypeOf(CMwNod@ nod)
	as      const MwClassInfo@ TypeOf(CMwNod@ nod)
	being   function
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	CMwClassInfo* Reflection_TypeOf(CMwNod* nod)
	{
		return nod ? nod->MwGetClassInfo() : nullptr;
	}
	REFLECTION_FN("const MwClassInfo@ TypeOf(CMwNod@ nod)", Reflection_TypeOf);

	/*
	!CompatMeta
	for     Reflection
	with    int GetRefCount(CMwNod@ nod)
	as      int GetRefCount(CMwNod@ nod)
	being   function
	declare full
	since   v0.1.0
	!CompatMeta
	*/
	int Reflection_GetRefCount(CMwNod* nod)
	{
		return nod ? ReadAddr(int32_t, (uintptr_t)nod + O_M_CMWNOD_REFCOUNT) : 0;
	}
	REFLECTION_FN("int GetRefCount(CMwNod@ nod)", Reflection_GetRefCount);

	/*
	!CompatMeta
	for     Global
	with    void ExploreNod(CMwNod@)
	with    void ExploreNod(const string&in name, CMwNod@)
	with    void ExploreNod(const string&in name, const ?&in, const Reflection::MwClassInfo@ classInfo)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static NodExplorerModule* FindNodExplorer()
	{
		if (not TwinkUiState::UiMgr) return nullptr;
		for (IModule* Module : TwinkUiState::UiMgr->Modules)
		{
			if (Module and std::string_view(Module->ID) == "NodExplorerModule") return static_cast<NodExplorerModule*>(Module);
		}
		return nullptr;
	}

	static void ExploreObject(const std::string& TabName, CMwNod* Object, CMwClassInfo* ClassInfo)
	{
		NodExplorerModule* Explorer = FindNodExplorer();
		if (not Explorer) return;
		Explorer->Explore(TabName, Object, ClassInfo);
	}

	static void Explore(const std::string* Name, void* Ref, int TypeId, CMwClassInfo* ClassInfo)
	{
		asIScriptContext* Ctx = asGetActiveContext();
		void* Object = Ref and (TypeId & asTYPEID_OBJHANDLE) ? *(void**)Ref : Ref;
		if (not Object)
		{
			if (Ctx) Ctx->SetException("Can't explore a null nod");
			return;
		}

		asITypeInfo* Type = Ctx ? Ctx->GetEngine()->GetTypeInfoById(TypeId) : nullptr;
		if (not ClassInfo and (not Type or not Trackmania::ClassNameToInfo.contains(Type->GetName())))
		{
			if (Ctx) Ctx->SetException("ExploreNod needs a nod, or a class info for anything else");
			return;
		}

		std::string TabName = Name ? *Name : Type ? Type->GetName() : "Nod";
		ExploreObject(TabName, (CMwNod*)Object, ClassInfo);
	}

	static void ExploreNod(void* Ref, int TypeId) { Explore(nullptr, Ref, TypeId, nullptr); }
	GECKO_EXPORT_FN(s_Exports, "", "void ExploreNod(const ?&in)", ExploreNod);

	static void ExploreNodNamed(const std::string& Name, void* Ref, int TypeId) { Explore(&Name, Ref, TypeId, nullptr); }
	GECKO_EXPORT_FN(s_Exports, "", "void ExploreNod(const string&in name, const ?&in)", ExploreNodNamed);

	static void ExploreNodClass(const std::string& Name, void* Ref, int TypeId, CMwClassInfo* ClassInfo)
	{
		if (not ClassInfo)
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException("ExploreNod needs a class info");
			return;
		}
		Explore(&Name, Ref, TypeId, ClassInfo);
	}
	GECKO_EXPORT_FN(s_Exports, "", "void ExploreNod(const string&in name, const ?&in, const Reflection::MwClassInfo@ classInfo)", ExploreNodClass);

	void Registrar(asIScriptEngine* Engine)
	{
		// Types have to exist before anything in s_Exports can reference them.
		Engine->SetDefaultNamespace("Reflection");
		Engine->RegisterObjectType("MwMemberInfo", 0, asOBJ_REF | asOBJ_NOCOUNT);
		Engine->RegisterObjectType("MwClassInfo", 0, asOBJ_REF | asOBJ_NOCOUNT);
		Engine->SetDefaultNamespace("");

		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX::Reflection
{
	namespace GR = Gecko::Exports::Reflection;

	uint32_t GetID(MwMemberInfo* Member) { return Member ? Member->MemberID : 0; }
	uint16_t GetOffset(MwMemberInfo* Member) { return Member ? (uint16_t)Member->MemberOffset : (uint16_t)0; }
	std::string GetName(MwMemberInfo* Member) { return Member ? GR::Reflection_MwMemberInfo_get_Name(Member) : std::string(); }
	std::string GetNameDescriptive(MwMemberInfo* Member) { return Member ? GR::Reflection_MwMemberInfo_get_NameDescriptive(Member) : std::string(); }

	uint32_t GetID(MwClassInfo* Class) { return Class ? Class->ClassID : 0; }
	MwClassInfo* GetBaseType(MwClassInfo* Class) { return Class ? Class->ParentClassInfo : nullptr; }
	std::string GetName(MwClassInfo* Class) { return Class ? Class->GetName() : std::string(); }

	uint32_t GetSize([[maybe_unused]] MwClassInfo* Class)
	{
#ifdef X64
		return Class ? Class->Size : 0;
#else
		return 0;
#endif
	}

	MwMemberInfo* GetMember(MwClassInfo* Class, const std::string& Name) { return Class ? GR::FindMember(Class, Name) : nullptr; }
	std::vector<MwMemberInfo*> GetMembers(MwClassInfo* Class) { return Class ? GR::MembersOf(Class) : std::vector<MwMemberInfo*>(); }

	std::string GetFileExtension([[maybe_unused]] MwClassInfo* Class)
	{
#ifdef X64
		return Class ? GR::Reflection_MwClassInfo_get_FileExtension(Class) : std::string();
#else
		return std::string();
#endif
	}

	std::string GetDescription([[maybe_unused]] MwClassInfo* Class)
	{
#ifdef X64
		return Class ? GR::Reflection_MwClassInfo_get_Description(Class) : std::string();
#else
		return std::string();
#endif
	}

	MwClassInfo* GetType(uint32_t Id)
	{
		auto Found = GR::ClassIDToInfo.find(Id);
		return Found != GR::ClassIDToInfo.end() ? Found->second : nullptr;
	}

	MwClassInfo* GetType(const std::string& Name)
	{
		auto Found = GR::ClassNameToInfo.find(Name);
		return Found != GR::ClassNameToInfo.end() ? Found->second : nullptr;
	}

	MwClassInfo* TypeOf(CMwNod* Nod) { return GR::Reflection_TypeOf(Nod); }
	int32_t GetRefCount(CMwNod* Nod) { return GR::Reflection_GetRefCount(Nod); }

	void ExploreNod(CMwNod* Nod)
	{
		if (not Nod) return;
		MwClassInfo* Class = TypeOf(Nod);
		GR::ExploreObject(Class ? Class->GetName() : std::string("Nod"), Nod, nullptr);
	}

	void ExploreNod(const std::string& Name, CMwNod* Nod)
	{
		if (Nod) GR::ExploreObject(Name, Nod, nullptr);
	}

	void ExploreNod(const std::string& Name, void* Object, MwClassInfo* ClassInfo)
	{
		if (Object and ClassInfo) GR::ExploreObject(Name, (CMwNod*)Object, ClassInfo);
	}
}
