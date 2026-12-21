#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::Tests
{
	void Registrar(asIScriptEngine* Engine);
	bool AcceptTestFunction(asIScriptFunction* Function);
	void RunTests(Script& Target);
	void RunAllTests();
	void RenderMenu();
	void RenderResults();
}
