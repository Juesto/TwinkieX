#pragma once
#include <Utils/Offsets.h>
#include <cstdint>
#include <string>
#include <vector>

class CMwNod;
struct CMwClassInfo;
struct CMwMemberInfo;

namespace TwinkieX::Reflection
{
	using MwClassInfo = CMwClassInfo;
	using MwMemberInfo = CMwMemberInfo;

	TWINKIEX_API uint32_t GetID(MwMemberInfo* Member);
	TWINKIEX_API uint16_t GetOffset(MwMemberInfo* Member);
	TWINKIEX_API std::string GetName(MwMemberInfo* Member);
	TWINKIEX_API std::string GetNameDescriptive(MwMemberInfo* Member);

	TWINKIEX_API uint32_t GetID(MwClassInfo* Class);
	TWINKIEX_API MwClassInfo* GetBaseType(MwClassInfo* Class);
	TWINKIEX_API std::string GetName(MwClassInfo* Class);
	TWINKIEX_API uint32_t GetSize(MwClassInfo* Class);
	TWINKIEX_API MwMemberInfo* GetMember(MwClassInfo* Class, const std::string& Name);
	TWINKIEX_API std::vector<MwMemberInfo*> GetMembers(MwClassInfo* Class);
	TWINKIEX_API std::string GetFileExtension(MwClassInfo* Class);
	TWINKIEX_API std::string GetDescription(MwClassInfo* Class);

	TWINKIEX_API MwClassInfo* GetType(uint32_t Id);
	TWINKIEX_API MwClassInfo* GetType(const std::string& Name);
	TWINKIEX_API MwClassInfo* TypeOf(CMwNod* Nod);
	TWINKIEX_API int32_t GetRefCount(CMwNod* Nod);

	TWINKIEX_API void ExploreNod(CMwNod* Nod);
	TWINKIEX_API void ExploreNod(const std::string& Name, CMwNod* Nod);
	TWINKIEX_API void ExploreNod(const std::string& Name, void* Object, MwClassInfo* ClassInfo);
}
