#pragma once
#include "Trackmania/TMTypes.h"

namespace Gecko::Exports::Trackmania
{
	extern std::unordered_map<uint32_t, CMwClassInfo*> ClassIDToInfo;
	extern std::unordered_map<std::string, CMwClassInfo*> ClassNameToInfo;

	std::string ReadGameString(const CFastString& Str);
	bool AssignGameString(CFastString* Str, const std::string& Value);
	std::wstring ReadGameWString(const CFastStringInt& Str);
	bool AssignGameWString(CFastStringInt* Str, const std::wstring& Value);
	CMwMemberInfo* FindNodMember(CMwNod* Nod, std::string_view Name);
	std::wstring ReadNodText(CMwNod* Nod, std::string_view MemberName);
	std::string ToUtf8(const std::wstring& Str);
	std::wstring FromUtf8(const std::string& Str);

	void Registrar(asIScriptEngine* Engine);
	void Cleanup();
}