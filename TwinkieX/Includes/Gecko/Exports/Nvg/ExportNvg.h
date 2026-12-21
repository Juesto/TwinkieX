#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::Nvg
{
	void Registrar(asIScriptEngine* Engine);
	int64_t LiveTextureCount();
}
