#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::Discord
{
	void Registrar(asIScriptEngine* Engine);
	void Tick();
	void Cleanup();
}
