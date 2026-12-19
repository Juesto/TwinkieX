// Precompiled Headers.
#include "pch.h"

// Various type definitions for Trackmania
#include <Trackmania/TMTypes.h>

CMwMemberInfo** CMwClassInfo::begin()
{
	return this->GetMembers();
}

CMwMemberInfo** CMwClassInfo::end()
{
	return this->GetMembers() + this->GetMembersAmount();
}

CMwMemberInfo** CMwClassInfo::begin() const
{
	return this->GetMembers();
}

CMwMemberInfo** CMwClassInfo::end() const
{
	return this->GetMembers() + this->GetMembersAmount();
}

std::string CMwClassInfo::GetName() const
{
	std::string TheClassName = this->ClassName;

	for (size_t Pos; (Pos = TheClassName.find("::")) != std::string::npos;)
		TheClassName.replace(Pos, 2, "_");

	if (TheClassName.empty()) return std::format("__{:08X}", this->ClassID);
	else return TheClassName;
}

std::string CMwMemberInfo::GetName() const
{
	std::string TheMemberName = this->MemberName;

	for (size_t Pos; (Pos = TheMemberName.find("::")) != std::string::npos;)
		TheMemberName.replace(Pos, 2, "_");
	for (char& Char : TheMemberName)
		if (!std::isalnum((unsigned char)Char) && Char != '_') Char = '_';
	if (!TheMemberName.empty() && std::isdigit((unsigned char)TheMemberName[0]))
		TheMemberName.insert(0, "_");

	if (TheMemberName.empty()) return std::format("__{:08X}", this->MemberID);
	else return TheMemberName;
}

#ifdef X86
static_assert(sizeof(CMwMemberInfo) == sizeof(TMU::CMwMemberInfo) and sizeof(CMwMemberInfo) == sizeof(TMO::CMwMemberInfo) and sizeof(CMwMemberInfo) == sizeof(TM1::CMwMemberInfo));
static_assert(offsetof(CMwMemberInfo, MemberFlags2) == offsetof(TMO::CMwMemberInfo, MemberFlags2) and offsetof(CMwMemberInfo, MemberFlags2) == offsetof(TM1::CMwMemberInfo, MemberFlags2));
static_assert(offsetof(CMwClassInfo, NextClassInfo) == offsetof(TMO::CMwClassInfo, NextClassInfo) and offsetof(CMwClassInfo, NextClassInfo) == offsetof(TM1::CMwClassInfo, NextClassInfo));
static_assert(sizeof(CFastString) >= sizeof(TM1::CFastString) and sizeof(CFastString) >= sizeof(TMO::CFastString));
static_assert(sizeof(CFastStringInt) >= sizeof(TM1::CFastStringInt) and sizeof(CFastStringInt) >= sizeof(TMO::CFastStringInt));

const wchar_t* CFastStringInt::GetCStr() const
{
	return IsGame(EGame::Trackmania1) ? nullptr : ((const TMU::CFastStringInt*)this)->CStr;
}

uint32_t CFastStringInt::GetLength() const
{
	return IsGame(EGame::Trackmania1) ? 0 : ((const TMU::CFastStringInt*)this)->Count;
}

void CFastStringInt::Set(wchar_t* Str, uint32_t Length)
{
	if (IsGame(EGame::Trackmania1)) return;
	auto Layout = (TMU::CFastStringInt*)this;
	Layout->CStr = Str;
	Layout->Count = Length;
}

size_t CFastStringInt::GetSize()
{
	WITH_GAME_TYPES(return sizeof(G::CFastStringInt);)
}

const char* CFastString::GetCStr() const
{
	WITH_GAME_TYPES(return ((const G::CFastString*)this)->CStr;)
}

uint32_t CFastString::GetLength() const
{
	if (IsGame(EGame::Trackmania1))
	{
		auto Layout = (const TM1::CFastString*)this;
		return Layout->Count ? Layout->Count - 1 : 0;
	}
	return ((const TMU::CFastString*)this)->Count;
}

void CFastString::Set(char* Str, uint32_t Length)
{
	if (IsGame(EGame::Trackmania1))
	{
		auto Layout = (TM1::CFastString*)this;
		Layout->CStr = Str;
		Layout->Count = Length + 1;
		return;
	}
	auto Layout = (TMU::CFastString*)this;
	Layout->CStr = Str;
	Layout->Count = Length;
}

size_t CFastString::GetSize()
{
	WITH_GAME_TYPES(return sizeof(G::CFastString);)
}

CMwMemberInfo::EType CMwMemberInfo::GetTypeFromGame(uint32_t TypeInGame)
{
	WITH_GAME_TYPES(
		uint32_t Type = TypeInGame;
		if (TypeInGame >= (uint32_t)G::CMwMemberInfo::NATURAL) Type = TypeInGame + (uint32_t)NATURAL - (uint32_t)G::CMwMemberInfo::NATURAL;
		if (TypeInGame >= (uint32_t)G::CMwMemberInfo::VEC2) Type = TypeInGame + (uint32_t)VEC2 - (uint32_t)G::CMwMemberInfo::VEC2;
		return (EType)Type;
	)
}

CMwMemberInfo::EType CMwMemberInfo::GetType() const
{
	return GetTypeFromGame(GameType);
}

ActionFn CMwClassInfo::GetCtorFn() const
{
	WITH_GAME_TYPES(return ((const G::CMwClassInfo*)this)->CtorFn;)
}

CMwMemberInfo** CMwClassInfo::GetMembers() const
{
	WITH_GAME_TYPES(return (CMwMemberInfo**)((const G::CMwClassInfo*)this)->Members;)
}

uint32_t CMwClassInfo::GetMembersAmount() const
{
	WITH_GAME_TYPES(return ((const G::CMwClassInfo*)this)->MembersAmount;)
}

CMwClassInfo* CMwMemberInfoClass::GetClassInfo() const
{
	WITH_GAME_TYPES(return (CMwClassInfo*)((const G::CMwMemberInfoClass*)this)->ClassInfo;)
}

CMwClassInfo* CMwMemberInfoClassArray::GetArrayClassInfo() const
{
	WITH_GAME_TYPES(return (CMwClassInfo*)((const G::CMwMemberInfoClassArray*)this)->ArrayClassInfo;)
}

const char* CMwMemberInfoClassArray::GetElementNameSingular() const
{
	if (IsGame(EGame::TrackmaniaUnited)) return nullptr;
	if (IsGame(EGame::Trackmania1)) return ((const TM1::CMwMemberInfoClassArray*)this)->ElementNameSingular;
	return ((const TMO::CMwMemberInfoClassArray*)this)->ElementNameSingular;
}

CMwMemberInfoProc::ProcFn CMwMemberInfoProc::GetMethod() const
{
	WITH_GAME_TYPES(return ((const G::CMwMemberInfoProc*)this)->Method;)
}

CMwMemberInfoProc::ProcFn* CMwMemberInfoProc::GetMethodSlot()
{
	WITH_GAME_TYPES(return &((G::CMwMemberInfoProc*)this)->Method;)
}

uint32_t CMwMemberInfoProc::GetFlags() const
{
	if (IsGame(EGame::TrackmaniaUnited)) return MemberFlags;
	if (IsGame(EGame::Trackmania1)) return ((const TM1::CMwMemberInfoProc*)this)->ProcFlags;
	return ((const TMO::CMwMemberInfoProc*)this)->ProcFlags;
}

std::vector<CMwMemberInfoProc::Param> CMwMemberInfoProc::GetParams() const
{
	WITH_GAME_TYPES(
		auto Layout = (const G::CMwMemberInfoProc*)this;
		std::vector<Param> OutParams;
		for (size_t ParamIdx = 0; ParamIdx < Layout->ParamCount; ParamIdx++)
		{
			uint32_t ParamType = Layout->Params[ParamIdx];
			Type::EKind Kind = ParamType < 0x1001000 ? Type::VALUE : (ParamType & 0xFFF) ? Type::ENUM : Type::CLASS;
			uint32_t Info = Kind == Type::VALUE ? (uint32_t)GetTypeFromGame(ParamType) : ParamType;
			OutParams.push_back(Param{ Type{ Kind, Info }, Layout->ParamNames[ParamIdx], Layout->ParamFlags[ParamIdx] });
		}
		return OutParams;
	)
}
#endif
