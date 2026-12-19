#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::ImGui
{
	void Registrar(asIScriptEngine* Engine);

	// The UI:: enums (in ExportImguiEnums.cpp)
	void RegisterEnums(asIScriptEngine* Engine);

	void RegisterPlot(asIScriptEngine* Engine);

	void RegisterWidgets(asIScriptEngine* Engine);

	void CaptureStackBase();
	const ImGuiErrorRecoveryState& StackBase();
	bool InStackBaseWindow();
	void UiError(const char* Message);
	bool CanPop(int Size, int Base, int Count, const char* What);
}