#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::NetSocket
{
	void Registrar(asIScriptEngine* Engine);
	int64_t LiveSocketCount();
}
