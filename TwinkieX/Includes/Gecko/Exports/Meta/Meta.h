#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::Meta
{
	void Registrar(asIScriptEngine* Engine);
	void UseOverlayStyle(const std::filesystem::path& Path);
	bool OpenInPreferredEditor(const std::filesystem::path& Target);
}
