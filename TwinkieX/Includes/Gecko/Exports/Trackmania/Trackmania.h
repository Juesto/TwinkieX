#pragma once
#include "Trackmania/TMTypes.h"

namespace TwinkieX::Trackmania { struct ListView; }

namespace Gecko::Exports::Trackmania
{
	extern std::unordered_map<uint32_t, CMwClassInfo*> ClassIDToInfo;
	extern std::unordered_map<std::string, CMwClassInfo*> ClassNameToInfo;

	std::string ReadGameString(const CFastString& Str);
	bool AssignGameString(CFastString* Str, const std::string& Value);
	CMwNod* NodFromVarArg(asIScriptEngine* Engine, void* Ref, int TypeId);
	std::wstring ReadGameWString(const CFastStringInt& Str);
	bool AssignGameWString(CFastStringInt* Str, const std::wstring& Value);
	bool SetMemberString(CMwNod* Nod, CMwMemberInfo* Member, const std::string& Value);
	bool SetMemberWString(CMwNod* Nod, CMwMemberInfo* Member, const std::wstring& Value);
	CMwMemberInfo* FindNodMember(CMwNod* Nod, std::string_view Name);
	bool IsListView(const CMwClassInfo* Class, const CMwMemberInfo* Member);
	bool ReadList(CMwNod* Nod, CMwMemberInfo* Member, TwinkieX::Trackmania::ListView& List);
	std::wstring ReadNodText(CMwNod* Nod, std::string_view MemberName);
	std::string ToUtf8(const std::wstring& Str);
	std::wstring FromUtf8(const std::string& Str);

	void Registrar(asIScriptEngine* Engine);
	void Cleanup();
}