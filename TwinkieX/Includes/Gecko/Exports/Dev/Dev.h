#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::Dev
{
	void Registrar(asIScriptEngine* Engine);
	void RegisterProcIntercepts(asIScriptEngine* Engine);
	void RemoveProcIntercepts(std::string_view ModuleName);
	void RemoveAllProcIntercepts();
}
