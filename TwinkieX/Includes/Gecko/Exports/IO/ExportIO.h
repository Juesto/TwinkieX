#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::IO
{
	void Registrar(asIScriptEngine* Engine);
	int64_t LiveFileSourceCount();
}
